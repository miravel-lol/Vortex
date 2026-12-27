// StartPos switcher, exact percent, CPS counter and music that follows the speedhack.
#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <chrono>
#include <deque>
#include <vector>

using namespace geode::prelude;

namespace {
	bool enabled(char const* key) {
		return Mod::get()->getSavedValue<bool>(key, false);
	}

	double now() {
		return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	std::deque<double> s_clicks;  // times of the clicks of the last second
	int s_total = 0;              // clicks of this attempt
	bool s_pitched = false;       // the music speed was changed by us

	void setMusicPitch(float pitch) {
		auto audio = FMODAudioEngine::sharedEngine();
		if (audio && audio->m_backgroundMusicChannel) audio->m_backgroundMusicChannel->setPitch(pitch);
	}

	void updateMusicSpeed() {
		if (enabled("opt-music-speed")) {
			float speed = Mod::get()->getSavedValue<float>("speed", 1.f);
			setMusicPitch(std::clamp(speed, 0.01f, 10.f));
			s_pitched = true;
		} else if (s_pitched) {
			setMusicPitch(1.f);
			s_pitched = false;
		}
	}
}

class $modify(ToolsBaseLayer, GJBaseGameLayer) {
	void handleButton(bool down, int button, bool isPlayer1) {
		auto play = PlayLayer::get();
		if (down && button == 1 && isPlayer1 && play && static_cast<GJBaseGameLayer*>(play) == this) {
			s_clicks.push_back(now());
			s_total++;
		}
		GJBaseGameLayer::handleButton(down, button, isPlayer1);
	}
};

class $modify(ToolsPlayLayer, PlayLayer) {
	struct Fields {
		std::vector<StartPosObject*> starts;
		int current = -1;  // -1 is the beginning of the level
		CCMenu* menu = nullptr;
		CCLabelBMFont* startLabel = nullptr;
		CCLabelBMFont* cpsLabel = nullptr;
	};

	bool init(GJGameLevel* level, bool dontCreateObjects) {
		s_clicks.clear();
		s_total = 0;
		return PlayLayer::init(level, dontCreateObjects);
	}

	// ----- StartPos switcher -----

	void addObject(GameObject* object) {
		if (object && object->m_objectID == 31) {
			auto start = static_cast<StartPosObject*>(object);
			if (!start->m_startSettings || !start->m_startSettings->m_disableStartPos) {
				m_fields->starts.push_back(start);
			}
		}
		PlayLayer::addObject(object);
	}

	void createObjectsFromSetupFinished() {
		PlayLayer::createObjectsFromSetupFinished();
		auto& starts = m_fields->starts;
		std::sort(starts.begin(), starts.end(), [](StartPosObject* a, StartPosObject* b) {
			return a->getPositionX() < b->getPositionX();
		});
		for (int i = 0; i < static_cast<int>(starts.size()); i++) {
			if (starts[i] == m_startPosObject) m_fields->current = i;
		}
	}

	CCMenuItemSpriteExtra* makeArrow(char const* text, SEL_MenuHandler callback) {
		auto node = CCNode::create();
		node->setContentSize(CCSize(34.f, 30.f));

		auto label = CCLabelBMFont::create(text, "bigFont.fnt");
		label->setScale(0.7f);
		label->setOpacity(190);
		label->setPosition(ccp(17.f, 16.f));
		node->addChild(label);

		return CCMenuItemSpriteExtra::create(node, this, callback);
	}

	void createStartButtons() {
		auto menu = CCMenu::create();
		menu->setPosition(ccp(0.f, 0.f));

		auto prev = this->makeArrow("<", menu_selector(ToolsPlayLayer::onPrevStart));
		prev->setPosition(ccp(24.f, 24.f));
		menu->addChild(prev);

		auto next = this->makeArrow(">", menu_selector(ToolsPlayLayer::onNextStart));
		next->setPosition(ccp(118.f, 24.f));
		menu->addChild(next);

		auto label = CCLabelBMFont::create("", "bigFont.fnt");
		label->setScale(0.4f);
		label->setOpacity(190);
		label->setPosition(ccp(71.f, 24.f));
		menu->addChild(label);

		m_uiLayer->addChild(menu, 100);
		m_fields->menu = menu;
		m_fields->startLabel = label;
	}

	void onPrevStart(CCObject*) {
		this->switchStart(m_fields->current - 1);
	}

	void onNextStart(CCObject*) {
		this->switchStart(m_fields->current + 1);
	}

	void switchStart(int index) {
		int count = static_cast<int>(m_fields->starts.size());
		if (count == 0 || m_hasCompletedLevel) return;
		if (index >= count) index = -1;
		if (index < -1) index = count - 1;
		m_fields->current = index;

		StartPosObject* start = index < 0 ? nullptr : m_fields->starts[index];
		if (start != m_startPosObject) {
			if (start) start->retain();
			if (m_startPosObject) m_startPosObject->release();
			m_startPosObject = start;
		}
		m_isTestMode = start != nullptr;

		if (m_isPracticeMode) this->removeAllCheckpoints();
		this->resetLevel();
		this->startMusic();
		this->updateTestModeLabel();
	}

	void updateStartButtons() {
		bool on = enabled("opt-startpos") && !m_fields->starts.empty();
		if (on && !m_fields->menu && m_uiLayer) this->createStartButtons();
		if (!m_fields->menu) return;

		m_fields->menu->setVisible(on);
		m_fields->menu->setEnabled(on);
		if (!on) return;

		auto text = fmt::format("{}/{}", m_fields->current + 1, m_fields->starts.size());
		if (text != m_fields->startLabel->getString()) m_fields->startLabel->setString(text.c_str());
	}

	// ----- CPS counter -----

	void updateCps() {
		bool on = enabled("opt-cps");
		if (on && !m_fields->cpsLabel && m_uiLayer) {
			auto label = CCLabelBMFont::create("", "chatFont.fnt");
			label->setScale(0.55f);
			label->setOpacity(200);
			label->setAnchorPoint(ccp(0.f, 1.f));
			label->setPosition(ccp(6.f, CCDirector::get()->getWinSize().height - 18.f));
			m_uiLayer->addChild(label, 100);
			m_fields->cpsLabel = label;
		}
		if (!m_fields->cpsLabel) return;

		m_fields->cpsLabel->setVisible(on);
		if (!on) return;

		double limit = now() - 1.0;
		while (!s_clicks.empty() && s_clicks.front() < limit) s_clicks.pop_front();

		auto text = fmt::format("CPS {}  |  Clicks {}", s_clicks.size(), s_total);
		if (text != m_fields->cpsLabel->getString()) m_fields->cpsLabel->setString(text.c_str());
	}

	// ----- hooks -----

	void updateProgressbar() {
		PlayLayer::updateProgressbar();
		if (!enabled("opt-exact-percent") || !m_percentageLabel) return;
		// platformer levels show time there
		if (m_level && m_level->isPlatformer()) return;
		float percent = std::clamp(this->getCurrentPercent(), 0.f, 100.f);
		m_percentageLabel->setString(fmt::format("{:.2f}%", percent).c_str());
	}

	void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);
		this->updateStartButtons();
		this->updateCps();
		updateMusicSpeed();
	}

	void resetLevel() {
		s_clicks.clear();
		s_total = 0;
		PlayLayer::resetLevel();
	}

	void onQuit() {
		if (s_pitched) {
			setMusicPitch(1.f);
			s_pitched = false;
		}
		PlayLayer::onQuit();
	}
};
