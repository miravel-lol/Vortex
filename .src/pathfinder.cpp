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
	bool s_dead = false;        // this attempt's death has been counted
	bool s_testModeBefore = false;
	int s_attempts = 0;
	float s_best = 0.f;
	bool s_canResume = false;   // stopped by the player while still in the level
	pathfinder::Search s_search;
	pathfinder::Trace s_trace;  // the player before every step of this attempt
	Ref<CCLabelBMFont> s_label;

	void finish() {
		s_running = false;
		s_restart = false;
		macro::setPlaying(false);
		if (auto play = PlayLayer::get()) play->m_isTestMode = s_testModeBefore;
		if (s_label) {
			s_label->removeFromParent();
			s_label = nullptr;
		}
	}

	// what the search needs to know about the player before a physics step
	pathfinder::Sample look(PlayerObject* player) {
		pathfinder::Sample s;
		auto position = player->getPosition();
		s.x = position.x;
		s.y = position.y;
		s.velocity = static_cast<float>(player->m_yVelocity);
		s.speed = player->m_playerSpeed;

		bool flying = player->m_isShip || player->m_isBird || player->m_isDart || player->m_isSwing;
		bool modes[] = {
			player->m_isUpsideDown, player->m_vehicleSize < 1.f, player->m_isShip, player->m_isBird,
			player->m_isBall, player->m_isDart, player->m_isRobot, player->m_isSpider, player->m_isSwing
		};
		for (int i = 0; i < 9; i++) {
			if (modes[i]) s.flags |= 1 << i;
		}

		bool orb = player->m_touchingRings && player->m_touchingRings->count() > 0;
		s.free = flying || orb || player->m_isOnGround;
		s.holds = flying || orb || player->m_isRobot;
		return s;
	}

	void loadAttempt() {
		std::vector<std::pair<int, int>> presses;
		for (auto const& press : s_search.presses()) presses.push_back({press.at, press.hold});
		macro::loadPresses(presses);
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
		return "Search stopped. Start again to continue";
	}

	std::string status() {
		if (!s_running) return "Experimental";
		return fmt::format("{:.0f}%, try {}", s_best, s_attempts);
	}

	void onLevelComplete() {
		auto saved = macro::save();
		finish();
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
		s_label = nullptr;
		return PlayLayer::init(level, dontCreateObjects);
	}

	void onQuit() {
		if (s_running) finish();
		PlayLayer::onQuit();
	}

	void destroyPlayer(PlayerObject* player, GameObject* object) {
		PlayLayer::destroyPlayer(player, object);
		if (!s_running || s_dead || s_restart || object == m_anticheatSpike) return;
		if (!m_player1 || !m_player1->m_isDead) return;

		s_dead = true;
		s_best = std::max(s_best, this->getCurrentPercent());
		int step = static_cast<int>(std::llround(m_gameState.m_levelTime * 240));
		if (s_search.died(step, s_trace)) {
			s_restart = true;
		} else {
			int best = static_cast<int>(s_best);
			finish();
			Notification::create(
				fmt::format("Pathfinder gave up at {}%", best),
				NotificationIcon::Warning, 5.f
			)->show();
			this->runAction(CCSequence::create(
				CCDelayTime::create(1.f),
				CCCallFunc::create(this, callfunc_selector(PathfinderLayer::delayedResetLevel)),
				nullptr
			));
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

		if (!s_restart || m_isPaused) return;
		s_restart = false;
		s_dead = false;
		s_attempts++;
		loadAttempt();
		s_trace.clear();
		this->resetLevel();

		// a StartPos makes the attempt begin in the middle, where a macro cannot start
		if (!macro::isLive()) {
			finish();
			Notification::create("Pathfinder needs a start from 0%", NotificationIcon::Warning)->show();
		}
	}
};

class $modify(PathfinderBaseLayer, GJBaseGameLayer) {
	void processCommands(float dt, bool isHalfTick, bool isLastTick) {
		auto play = PlayLayer::get();
		if (s_running && !s_restart && !s_dead && play && static_cast<GJBaseGameLayer*>(play) == this && m_player1) {
			auto step = std::llround(m_gameState.m_levelTime * 240);
			// 40 minutes at most
			if (step >= 0 && step < 600000) {
				auto sample = look(m_player1);
				// a skipped step looks like the one before it
				while (static_cast<long long>(s_trace.size()) < step) {
					s_trace.push_back(s_trace.empty() ? sample : s_trace.back());
				}
				if (static_cast<long long>(s_trace.size()) == step) s_trace.push_back(sample);
			}
		}
		GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
	}
};
