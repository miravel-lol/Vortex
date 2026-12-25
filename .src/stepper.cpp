#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>

#include "stepper.hpp"

using namespace geode::prelude;

namespace {
	bool s_wanted = false;    // the player pressed STOP
	bool s_frozen = false;    // the level is really standing still
	bool s_used = false;
	int s_pending = 0;        // steps asked for but not made yet
	bool s_musicKnown = false;
	unsigned int s_musicMS = 0;  // where the music was when it was stopped
	double s_stepped = 0.0;      // seconds played by steps since then

	double now() {
		return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	bool enabled() {
		return Mod::get()->getSavedValue<bool>("opt-frame-step", false);
	}

	// keep the music still while frozen, and put it back in place afterwards
	void updateMusic() {
		auto audio = FMODAudioEngine::sharedEngine();
		if (!audio || !audio->m_backgroundMusicChannel) return;

		if (s_frozen) {
			if (!s_musicKnown) {
				s_musicMS = audio->getMusicTimeMS(0);
				s_stepped = 0.0;
				s_musicKnown = true;
			}
			// every frame: the pause menu switches the music back on
			audio->m_backgroundMusicChannel->setPaused(true);
		} else if (s_musicKnown) {
			s_musicKnown = false;
			audio->setMusicTimeMS(s_musicMS + static_cast<unsigned int>(s_stepped * 1000.0), true, 0);
			audio->m_backgroundMusicChannel->setPaused(false);
		}
	}
}

namespace stepper {
	bool isFrozen() {
		return s_frozen;
	}

	bool usedThisAttempt() {
		return s_used;
	}
}

class $modify(StepperLayer, GJBaseGameLayer) {
	struct Fields {
		CCMenu* menu = nullptr;
		CCMenuItemSpriteExtra* stepItem = nullptr;
		CCLabelBMFont* stopLabel = nullptr;
		bool held = false;       // STEP is being held and already counted
		double heldSince = 0.0;
	};

	CCMenuItemSpriteExtra* makeStepperButton(char const* text, SEL_MenuHandler callback, CCLabelBMFont** out) {
		auto node = CCNode::create();
		node->setContentSize(CCSize(56.f, 36.f));

		auto back = cocos2d::extension::CCScale9Sprite::create("square02b_001.png");
		back->setContentSize(CCSize(112.f, 72.f));
		back->setScale(0.5f);
		back->setColor({0, 0, 0});
		back->setOpacity(130);
		back->setPosition(ccp(28.f, 18.f));
		node->addChild(back);

		auto label = CCLabelBMFont::create(text, "bigFont.fnt");
		label->setScale(0.45f);
		label->setPosition(ccp(28.f, 19.f));
		node->addChild(label, 1);
		if (out) *out = label;

		return CCMenuItemSpriteExtra::create(node, this, callback);
	}

	void createButtons() {
		auto win = CCDirector::get()->getWinSize();
		auto menu = CCMenu::create();
		menu->setPosition(ccp(0.f, 0.f));

		auto stop = this->makeStepperButton("Stop", menu_selector(StepperLayer::onStop), &m_fields->stopLabel);
		stop->setPosition(ccp(win.width - 40.f, win.height * 0.58f));
		menu->addChild(stop);

		auto step = this->makeStepperButton("Step", menu_selector(StepperLayer::onStep), nullptr);
		step->setPosition(ccp(win.width - 40.f, win.height * 0.40f));
		menu->addChild(step);

		m_uiLayer->addChild(menu, 100);
		m_fields->menu = menu;
		m_fields->stepItem = step;
	}

	void onStop(CCObject*) {
		s_wanted = !s_wanted;
		s_pending = 0;
	}

	// called when the finger is lifted; a tap shorter than a frame is counted here
	void onStep(CCObject*) {
		if (m_fields->held) return;
		s_wanted = true;
		s_pending = 1;
	}

	void updateButtons() {
		bool on = enabled();
		if (on && !m_fields->menu && m_uiLayer) this->createButtons();
		if (!m_fields->menu) return;

		m_fields->menu->setVisible(on);
		m_fields->menu->setEnabled(on);
		if (!on) {
			s_wanted = false;
			s_pending = 0;
			m_fields->held = false;
			return;
		}

		// STEP acts as soon as it is touched, holding it keeps stepping
		if (m_fields->stepItem->isSelected()) {
			if (!m_fields->held) {
				m_fields->held = true;
				m_fields->heldSince = now();
				s_wanted = true;
				s_pending = 1;
			} else if (now() - m_fields->heldSince > 0.4) {
				s_pending = 1;
			}
		} else {
			m_fields->held = false;
		}

		m_fields->stopLabel->setString(s_wanted ? "Play" : "Stop");
	}

	// the game calls this every frame; not calling the original keeps the level still
	void update(float dt) {
		auto play = PlayLayer::get();
		if (!play || static_cast<GJBaseGameLayer*>(play) != this) {
			GJBaseGameLayer::update(dt);
			return;
		}

		this->updateButtons();

		// death and the end of the level are never frozen
		bool dead = m_player1 && m_player1->m_isDead;
		s_frozen = enabled() && s_wanted && !dead &&
			!play->m_hasCompletedLevel && !m_levelEndAnimationStarted;
		updateMusic();

		if (!s_frozen) {
			s_pending = 0;
			GJBaseGameLayer::update(dt);
			return;
		}

		s_used = true;
		if (s_pending <= 0) return;
		s_pending--;

		// exactly one physics step, shorter when the level slows time down
		float step = std::min(m_gameState.m_timeWarp, 1.f) / 240.f;
		s_stepped += 1.0 / 240.0;
		m_extraDelta = 0.0;
		GJBaseGameLayer::update(step);
	}
};

class $modify(StepperPlayLayer, PlayLayer) {
	bool init(GJGameLevel* level, bool dontCreateObjects) {
		s_wanted = false;
		s_frozen = false;
		s_used = false;
		s_pending = 0;
		s_musicKnown = false;
		return PlayLayer::init(level, dontCreateObjects);
	}

	void resetLevel() {
		// the game restarts the music, so the remembered place is old
		s_musicKnown = false;
		s_used = false;
		s_pending = 0;
		PlayLayer::resetLevel();
	}
};
