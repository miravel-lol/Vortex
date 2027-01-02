#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>
#include <utility>
#include <vector>

#include "macro.hpp"
#include "pathfinder.hpp"
#include "search.hpp"
#include "state.hpp"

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
	std::vector<GameObject*> s_dBlocks;  // D blocks of the level, the wave slides along them

	// checkpoints: attempts start near the place that is being solved, and are checked from 0
	struct Mark {
		int step;
		std::unique_ptr<vortex::PlayerState> player1;
		std::unique_ptr<vortex::PlayerState> player2;
	};
	pathfinder::Checkpoints s_plan;
	std::deque<Mark> s_marks;   // in the order of the game's own checkpoints
	int s_from = 0;             // the step this attempt started at
	int s_upSteps = 0;          // steps the button has been up
	bool s_storing = false;
	bool s_tainted = false;     // test mode stays on until the level restarts
	Ref<CCLabelBMFont> s_label;

	// all checkpoints of the search go
	void dropMarks(PlayLayer* play) {
		play->removeAllCheckpoints();
		s_marks.clear();
		s_plan.clear();
		play->m_isPracticeMode = false;
	}

	void finish() {
		s_running = false;
		s_restart = false;
		if (auto play = PlayLayer::get()) {
			// what is left of this attempt must not count: test mode ends with the next restart
			s_tainted = true;
			dropMarks(play);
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

		// a wave sliding on a D block is not in the same state as one flying past it
		if (player->m_isDart && player->m_stateDartSlide > 0) s.flags |= 1 << 9;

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

	constexpr int D_BLOCK = 1755;

	void findDBlocks(PlayLayer* play) {
		s_dBlocks.clear();
		if (!play->m_objects) return;
		for (unsigned int i = 0; i < play->m_objects->count(); i++) {
			auto object = static_cast<GameObject*>(play->m_objects->objectAtIndex(i));
			if (object && object->m_objectID == D_BLOCK) s_dBlocks.push_back(object);
		}
	}

	// where the nearest D block at the wave or just ahead of it is: above (1), below (-1), none (0)
	int slideSide(PlayerObject* player) {
		auto position = player->getPosition();
		float nearest = 150.f;
		int side = 0;
		for (auto object : s_dBlocks) {
			// most are nowhere near; those that move are read where they are now
			if (std::abs(object->getPositionX() - position.x) > 600.f || object->m_isGroupDisabled) continue;
			auto const& rect = object->getObjectRect();
			if (rect.getMaxX() < position.x - 10.f || rect.getMinX() > position.x + 120.f) continue;
			float distance = std::abs(rect.getMidY() - position.y);
			if (distance < nearest) {
				nearest = distance;
				side = rect.getMidY() > position.y ? 1 : -1;
			}
		}
		return side;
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

	// an attempt is over: at this step, at a dead end or not. False when there is nothing left.
	bool attemptOver(int step, bool hopeless, float percent) {
		s_best = std::max(s_best, percent);
		// checked from 0, it went another way: the checkpoints before were not exact
		if (s_search.diverged() >= 0) {
			s_plan.ban(s_search.diverged());
			s_search.forget(s_search.diverged());
			return true;
		}
		bool more = hopeless ? s_search.gaveUp() : s_search.died(step);
		s_plan.finished(s_from == 0, percent);
		if (more) return true;
		// make sure that it is not the checkpoints' fault: once more, from 0 only
		if (s_plan.off()) return false;
		s_plan.turnOff();
		s_search = pathfinder::Search();
		return true;
	}

	// between two frames: keeps a checkpoint if the button is up and it is time for one
	void keepMark(PlayLayer* play) {
		if (!play->m_player1 || !play->m_player2 || play->m_player1->m_isDead || play->m_hasCompletedLevel) return;
		if (s_held || s_upSteps < 2) return;
		int step = currentStep(play);
		if (!s_plan.wants(step)) return;
		auto checkpoint = play->createCheckpoint();
		if (!checkpoint) return;

		s_storing = true;
		play->storeCheckpoint(checkpoint);
		s_storing = false;
		Mark mark{step, std::make_unique<vortex::PlayerState>(), std::make_unique<vortex::PlayerState>()};
		vortex::saveState(*mark.player1, play->m_player1);
		vortex::saveState(*mark.player2, play->m_player2);
		s_marks.push_back(std::move(mark));
		if (s_plan.add(step)) {
			play->removeCheckpoint(true);
			s_marks.pop_front();
		}
	}

	// restarts the level for the next attempt, from a checkpoint when that is possible
	void restartAttempt(PlayLayer* play) {
		if (!s_plan.full()) {
			for (int n = s_plan.discard(s_search.changed()); n > 0 && !s_marks.empty(); n--) {
				play->removeCheckpoint(false);
				s_marks.pop_back();
			}
		}
		// the game's list has to be the same as ours
		auto count = play->m_checkpointArray ? static_cast<size_t>(play->m_checkpointArray->count()) : 0;
		bool resume = !s_plan.full() && !s_marks.empty() && count == s_marks.size();
		if (!resume) dropMarks(play);
		play->m_isPracticeMode = resume;

		s_resetting = true;
		play->resetLevel();
		s_resetting = false;

		s_from = 0;
		if (resume) {
			auto const& mark = s_marks.back();
			vortex::loadState(play->m_player1, *mark.player1);
			vortex::loadState(play->m_player2, *mark.player2);
			s_from = currentStep(play);
			if (std::abs(s_from - mark.step) > 2) {
				// checkpoints do not work here
				s_plan.turnOff();
				restartAttempt(play);
				return;
			}
		}
		s_search.begin(s_from);
		s_upSteps = 2;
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
			s_plan = pathfinder::Checkpoints();
		}
		s_plan.askFull();
		s_canResume = false;
		s_dead = false;
		s_hopeless = false;
		s_held = false;
		findDBlocks(play);
		// the search presses the button itself
		macro::setRecording(false);
		macro::setPlaying(false);
		s_running = true;
		s_restart = true;
		if (!s_tainted) s_testModeBefore = play->m_isTestMode;
		s_tainted = false;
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
		// passed from a checkpoint: it counts only after it works from 0
		if (s_from > 0) {
			s_plan.askFull();
			s_dead = true;
			s_restart = true;
			return;
		}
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
		s_tainted = false;
		s_label = nullptr;
		s_marks.clear();
		s_dBlocks.clear();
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
		if (attemptOver(currentStep(this), false, this->getCurrentPercent())) {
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
		if (s_tainted && !s_running) {
			// a StartPos chosen since then keeps test mode on
			m_isTestMode = s_testModeBefore || m_startPosObject;
			s_tainted = false;
		}
		PlayLayer::resetLevel();
		if (s_running && !s_resetting) {
			s_dead = true;
			s_restart = true;
			s_plan.askFull();
		}
	}

	// the game must not add checkpoints of its own among those of the search
	void storeCheckpoint(CheckpointObject* checkpoint) {
		if (s_running && !s_storing) return;
		PlayLayer::storeCheckpoint(checkpoint);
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
			char const* how = s_from > 0 ? "from a checkpoint" : "from 0%";
			s_label->setString(fmt::format("Pathfinder {}, {}. Stop it in the menu", pathfinder::status(), how).c_str());
		}

		if (s_hopeless && !m_isPaused) {
			s_hopeless = false;
			if (!attemptOver(0, true, this->getCurrentPercent())) {
				gaveUpNotice();
				this->resetLevel();
				return;
			}
			s_restart = true;
		}

		if (!s_restart) {
			if (!s_dead && !m_isPaused) keepMark(this);
			return;
		}
		if (m_isPaused) return;
		s_restart = false;
		s_attempts++;
		restartAttempt(this);
		// nothing from the old attempt may act in the new one
		m_queuedButtons.clear();
		press(this, false);
		s_dead = false;

		// a StartPos makes the attempt begin in the middle, where a macro cannot start
		if (s_from == 0 && currentStep(this) > 1) {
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
				auto sample = look(m_player1);
				if (sample.mode == pathfinder::Mode::Wave) sample.slide = slideSide(m_player1);
				auto action = s_search.step(step, sample);
				s_upSteps = action == pathfinder::Action::Up ? s_upSteps + 1 : 0;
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
