#include <Geode/Geode.hpp>
#include <Geode/modify/AnimatedGameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <iterator>

#include "layout.hpp"

using namespace geode::prelude;

namespace {
	// decided when the level is opened: objects are only filtered while it loads
	bool s_active = false;
	// how far to the right the level reaches, so its length stays the same
	float s_reach = 0.f;
	Ref<GameObject> s_farthest;  // the farthest decoration that was left out

	const ccColor3B BACKGROUND = {40, 100, 220};
	const ccColor3B GROUND = {0, 70, 180};

	// triggers that only change how the level looks
	bool isVisualTrigger(int id) {
		static const int IDS[] = {
			29, 30, 104, 105, 221, 717, 718, 743, 744, 899, 900, 915,  // color
			1006, 1007,              // pulse, alpha
			1520,                    // shake
			1612, 1613,              // hide and show the player
			1818, 1819,              // background effect
			2999, 3029, 3030, 3031,  // change background and ground
			3606, 3612,              // background speed
			3608,                    // spawn particles
			3009, 3010, 3014, 3015, 3020, 3021  // area fade and tint
		};
		// 2903 - 2924: gradient and shader triggers
		if (id >= 2903 && id <= 2924) return true;
		return std::find(std::begin(IDS), std::end(IDS), id) != std::end(IDS);
	}

	bool isDecoration(GameObject* object) {
		if (object->m_isTrigger) return false;
		// Teleport portals: the entrance keeps a pointer to its exit, so the exit
		// must stay in the level, and both should be seen.
		if (object->m_objectID == 747 || object->m_objectID == 749) return false;
		// particles
		if (object->m_objectID == 1586 || object->m_objectID == 2065) return true;

		switch (object->m_objectType) {
			// things the player can touch are always shown
			case GameObjectType::Solid:
			case GameObjectType::Slope:
			case GameObjectType::Hazard:
			case GameObjectType::AnimatedHazard:
				return false;
			case GameObjectType::Decoration:
				return true;
			default:
				return object->m_isNoTouch;
		}
	}

	// plain white, no glow, no fading; also shows blocks the creator has hidden
	void makePlain(GameObject* object) {
		object->m_isHide = false;
		// invisible blocks and spikes fade out as the player gets close
		object->m_isInvisibleBlock = false;
		object->m_hasNoGlow = true;
		object->m_isDontEnter = true;
		object->m_isDontFade = true;
		object->m_ignoreEnter = true;
		object->m_ignoreFade = true;
		object->m_activeMainColorID = -1;
		object->m_activeDetailColorID = -1;
		object->m_baseUsesHSV = false;
		object->m_detailUsesHSV = false;
	}

	void paintBackground(GJBaseGameLayer* layer) {
		if (layer->m_background) layer->m_background->setColor(BACKGROUND);
		for (auto ground : {layer->m_groundLayer, layer->m_groundLayer2}) {
			if (!ground) continue;
			ground->updateGround01Color(GROUND);
			ground->updateGround02Color(GROUND);
		}
	}

	// only for a sprite that got on screen in spite of the hooks below
	void makeInvisible(CCSprite* sprite) {
		if (sprite && sprite->getParent() && sprite->getOpacity() > 0) sprite->setOpacity(0);
	}

	bool isOurLayer(GJBaseGameLayer* layer) {
		auto play = PlayLayer::get();
		return s_active && play && static_cast<GJBaseGameLayer*>(play) == layer;
	}
}

namespace layout {
	bool active() {
		return s_active;
	}
}

class $modify(LayoutBaseLayer, GJBaseGameLayer) {
	void createBackground(int background) {
		GJBaseGameLayer::createBackground(isOurLayer(this) ? 1 : background);
	}

	void createMiddleground(int middleground) {
		GJBaseGameLayer::createMiddleground(isOurLayer(this) ? 0 : middleground);
	}

	void shakeCamera(float duration, float strength, float interval) {
		if (isOurLayer(this)) return;
		GJBaseGameLayer::shakeCamera(duration, strength, interval);
	}

	void updateLevelColors() {
		GJBaseGameLayer::updateLevelColors();
		if (isOurLayer(this)) paintBackground(this);
	}
};

// "Activating" is what puts an object's sprites on screen. Decoration never gets
// there, so it costs nothing to draw and cannot blink. The object itself stays
// in the level, because triggers may move or rotate things around it.
class $modify(LayoutObject, GameObject) {
	void activateObject() {
		if (s_active && m_isHide) return;
		GameObject::activateObject();
	}
};

class $modify(LayoutAnimatedObject, AnimatedGameObject) {
	void activateObject() {
		if (s_active && m_isHide) return;
		AnimatedGameObject::activateObject();
	}
};

class $modify(LayoutPlayLayer, PlayLayer) {
	bool init(GJGameLevel* level, bool dontCreateObjects) {
		s_active = Mod::get()->getSavedValue<bool>("opt-layout", false);
		s_reach = 0.f;
		s_farthest = nullptr;
		return PlayLayer::init(level, dontCreateObjects);
	}

	void addObject(GameObject* object) {
		// start positions stay as they are
		if (s_active && object && object->m_objectID != 31) {
			// visual triggers are left out of the level completely
			if (isVisualTrigger(object->m_objectID)) return;

			float x = object->getPositionX();
			if (isDecoration(object)) {
				// No trigger can reach an object without groups, so it is not
				// added at all: the game has that much less to work through.
				// Only pure decoration and particles are safe to leave out: other
				// objects may be remembered by the game, so they are just hidden.
				bool removable = object->m_objectType == GameObjectType::Decoration ||
					object->m_objectID == 1586 || object->m_objectID == 2065;
				if (removable && object->m_groupCount <= 0) {
					if (!s_farthest || x > s_farthest->getPositionX()) s_farthest = object;
					return;
				}
				// marked objects are never put on screen, see below
				object->m_isHide = true;
			} else {
				makePlain(object);
			}
			s_reach = std::max(s_reach, x);
		}
		PlayLayer::addObject(object);
	}

	void createObjectsFromSetupFinished() {
		// decoration at the very end still decides where the level ends
		if (s_active && s_farthest && s_farthest->getPositionX() > s_reach) {
			s_farthest->m_isHide = true;
			PlayLayer::addObject(s_farthest);
		}
		s_farthest = nullptr;
		PlayLayer::createObjectsFromSetupFinished();
	}

	// the game calls this to fade an invisible object; in layout mode it stays solid
	void updateInvisibleBlock(GameObject* object, float rightFadeBound, float leftFadeBound, float rightFadeWidth, float leftFadeWidth, ccColor3B const& lbgColor) {
		if (!s_active) {
			PlayLayer::updateInvisibleBlock(object, rightFadeBound, leftFadeBound, rightFadeWidth, leftFadeWidth, lbgColor);
			return;
		}
		object->setOpacity(255);
	}

	// a safety net for decoration that was drawn some other way
	void updateVisibility(float dt) {
		PlayLayer::updateVisibility(dt);
		if (!s_active) return;

		int count = std::min<int>(m_activeObjectsCount, static_cast<int>(m_activeObjects.size()));
		for (int i = 0; i < count; i++) {
			auto object = m_activeObjects[i];
			if (!object || !object->m_isHide) continue;
			makeInvisible(object);
			makeInvisible(object->m_colorSprite);
			makeInvisible(object->m_glowSprite);
		}
	}

	void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);
		if (s_active) paintBackground(this);
	}

	void onQuit() {
		s_active = false;
		s_farthest = nullptr;
		PlayLayer::onQuit();
	}
};
