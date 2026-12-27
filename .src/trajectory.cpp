#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

#include <cmath>
#include <set>

#include "state.hpp"
#include "trajectory.hpp"

using namespace geode::prelude;

// How it works: an invisible second player is made equal to the real one and then moved
// forward by the game's own physics. While it moves, it may only touch blocks, slopes and
// hazards, so nothing in the level gets activated. Gamemode, gravity, size and speed
// portals are applied to the copy by hand. The line stops at pads, teleports and dual
// portals. Orbs are ignored.

namespace {
	bool s_simulating = false;
	bool s_used = false;
	bool s_dead = false;
	bool s_stopped = false;
	PlayerObject* s_ghost = nullptr;
	std::set<GameObject*> s_passed;  // portals the copy has already gone through

	// taken from the real player, so the copy uses the same step length
	float s_updateDt = 0.f;
	float s_collisionDt = 0.f;
	bool s_haveUpdateDt = false;
	bool s_haveCollisionDt = false;

	bool isEnabled() {
		return Mod::get()->getSavedValue<bool>("opt-trajectory", false);
	}

	int lineSteps() {
		int i = Mod::get()->getSavedValue<int>("traj-len", 1);
		return i <= 0 ? 60 : i == 1 ? 120 : 240;
	}

	bool isSolidThing(GameObject* object) {
		switch (object->m_objectType) {
			case GameObjectType::Solid:
			case GameObjectType::Hazard:
			case GameObjectType::AnimatedHazard:
			case GameObjectType::Slope:
				return true;
			default:
				return false;
		}
	}

	// 0 cube, 1 ship, 2 ball, 3 ufo, 4 wave, 5 robot, 6 spider, 7 swing
	int modeOf(PlayerObject* p) {
		if (p->m_isShip) return 1;
		if (p->m_isBall) return 2;
		if (p->m_isBird) return 3;
		if (p->m_isDart) return 4;
		if (p->m_isRobot) return 5;
		if (p->m_isSpider) return 6;
		if (p->m_isSwing) return 7;
		return 0;
	}

	void setMode(PlayerObject* p, int mode) {
		int now = modeOf(p);
		if (now == mode) return;
		switch (now) {
			case 1: p->toggleFlyMode(false, true); break;
			case 2: p->toggleRollMode(false, true); break;
			case 3: p->toggleBirdMode(false, true); break;
			case 4: p->toggleDartMode(false, true); break;
			case 5: p->toggleRobotMode(false, true); break;
			case 6: p->toggleSpiderMode(false, true); break;
			case 7: p->toggleSwingMode(false, true); break;
			default: break;
		}
		switch (mode) {
			case 1: p->toggleFlyMode(true, true); break;
			case 2: p->toggleRollMode(true, true); break;
			case 3: p->toggleBirdMode(true, true); break;
			case 4: p->toggleDartMode(true, true); break;
			case 5: p->toggleRobotMode(true, true); break;
			case 6: p->toggleSpiderMode(true, true); break;
			case 7: p->toggleSwingMode(true, true); break;
			default: break;
		}
	}

	void setGravity(PlayerObject* p, bool upsideDown) {
		if (p->m_isUpsideDown != upsideDown) p->flipGravity(upsideDown, true);
	}

	void setMini(PlayerObject* p, bool mini) {
		if ((p->m_vehicleSize < 0.9f) != mini) p->togglePlayerScale(mini, true);
	}

	// the copy touched something that is not a block or a hazard
	void touchSpecial(PlayerObject* ghost, GameObject* object) {
		switch (object->m_objectType) {
			case GameObjectType::CubePortal: setMode(ghost, 0); break;
			case GameObjectType::ShipPortal: setMode(ghost, 1); break;
			case GameObjectType::BallPortal: setMode(ghost, 2); break;
			case GameObjectType::UfoPortal: setMode(ghost, 3); break;
			case GameObjectType::WavePortal: setMode(ghost, 4); break;
			case GameObjectType::RobotPortal: setMode(ghost, 5); break;
			case GameObjectType::SpiderPortal: setMode(ghost, 6); break;
			case GameObjectType::SwingPortal: setMode(ghost, 7); break;
			case GameObjectType::InverseGravityPortal: setGravity(ghost, true); break;
			case GameObjectType::NormalGravityPortal: setGravity(ghost, false); break;
			case GameObjectType::GravityTogglePortal: setGravity(ghost, !ghost->m_isUpsideDown); break;
			case GameObjectType::MiniSizePortal: setMini(ghost, true); break;
			case GameObjectType::RegularSizePortal: setMini(ghost, false); break;
			case GameObjectType::Modifier:
				// speed portals
				switch (object->m_objectID) {
					case 200: ghost->updateTimeMod(0.7f, true); break;
					case 201: ghost->updateTimeMod(0.9f, true); break;
					case 202: ghost->updateTimeMod(1.1f, true); break;
					case 203: ghost->updateTimeMod(1.3f, true); break;
					case 1334: ghost->updateTimeMod(1.6f, true); break;
					default: break;
				}
				break;
			case GameObjectType::YellowJumpPad:
			case GameObjectType::PinkJumpPad:
			case GameObjectType::RedJumpPad:
			case GameObjectType::GravityPad:
			case GameObjectType::SpiderPad:
			case GameObjectType::TeleportPortal:
			case GameObjectType::DualPortal:
			case GameObjectType::SoloPortal:
				s_stopped = true;
				break;
			default:
				break;
		}
	}

	// filled when the line breaks right at its start, shown on screen to find the reason
	std::string s_problem;
	GameObject* s_deathObject = nullptr;

	// length of the last line that was drawn, for the status text
	int s_drawnSteps = 0;
	float s_drawnLength = 0.f;

	// makes the copy equal to the real player
	void copyPlayer(PlayerObject* ghost, PlayerObject* real) {
		ghost->copyAttributes(real);
		// switch the looks and hitbox first, then copy the numbers over them
		setMode(ghost, modeOf(real));
		setMini(ghost, real->m_vehicleSize < 0.9f);
		setGravity(ghost, real->m_isUpsideDown);

		vortex::PlayerState state;
		vortex::saveState(state, real);
		vortex::loadState(ghost, state);

		ghost->m_isDead = false;
		if (ghost->m_touchingRings) ghost->m_touchingRings->removeAllObjects();
		ghost->resetCollisionLog(false);
	}

	void simulate(GJBaseGameLayer* layer, PlayerObject* real, bool hold, CCDrawNode* draw) {
		s_simulating = true;
		s_dead = false;
		s_stopped = false;
		s_passed.clear();
		s_deathObject = nullptr;

		auto ghost = s_ghost;
		copyPlayer(ghost, real);

		bool holding = ghost->m_holdingButtons[1];
		if (hold && !holding) ghost->pushButton(PlayerButton::Jump);
		if (!hold && holding) ghost->releaseButton(PlayerButton::Jump);

		ccColor4F color = hold ? ccc4f(0.35f, 1.f, 0.55f, 1.f) : ccc4f(1.f, 0.35f, 0.45f, 1.f);

		// the node position is what the physics step moves; m_position can stay behind
		CCPoint previous = ghost->getPosition();
		int steps = lineSteps();
		for (int i = 0; i < steps; i++) {
			ghost->update(s_updateDt);
			// the same preparation the game does for the real player on every step:
			// without it the contacts of earlier steps pile up and the copy "dies" at once
			ghost->preCollision();
			ghost->resetCollisionLog(false);
			layer->checkCollisions(ghost, s_collisionDt, false);
			if (!s_dead) ghost->postCollision(s_updateDt, false);

			CCPoint now = ghost->getPosition();
			draw->drawSegment(previous, now, 0.8f, color);
			s_drawnSteps = i + 1;
			s_drawnLength += std::hypot(now.x - previous.x, now.y - previous.y);
			previous = now;

			if (s_dead && i < 2) {
				s_problem = fmt::format(
					"Trajectory: died at step {}, object {} type {}", i,
					s_deathObject ? s_deathObject->m_objectID : 0,
					s_deathObject ? static_cast<int>(s_deathObject->m_objectType) : -1
				);
			}
			if (s_dead || s_stopped) {
				ccColor4F end = s_dead ? color : ccc4f(1.f, 0.85f, 0.2f, 1.f);
				draw->drawSegment(now, now, 3.f, end);
				break;
			}
		}
		s_simulating = false;
	}
}

namespace trajectory {
	bool usedThisAttempt() {
		return s_used;
	}
}

// ---------------------------------------------------------------
// Running the simulation
// ---------------------------------------------------------------

class $modify(TrajectoryPlayLayer, PlayLayer) {
	struct Fields {
		Ref<CCLayer> hidden;
		Ref<PlayerObject> ghost;
		Ref<CCDrawNode> draw;
		Ref<CCLabelBMFont> problem;
	};

	static void onModify(auto& self) {
		// first in line, so a death of the copy never reaches the game or other hooks
		(void)self.setHookPriority("PlayLayer::destroyPlayer", Priority::VeryEarly);
	}

	bool init(GJGameLevel* level, bool dontCreateObjects) {
		s_ghost = nullptr;
		s_used = false;
		s_simulating = false;
		s_haveUpdateDt = false;
		s_haveCollisionDt = false;
		return PlayLayer::init(level, dontCreateObjects);
	}

	void destroyPlayer(PlayerObject* player, GameObject* object) {
		if (s_ghost && player == s_ghost) {
			s_dead = true;
			s_deathObject = object;
			return;
		}
		PlayLayer::destroyPlayer(player, object);
	}

	void resetLevel() {
		s_used = false;
		if (m_fields->draw) m_fields->draw->clear();
		PlayLayer::resetLevel();
	}

	void onQuit() {
		s_ghost = nullptr;
		if (m_fields->hidden) m_fields->hidden->removeFromParent();
		if (m_fields->draw) m_fields->draw->removeFromParent();
		if (m_fields->problem) m_fields->problem->removeFromParent();
		m_fields->problem = nullptr;
		m_fields->ghost = nullptr;
		m_fields->hidden = nullptr;
		m_fields->draw = nullptr;
		PlayLayer::onQuit();
	}

	void createGhost() {
		if (!m_objectLayer) return;

		// the copy and everything it makes live in a layer that is never drawn
		auto hidden = CCLayer::create();
		hidden->setVisible(false);
		this->addChild(hidden, -1000);

		auto ghost = PlayerObject::create(1, 1, this, hidden, true);
		if (!ghost) {
			hidden->removeFromParent();
			return;
		}
		ghost->setVisible(false);
		ghost->m_playEffects = false;
		hidden->addChild(ghost);

		auto draw = CCDrawNode::create();
		// by default the game only draws what is inside an area it sets itself,
		// so without this the whole line is cut away
		draw->m_bUseArea = false;
		m_objectLayer->addChild(draw, 10000);

		m_fields->hidden = hidden;
		m_fields->ghost = ghost;
		m_fields->draw = draw;

		auto problem = CCLabelBMFont::create("", "chatFont.fnt");
		problem->setAnchorPoint(ccp(0.f, 0.f));
		problem->setPosition(ccp(8.f, 8.f));
		problem->setScale(0.55f);
		this->addChild(problem, 1000);
		m_fields->problem = problem;
	}

	void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);

		if (!isEnabled()) {
			if (m_fields->draw) m_fields->draw->clear();
			if (m_fields->problem) m_fields->problem->setString("");
			return;
		}
		if (!m_fields->ghost) this->createGhost();
		if (!m_fields->ghost) return;
		if (!s_haveUpdateDt || !s_haveCollisionDt) {
			m_fields->problem->setString("Trajectory: waiting for the physics step");
			return;
		}

		// keep the last line while paused or after a death
		if (m_isPaused || !m_player1 || m_player1->m_isDead) return;

		s_ghost = m_fields->ghost;
		s_used = true;
		auto draw = m_fields->draw.data();
		draw->clear();
		s_problem.clear();
		s_drawnSteps = 0;
		s_drawnLength = 0.f;

		simulate(this, m_player1, false, draw);
		simulate(this, m_player1, true, draw);
		if (m_gameState.m_isDualMode && m_player2) {
			simulate(this, m_player2, false, draw);
			simulate(this, m_player2, true, draw);
		}
		// temporary status line, until the trajectory is confirmed to work
		if (s_problem.empty()) {
			s_problem = fmt::format(
				"Trajectory: {} steps, length {:.0f}, dt {:.3f}", s_drawnSteps, s_drawnLength, s_updateDt
			);
		}
		m_fields->problem->setString(s_problem.c_str());
	}
};

// ---------------------------------------------------------------
// Keeping the copy from changing anything in the level
// ---------------------------------------------------------------

class $modify(TrajectoryBaseLayer, GJBaseGameLayer) {
	void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int count, float dt) {
		if (!s_simulating || player != s_ghost || !objects) {
			GJBaseGameLayer::collisionCheckObjects(player, objects, count, dt);
			return;
		}

		std::vector<GameObject*> solid;
		std::vector<GameObject*> special;
		int total = std::min(count, static_cast<int>(objects->size()));
		for (int i = 0; i < total; i++) {
			auto object = (*objects)[i];
			if (!object) continue;
			if (isSolidThing(object)) solid.push_back(object);
			else special.push_back(object);
		}
		GJBaseGameLayer::collisionCheckObjects(player, &solid, static_cast<int>(solid.size()), dt);

		for (auto object : special) {
			if (object->m_isGroupDisabled || object->m_isNoTouch || s_passed.count(object)) continue;
			if (!player->getObjectRect().intersectsRect(object->getObjectRect())) continue;
			s_passed.insert(object);
			touchSpecial(player, object);
		}
	}

	int checkCollisions(PlayerObject* player, float dt, bool ignoreDamage) {
		if (!s_simulating && player && player == m_player1) {
			s_collisionDt = dt;
			s_haveCollisionDt = true;
		}
		return GJBaseGameLayer::checkCollisions(player, dt, ignoreDamage);
	}

	bool canBeActivatedByPlayer(PlayerObject* player, EffectGameObject* object) {
		if (s_simulating) return false;
		return GJBaseGameLayer::canBeActivatedByPlayer(player, object);
	}

	void playerTouchedRing(PlayerObject* player, RingObject* object) {
		if (!s_simulating) GJBaseGameLayer::playerTouchedRing(player, object);
	}

	void playerTouchedTrigger(PlayerObject* player, EffectGameObject* object) {
		if (!s_simulating) GJBaseGameLayer::playerTouchedTrigger(player, object);
	}

	void bumpPlayer(PlayerObject* player, EffectGameObject* object) {
		if (!s_simulating) GJBaseGameLayer::bumpPlayer(player, object);
	}

	void gameEventTriggered(GJGameEvent event, int material, int playerID) {
		if (!s_simulating) GJBaseGameLayer::gameEventTriggered(event, material, playerID);
	}

	void flipGravity(PlayerObject* object, bool flip, bool noEffects) {
		if (!s_simulating) GJBaseGameLayer::flipGravity(object, flip, noEffects);
	}
};

class $modify(TrajectoryPlayer, PlayerObject) {
	void update(float dt) {
		if (!s_simulating) {
			auto play = PlayLayer::get();
			if (play && this == play->m_player1) {
				s_updateDt = dt;
				s_haveUpdateDt = true;
			}
		}
		PlayerObject::update(dt);
	}

	void ringJump(RingObject* object, bool skipCheck) {
		if (!s_simulating) PlayerObject::ringJump(object, skipCheck);
	}

	void incrementJumps() {
		if (!s_simulating) PlayerObject::incrementJumps();
	}

	void playSpiderDashEffect(CCPoint from, CCPoint to) {
		if (!s_simulating) PlayerObject::playSpiderDashEffect(from, to);
	}

	void tryPlaceCheckpoint() {
		if (!s_simulating) PlayerObject::tryPlaceCheckpoint();
	}
};

class $modify(TrajectoryObject, GameObject) {
	void playShineEffect() {
		if (!s_simulating) GameObject::playShineEffect();
	}
};

class $modify(TrajectoryStreak, HardStreak) {
	void addPoint(CCPoint point) {
		if (!s_simulating) HardStreak::addPoint(point);
	}
};
