#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "macro.hpp"
#include "pathfinder.hpp"
#include "search.hpp"

using namespace geode::prelude;

namespace {
	bool s_running = false;
	bool s_restart = false;     // a new attempt has to be started
	bool s_dead = false;        // this attempt is over
	bool s_hopeless = false;    // it reached a state that leads nowhere
	bool s_held = false;        // the search holds the button
	bool s_injecting = false;
	bool s_resetting = false;
	bool s_testModeBefore = false;
	int s_attempts = 0;
	float s_best = 0.f;
	bool s_canResume = false;   // stopped by the player while still in the level
	pathfinder::Search s_search;
	Ref<CCLabelBMFont> s_label;

	void finish() {
		s_running = false;
		s_restart = false;
		if (auto play = PlayLayer::get()) {
			play->m_isTestMode = s_testModeBefore;
			if (s_held) play->handleButton(false, 1, true);
		}
		s_held = false;
		if (s_label) {
			s_label->removeFromParent();
			s_label = nullptr;
		}
	}

	void press(GJBaseGameLayer* layer, bool down) {
		s_injecting = true;
		layer->handleButton(down, 1, true);
		s_injecting = false;
		s_held = down;
	}

	// what the search needs to know about the player before a physics step
	pathfinder::Sample look(PlayerObject* player) {
		using pathfinder::Mode;
		pathfinder::Sample s;
		auto position = player->getPosition();
		s.x = position.x;
		s.y = position.y;
		s.velocity = static_cast<float>(player->m_yVelocity);
		s.speed = player->m_playerSpeed;

		bool modes[] = {
			player->m_isUpsideDown, player->m_vehicleSize < 1.f, player->m_isShip, player->m_isBird,
			player->m_isBall, player->m_isDart, player->m_isRobot, player->m_isSpider, player->m_isSwing
		};
		for (int i = 0; i < 9; i++) {
			if (modes[i]) s.flags |= 1 << i;
		}

		if (player->m_isShip) s.mode = Mode::Ship;
		else if (player->m_isDart) s.mode = Mode::Wave;
		else if (player->m_isBird) s.mode = Mode::Ufo;
		else if (player->m_isSwing) s.mode = Mode::Swing;

		if (s.mode == Mode::Ground) {
			bool orb = player->m_touchingRings && player->m_touchingRings->count() > 0;
			s.free = orb || player->m_isOnGround;
			s.holds = orb || player->m_isRobot;
		}
		return s;
	}

	int currentStep(GJBaseGameLayer* layer) {
		return static_cast<int>(std::llround(layer->m_gameState.m_levelTime * 240));
	}

	// the furthest path becomes the current macro; returns what happened to it
	std::string keepPath(bool completed) {
		std::vector<std::pair<int, int>> presses;
		for (auto const& p : completed ? s_search.presses() : s_search.best()) presses.push_back({p.at, p.hold});
		if (presses.empty()) return "";
		macro::loadPresses(presses);
		// a finished level gets its own file, an unfinished path replaces the one before
		auto saved = completed ? macro::save() : macro::savePath();
		macro::setPlaying(false);
		return saved;
	}

	void gaveUpNotice() {
		int best = static_cast<int>(s_best);
		finish();
		auto saved = keepPath(false);
		Notification::create(
			fmt::format("Pathfinder gave up at {}%. {}", best, saved), NotificationIcon::Warning, 5.f
		)->show();
	}
}

namespace pathfinder {
	bool isRunning() {
		return s_running;
	}

	std::string start() {
		auto play = PlayLayer::get();
		if (!play) return "Open a level first";
		if (play->m_isPracticeMode) return "Leave practice mode first";
		if (play->m_isPlatformer) return "Platformer levels are not supported";

		// after a stop the search goes on from where it was
		if (!s_canResume) {
			s_search = Search();
			s_attempts = 0;
			s_best = 0.f;
		}
		s_canResume = false;
		s_dead = false;
		s_hopeless = false;
		s_held = false;
		// the search presses the button itself
		macro::setRecording(false);
		macro::setPlaying(false);
		s_running = true;
		s_restart = true;
		s_testModeBefore = play->m_isTestMode;
		// test mode: the game does not save progress from these attempts
		play->m_isTestMode = true;
		return "Close the menu to start searching";
	}

	std::string stop() {
		if (!s_running) return "Pathfinder is off";
		finish();
		s_canResume = true;
		auto saved = keepPath(false);
		if (saved.empty()) return "Search stopped. Start again to continue";
		return fmt::format("Stopped at {:.0f}%. {}", s_best, saved);
	}

	std::string status() {
		if (!s_running) return "Experimental";
		return fmt::format("{:.0f}%, try {}", s_best, s_attempts);
	}

	void onLevelComplete() {
		// first stop pressing, then what was pressed in this attempt is the macro
		finish();
		auto saved = keepPath(true);
		Notification::create(
			fmt::format("Path found in {} tries. {}", s_attempts, saved),
			NotificationIcon::Success, 5.f
		)->show();
	}
}

class $modify(PathfinderLayer, PlayLayer) {
	bool init(GJGameLevel* level, bool dontCreateObjects) {
		s_running = false;
		s_restart = false;
		s_canResume = false;
		s_hopeless = false;
		s_label = nullptr;
		return PlayLayer::init(level, dontCreateObjects);
	}

	void onQuit() {
		if (s_running) {
			finish();
			keepPath(false);
		}
		PlayLayer::onQuit();
	}

	void destroyPlayer(PlayerObject* player, GameObject* object) {
		PlayLayer::destroyPlayer(player, object);
		if (!s_running || s_dead || s_restart || object == m_anticheatSpike) return;
		if (!m_player1 || !m_player1->m_isDead) return;

		s_dead = true;
		s_best = std::max(s_best, this->getCurrentPercent());
		if (s_search.died(currentStep(this))) {
			s_restart = true;
		} else {
			gaveUpNotice();
			this->runAction(CCSequence::create(
				CCDelayTime::create(1.f),
				CCCallFunc::create(this, callfunc_selector(PathfinderLayer::delayedResetLevel)),
				nullptr
			));
		}
	}

	// a restart by the player: the search starts its attempt over
	void resetLevel() {
		PlayLayer::resetLevel();
		if (s_running && !s_resetting) {
			s_dead = true;
			s_restart = true;
		}
	}

	// the search restarts the level itself
	void delayedResetLevel() {
		if (s_running) return;
		PlayLayer::delayedResetLevel();
	}

	void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);
		if (!s_running) return;

		if (!s_label && m_uiLayer) {
			s_label = CCLabelBMFont::create("", "chatFont.fnt");
			s_label->setScale(0.6f);
			auto win = CCDirector::get()->getWinSize();
			s_label->setPosition(ccp(win.width / 2.f, 12.f));
			m_uiLayer->addChild(s_label, 100);
		}
		if (s_label) {
			s_label->setString(fmt::format("Pathfinder {}. Stop it in the menu", pathfinder::status()).c_str());
		}

		if (s_hopeless && !m_isPaused) {
			s_hopeless = false;
			s_best = std::max(s_best, this->getCurrentPercent());
			if (!s_search.gaveUp()) {
				gaveUpNotice();
				this->resetLevel();
				return;
			}
			s_restart = true;
		}

		if (!s_restart || m_isPaused) return;
		s_restart = false;
		s_attempts++;
		s_search.begin();

		s_resetting = true;
		this->resetLevel();
		s_resetting = false;
		// nothing from the old attempt may act in the new one
		m_queuedButtons.clear();
		press(this, false);
		s_dead = false;

		// a StartPos makes the attempt begin in the middle, where a macro cannot start
		if (currentStep(this) > 1) {
			finish();
			Notification::create("Pathfinder needs a start from 0%", NotificationIcon::Warning)->show();
		}
	}
};

class $modify(PathfinderBaseLayer, GJBaseGameLayer) {
	bool searching() {
		auto play = PlayLayer::get();
		return s_running && play && static_cast<GJBaseGameLayer*>(play) == this;
	}

	// the player's own clicks would spoil the attempt
	void handleButton(bool down, int button, bool isPlayer1) {
		if (this->searching() && !s_injecting && !s_resetting) return;
		GJBaseGameLayer::handleButton(down, button, isPlayer1);
	}

	void processCommands(float dt, bool isHalfTick, bool isLastTick) {
		if (this->searching() && !s_restart && !s_dead && m_player1) {
			int step = currentStep(this);
			// 40 minutes at most
			if (step >= 0 && step < 600000) {
				auto action = s_search.step(step, look(m_player1));
				if (action == pathfinder::Action::GiveUp) {
					s_dead = true;
					s_hopeless = true;
				} else if ((action == pathfinder::Action::Down) != s_held) {
					press(this, !s_held);
				}
			}
		}
		GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
	}
};
