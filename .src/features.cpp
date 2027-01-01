// Hitbox trail, best-attempt ghost, smart StartPos, auto checkpoints,
// click display, level statistics and TPS bypass.
#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <vector>

#include "features.hpp"
#include "macro.hpp"
#include "pathfinder.hpp"
#include "themes.hpp"

using namespace geode::prelude;

namespace {
	bool option(char const* key) {
		return Mod::get()->getSavedValue<bool>(key, false);
	}

	// ----- TPS bypass -----

	const int TPS_VALUES[] = {240, 360, 480, 720};
	constexpr int TPS_COUNT = 4;

	float s_tick = 0.f;       // length of the step that is being run, 0 outside of our loop
	double s_tickRest = 0.0;  // time that did not fill a whole step yet
	bool s_tpsUsed = false;

	// ----- auto checkpoints -----

	const float DELAYS[] = {0.f, 0.5f, 1.f, 2.f, 3.f, 5.f};
	constexpr int DELAY_COUNT = 6;

	int delayIndex() {
		return std::clamp(Mod::get()->getSavedValue<int>("auto-cp", 0), 0, DELAY_COUNT - 1);
	}

	// ----- click display -----

	bool s_held[2][3] = {};    // player, then jump, left, right
	float s_flash[2][3] = {};  // fades after a press

	// ----- statistics -----

	features::Stats s_stats;
	std::string s_statsName;
	std::string s_statsKey;
	bool s_statsDirty = false;

	std::filesystem::path dataFolder(char const* name) {
		std::filesystem::path dir(Mod::get()->getSaveDir().string());
		dir /= name;
		std::error_code ec;
		std::filesystem::create_directories(dir, ec);
		return dir;
	}

	void saveStats() {
		if (!s_statsDirty || s_statsKey.empty()) return;
		std::ofstream file(dataFolder("stats") / (s_statsKey + ".txt"));
		file << s_stats.deaths << ' ' << s_stats.completes << ' ' << s_stats.seconds << ' ' << s_stats.best;
		for (int bin : s_stats.bins) file << ' ' << bin;
		s_statsDirty = false;
	}

	void loadStats() {
		s_stats = features::Stats();
		s_statsDirty = false;
		if (s_statsKey.empty()) return;
		std::ifstream file(dataFolder("stats") / (s_statsKey + ".txt"));
		if (!file) return;
		features::Stats read;
		file >> read.deaths >> read.completes >> read.seconds >> read.best;
		for (int& bin : read.bins) file >> bin;
		if (file) s_stats = read;
	}

	// ----- best attempt ghost -----

	constexpr float GHOST_RATE = 30.f;  // points per second of level time
	constexpr uint32_t GHOST_MAX = 30 * 60 * 20;

	struct Point {
		float x, y, size;
	};

	struct Path {
		float percent = 0.f;
		std::vector<Point> points;
	};

	Path loadGhost(std::string const& key) {
		Path path;
		if (key.empty()) return path;
		std::ifstream file(dataFolder("ghosts") / (key + ".bin"), std::ios::binary);
		uint32_t count = 0;
		float percent = 0.f;
		if (!file.read(reinterpret_cast<char*>(&percent), sizeof(percent))) return path;
		if (!file.read(reinterpret_cast<char*>(&count), sizeof(count)) || count > GHOST_MAX) return path;
		path.points.resize(count);
		if (!file.read(reinterpret_cast<char*>(path.points.data()), count * sizeof(Point))) {
			path.points.clear();
			return path;
		}
		path.percent = percent;
		return path;
	}

	void saveGhost(std::string const& key, Path const& path) {
		if (key.empty()) return;
		std::ofstream file(dataFolder("ghosts") / (key + ".bin"), std::ios::binary);
		uint32_t count = static_cast<uint32_t>(path.points.size());
		file.write(reinterpret_cast<char const*>(&path.percent), sizeof(path.percent));
		file.write(reinterpret_cast<char const*>(&count), sizeof(count));
		file.write(reinterpret_cast<char const*>(path.points.data()), count * sizeof(Point));
	}

	// ----- drawing -----

	// draw nodes want colors already multiplied by their alpha
	ccColor4F paint(ccColor3B c, float a) {
		return ccc4f(c.r / 255.f * a, c.g / 255.f * a, c.b / 255.f * a, a);
	}

	void quad(CCDrawNode* d, CCPoint a, CCPoint b, CCPoint c, CCPoint e, ccColor4F fill) {
		CCPoint points[4] = {a, b, c, e};
		d->drawPolygon(points, 4, fill, 0.f, ccc4f(0.f, 0.f, 0.f, 0.f));
	}

	void fillRect(CCDrawNode* d, float x, float y, float w, float h, ccColor4F fill) {
		quad(d, ccp(x, y), ccp(x + w, y), ccp(x + w, y + h), ccp(x, y + h), fill);
	}

	void outline(CCDrawNode* d, float x, float y, float w, float h, float half, ccColor4F color) {
		d->drawSegment(ccp(x, y), ccp(x + w, y), half, color);
		d->drawSegment(ccp(x + w, y), ccp(x + w, y + h), half, color);
		d->drawSegment(ccp(x + w, y + h), ccp(x, y + h), half, color);
		d->drawSegment(ccp(x, y + h), ccp(x, y), half, color);
	}

	void outlineRect(CCDrawNode* d, CCRect const& r, float half, ccColor4F color) {
		outline(d, r.origin.x, r.origin.y, r.size.width, r.size.height, half, color);
	}

	CCDrawNode* makeDrawNode() {
		auto draw = CCDrawNode::create();
		// by default the game only draws inside an area it sets itself
		draw->m_bUseArea = false;
		return draw;
	}
}

namespace features {
	int tps() {
		int saved = Mod::get()->getSavedValue<int>("tps", 240);
		for (int value : TPS_VALUES) {
			if (value == saved) return value;
		}
		return 240;
	}

	void cycleTps() {
		int current = tps();
		for (int i = 0; i < TPS_COUNT; i++) {
			if (TPS_VALUES[i] == current) {
				Mod::get()->setSavedValue<int>("tps", TPS_VALUES[(i + 1) % TPS_COUNT]);
				return;
			}
		}
	}

	bool usedTpsThisAttempt() {
		return s_tpsUsed;
	}

	float autoCheckpointDelay() {
		return DELAYS[delayIndex()];
	}

	void cycleAutoCheckpoint() {
		Mod::get()->setSavedValue<int>("auto-cp", (delayIndex() + 1) % DELAY_COUNT);
	}

	Stats const& stats() {
		return s_stats;
	}

	std::string statsName() {
		return s_statsName;
	}

	void resetStats() {
		s_stats = Stats();
		s_statsDirty = true;
		saveStats();
	}
}

class $modify(FeaturesBaseLayer, GJBaseGameLayer) {
	void handleButton(bool down, int button, bool isPlayer1) {
		auto play = PlayLayer::get();
		if (play && static_cast<GJBaseGameLayer*>(play) == this && button >= 1 && button <= 3) {
			int player = isPlayer1 ? 0 : 1;
			if (down && !s_held[player][button - 1]) s_flash[player][button - 1] = 1.f;
			s_held[player][button - 1] = down;
		}
		GJBaseGameLayer::handleButton(down, button, isPlayer1);
	}

	// more steps per second: the game is advanced by one short step at a time
	void update(float dt) {
		auto play = PlayLayer::get();
		int rate = features::tps();
		bool bypass = rate > 240 && play && static_cast<GJBaseGameLayer*>(play) == this &&
			!play->m_isPaused && !play->m_hasCompletedLevel && !m_levelEndAnimationStarted &&
			m_resumeTimer <= 0 && m_player1 && !m_player1->m_isDead &&
			// the frame stepper and the macro bot count in normal steps
			!option("opt-frame-step") && !macro::isRecording() && !macro::isPlaying();

		if (!bypass) {
			s_tickRest = 0.0;
			GJBaseGameLayer::update(dt);
			return;
		}

		s_tpsUsed = true;
		double step = std::clamp(m_gameState.m_timeWarp, 0.01f, 1.f) / static_cast<double>(rate);
		s_tickRest += dt;
		int count = static_cast<int>(s_tickRest / step);
		// after a long freeze the lost time is dropped instead of catching up
		if (count > rate / 10) {
			count = rate / 10;
			s_tickRest = count * step;
		}
		s_tickRest -= count * step;

		for (int i = 0; i < count; i++) {
			if (!m_player1 || m_player1->m_isDead || play->m_hasCompletedLevel) break;
			s_tick = static_cast<float>(step);
			m_extraDelta = 0.0;
			GJBaseGameLayer::update(s_tick);
		}
		s_tick = 0.f;
	}

	double getModifiedDelta(float dt) {
		if (s_tick > 0.f) return s_tick;
		return GJBaseGameLayer::getModifiedDelta(dt);
	}
};

class $modify(FeaturesPlayLayer, PlayLayer) {
	struct Fields {
		CCDrawNode* world = nullptr;  // trail and ghost, inside the level
		CCDrawNode* screen = nullptr; // click display
		double lastReal = 0.0;

		// hitbox trail
		std::deque<CCRect> trail;
		std::deque<CCRect> lastTrail;
		bool hasImpact = false;
		CCRect impactPlayer;
		CCRect impactObject;

		// ghost
		std::string ghostKey;
		Path best;
		Path run;
		bool runValid = true;

		// smart start
		std::deque<std::pair<Ref<CheckpointObject>, std::pair<float, float>>> safe;  // time, percent
		Ref<CheckpointObject> offer;
		float offerPercent = 0.f;
		float offerLeft = 0.f;
		float safeClock = 0.f;
		float attemptClock = 0.f;
		CCMenu* offerMenu = nullptr;

		// auto checkpoints
		Ref<CheckpointObject> pending;
		float sincePoint = 0.f;
		float pendingFor = 0.f;

		bool deathSeen = false;
	};

	bool init(GJGameLevel* level, bool dontCreateObjects) {
		saveStats();
		s_statsName = level ? std::string(level->m_levelName) : std::string();
		int id = level ? level->m_levelID.value() : 0;
		// levels from the editor have no number, their numbers are kept until the game closes
		s_statsKey = id > 0 ? std::to_string(id) : std::string();
		loadStats();
		s_tickRest = 0.0;
		s_tpsUsed = false;
		for (int p = 0; p < 2; p++) {
			for (int b = 0; b < 3; b++) {
				s_held[p][b] = false;
				s_flash[p][b] = 0.f;
			}
		}
		if (!PlayLayer::init(level, dontCreateObjects)) return false;
		m_fields->ghostKey = s_statsKey;
		m_fields->best = loadGhost(s_statsKey);
		return true;
	}

	// an attempt from the very beginning without help
	bool fairAttempt() {
		return !m_isPracticeMode && !m_isTestMode && !Mod::get()->getSavedValue<bool>("noclip", false) && !macro::isPlaying();
	}

	// the current run is kept when it got further than the best one
	void keepRun(float percent) {
		auto f = m_fields.self();
		if (!f->runValid || percent <= f->best.percent || f->run.points.size() < 2) return;
		f->run.percent = percent;
		f->best = f->run;
		saveGhost(f->ghostKey, f->best);
	}

	void destroyPlayer(PlayerObject* player, GameObject* object) {
		PlayLayer::destroyPlayer(player, object);
		auto f = m_fields.self();
		if (object == m_anticheatSpike || !player || !player->m_isDead || f->deathSeen) return;
		// deaths of the search are not the player's
		if (pathfinder::isRunning()) return;
		f->deathSeen = true;

		float percent = std::clamp(this->getCurrentPercent(), 0.f, 100.f);

		// where it ended
		f->hasImpact = true;
		f->impactPlayer = player->getObjectRect();
		f->impactObject = object ? object->getObjectRect() : CCRect(0.f, 0.f, 0.f, 0.f);

		s_stats.deaths++;
		s_stats.bins[std::clamp(static_cast<int>(percent / 5.f), 0, 19)]++;
		if (this->fairAttempt() && percent > s_stats.best) s_stats.best = percent;
		s_statsDirty = true;
		saveStats();

		this->keepRun(percent);
		this->offerStart();
		f->pending = nullptr;
	}

	void levelComplete() {
		if (m_fields->runValid && this->fairAttempt()) {
			s_stats.best = 100.f;
			this->keepRun(100.f);
		}
		s_stats.completes++;
		s_statsDirty = true;
		saveStats();
		PlayLayer::levelComplete();
	}

	void resetLevel() {
		auto f = m_fields.self();
		if (!f->trail.empty()) {
			f->lastTrail = std::move(f->trail);
			f->trail.clear();
		}
		f->hasImpact = false;
		f->deathSeen = false;
		f->run = Path();
		f->runValid = true;
		f->safe.clear();
		f->safeClock = 0.f;
		f->attemptClock = 0.f;
		f->pending = nullptr;
		f->sincePoint = 0.f;
		s_tpsUsed = false;
		s_tickRest = 0.0;
		PlayLayer::resetLevel();
	}

	void onQuit() {
		saveStats();
		auto f = m_fields.self();
		f->safe.clear();
		f->offer = nullptr;
		f->pending = nullptr;
		PlayLayer::onQuit();
	}

	// ----- smart start -----

	void offerStart() {
		auto f = m_fields.self();
		if (!option("opt-smart-start") || m_isPracticeMode || pathfinder::isRunning()) return;
		// the newest saved place that is at least a second before the death
		for (auto it = f->safe.rbegin(); it != f->safe.rend(); ++it) {
			if (f->attemptClock - it->second.first < 1.f) continue;
			f->offer = it->first;
			f->offerPercent = it->second.second;
			f->offerLeft = 6.f;
			this->showOffer();
			return;
		}
	}

	void showOffer() {
		auto f = m_fields.self();
		if (!m_uiLayer) return;
		if (f->offerMenu) f->offerMenu->removeFromParent();

		auto menu = CCMenu::create();
		menu->setPosition(ccp(CCDirector::get()->getWinSize().width / 2.f, 42.f));
		auto sprite = ButtonSprite::create(
			fmt::format("Practice from {}%", static_cast<int>(f->offerPercent)).c_str(), "bigFont.fnt", "GJ_button_01.png", 0.8f
		);
		sprite->setScale(0.7f);
		menu->addChild(CCMenuItemSpriteExtra::create(sprite, this, menu_selector(FeaturesPlayLayer::onOffer)));
		m_uiLayer->addChild(menu, 101);
		f->offerMenu = menu;
	}

	void hideOffer() {
		auto f = m_fields.self();
		if (f->offerMenu) f->offerMenu->removeFromParent();
		f->offerMenu = nullptr;
		f->offerLeft = 0.f;
	}

	void onOffer(CCObject*) {
		// after the button has finished its own work
		this->runAction(CCSequence::create(
			CCDelayTime::create(0.f),
			CCCallFunc::create(this, callfunc_selector(FeaturesPlayLayer::startPractice)),
			nullptr
		));
	}

	void startPractice() {
		Ref<CheckpointObject> point = m_fields->offer;
		this->hideOffer();
		if (!point || m_hasCompletedLevel) return;
		if (!m_isPracticeMode) this->togglePracticeMode(true);
		this->removeAllCheckpoints();
		this->storeCheckpoint(point);
		this->resetLevel();
	}

	void rememberSafePlace(float dt) {
		auto f = m_fields.self();
		if (pathfinder::isRunning()) return;
		f->safeClock += dt;
		if (!option("opt-smart-start") || m_isPracticeMode || f->safeClock < 0.5f) return;
		f->safeClock = 0.f;
		auto point = this->createCheckpoint();
		if (!point) return;
		float percent = std::clamp(this->getCurrentPercent(), 0.f, 100.f);
		f->safe.push_back({point, {f->attemptClock, percent}});
		while (f->safe.size() > 6) f->safe.pop_front();
	}

	// ----- auto checkpoints -----

	void autoCheckpoint(float dt) {
		auto f = m_fields.self();
		// the search keeps checkpoints of its own
		if (pathfinder::isRunning()) return;
		float delay = features::autoCheckpointDelay();
		if (!m_isPracticeMode || delay <= 0.f) {
			f->pending = nullptr;
			f->sincePoint = 0.f;
			return;
		}

		f->sincePoint += dt;
		if (f->pending) {
			// placed only after the player survived a bit further
			f->pendingFor += dt;
			if (f->pendingFor >= 0.4f) {
				this->storeCheckpoint(f->pending);
				f->pending = nullptr;
			}
			return;
		}

		auto p = m_player1;
		bool steady = p->m_isOnGround || p->m_isShip || p->m_isBird || p->m_isDart || p->m_isSwing;
		if (f->sincePoint < delay || !steady) return;
		f->pending = this->createCheckpoint();
		f->pendingFor = 0.f;
		f->sincePoint = 0.f;
	}

	// ----- every frame -----

	void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);

		auto f = m_fields.self();
		// real time, so the speedhack does not change these timers
		double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
		float real = f->lastReal > 0.0 ? static_cast<float>(std::min(now - f->lastReal, 0.1)) : 0.f;
		f->lastReal = now;

		bool playing = m_player1 && !m_player1->m_isDead && !m_isPaused && !m_hasCompletedLevel;
		if (playing) {
			s_stats.seconds += real;
			s_statsDirty = true;
			f->attemptClock += dt;
			this->recordTrail();
			this->recordRun();
			this->rememberSafePlace(dt);
			this->autoCheckpoint(dt);
		}

		if (f->offerLeft > 0.f) {
			f->offerLeft -= real;
			if (f->offerLeft <= 0.f || !option("opt-smart-start")) this->hideOffer();
		}

		this->drawWorld();
		this->drawClicks(real);
	}

	void recordTrail() {
		auto f = m_fields.self();
		if (!option("opt-hit-trail")) {
			f->trail.clear();
			f->lastTrail.clear();
			return;
		}
		CCRect rect = m_player1->getObjectRect();
		if (!f->trail.empty()) {
			auto const& last = f->trail.back();
			float dx = rect.origin.x - last.origin.x, dy = rect.origin.y - last.origin.y;
			if (dx * dx + dy * dy < 16.f) return;
		}
		f->trail.push_back(rect);
		while (f->trail.size() > 4000) f->trail.pop_front();
	}

	void recordRun() {
		auto f = m_fields.self();
		if (!this->fairAttempt()) f->runValid = false;
		if (!f->runValid) return;

		size_t index = static_cast<size_t>(std::max(m_gameState.m_levelTime, 0.0) * GHOST_RATE);
		if (index >= GHOST_MAX) return;
		Point point = {m_player1->getPositionX(), m_player1->getPositionY(), m_player1->getObjectRect().size.width};
		while (f->run.points.size() <= index) f->run.points.push_back(point);
	}

	void drawWorld() {
		auto f = m_fields.self();
		bool trail = option("opt-hit-trail");
		bool ghost = option("opt-ghost");
		if (!f->world) {
			if ((!trail && !ghost) || !m_objectLayer) return;
			f->world = makeDrawNode();
			m_objectLayer->addChild(f->world, 9990);
		}
		auto d = f->world;
		d->clear();
		if (!m_player1) return;

		ccColor3B accent = themes::accent(themes::current());
		float middle = m_player1->getPositionX();
		// only what can be on the screen is drawn
		auto visible = [middle](float x) {
			return std::abs(x - middle) < 500.f;
		};

		if (trail) {
			for (auto const& rect : f->lastTrail) {
				if (visible(rect.origin.x)) outlineRect(d, rect, 0.25f, paint({255, 255, 255}, 0.18f));
			}
			for (auto const& rect : f->trail) {
				if (visible(rect.origin.x)) outlineRect(d, rect, 0.35f, paint(accent, 0.75f));
			}
			if (f->hasImpact) {
				auto const& hit = f->impactObject;
				if (hit.size.width > 0.f) {
					fillRect(d, hit.origin.x, hit.origin.y, hit.size.width, hit.size.height, paint({255, 214, 40}, 0.35f));
					outlineRect(d, hit, 0.9f, paint({255, 214, 40}, 1.f));
				}
				auto const& me = f->impactPlayer;
				fillRect(d, me.origin.x, me.origin.y, me.size.width, me.size.height, paint({255, 50, 50}, 0.4f));
				outlineRect(d, me, 0.9f, paint({255, 50, 50}, 1.f));
			}
		}

		if (ghost && !m_isPracticeMode && !m_isTestMode) {
			auto const& points = f->best.points;
			size_t index = static_cast<size_t>(std::max(m_gameState.m_levelTime, 0.0) * GHOST_RATE);
			// the way ahead
			for (size_t i = index; i + 1 < points.size() && i < index + 30; i++) {
				float a = 0.35f * (1.f - static_cast<float>(i - index) / 30.f);
				d->drawSegment(ccp(points[i].x, points[i].y), ccp(points[i + 1].x, points[i + 1].y), 0.8f, paint({255, 255, 255}, a));
			}
			if (index < points.size()) {
				auto const& p = points[index];
				float half = p.size / 2.f;
				fillRect(d, p.x - half, p.y - half, p.size, p.size, paint(accent, 0.3f));
				outline(d, p.x - half, p.y - half, p.size, p.size, 0.8f, paint({255, 255, 255}, 0.6f));
			}
		}
	}

	// ----- click display -----

	void drawClicks(float real) {
		auto f = m_fields.self();
		bool on = option("opt-clicks-show");
		if (!f->screen) {
			if (!on || !m_uiLayer) return;
			f->screen = makeDrawNode();
			m_uiLayer->addChild(f->screen, 90);
		}
		auto d = f->screen;
		d->clear();
		if (!on) return;

		bool arrows = m_level && m_level->isPlatformer();
		bool twoPlayers = m_gameState.m_isDualMode && m_levelSettings && m_levelSettings->m_twoPlayerMode;
		ccColor3B accent = themes::accent(themes::current());
		float right = CCDirector::get()->getWinSize().width - 12.f;
		const float SIZE = 28.f, GAP = 4.f;

		for (int player = 0; player < (twoPlayers ? 2 : 1); player++) {
			float y = 12.f + player * (SIZE + GAP);
			// jump stands on the right, the arrows left of it
			const int order[3] = {0, 2, 1};
			for (int slot = 0; slot < (arrows ? 3 : 1); slot++) {
				int button = order[slot];
				float x = right - (slot + 1) * SIZE - slot * GAP;
				float& flash = s_flash[player][button];
				flash = std::max(0.f, flash - real * 4.f);
				bool held = s_held[player][button];

				fillRect(d, x, y, SIZE, SIZE, held ? paint(accent, 0.75f) : paint({0, 0, 0}, 0.4f));
				outline(d, x, y, SIZE, SIZE, 0.7f, paint(accent, held ? 1.f : 0.6f));
				if (flash > 0.f) {
					float grow = (1.f - flash) * 6.f;
					outline(d, x - grow, y - grow, SIZE + grow * 2.f, SIZE + grow * 2.f, 0.8f, paint(accent, flash));
				}

				ccColor4F white = paint({255, 255, 255}, held ? 1.f : 0.6f);
				float cx = x + SIZE / 2.f, cy = y + SIZE / 2.f;
				CCPoint tri[3];
				if (button == 0) {
					tri[0] = ccp(cx - 7.f, cy - 5.f);
					tri[1] = ccp(cx + 7.f, cy - 5.f);
					tri[2] = ccp(cx, cy + 7.f);
				} else {
					float side = button == 1 ? -1.f : 1.f;
					tri[0] = ccp(cx - side * 5.f, cy - 7.f);
					tri[1] = ccp(cx + side * 7.f, cy);
					tri[2] = ccp(cx - side * 5.f, cy + 7.f);
				}
				d->drawPolygon(tri, 3, white, 0.f, ccc4f(0.f, 0.f, 0.f, 0.f));
			}
		}
	}
};
