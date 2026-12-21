#include <Geode/Geode.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

using namespace geode::prelude;

static const float SPEEDS[] = {0.25f, 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f, 3.0f};
static const int SPEED_COUNT = sizeof(SPEEDS) / sizeof(SPEEDS[0]);

static bool isNoclip() {
	return Mod::get()->getSavedValue<bool>("noclip", false);
}

static float getSpeed() {
	return Mod::get()->getSavedValue<float>("speed", 1.f);
}

static bool anyCheatActive() {
	return isNoclip() || getSpeed() != 1.f;
}

static void applySpeed(float speed) {
	Mod::get()->setSavedValue<float>("speed", speed);
	CCDirector::get()->getScheduler()->setTimeScale(speed);
}

$on_mod(Loaded) {
	CCDirector::get()->getScheduler()->setTimeScale(getSpeed());
}

class CheatMenuPopup : public Popup {
protected:
	CCLabelBMFont* m_speedLabel = nullptr;

	bool init() {
		if (!Popup::init(280.f, 220.f)) return false;

		this->setID("vortex-popup"_spr);
		this->setTitle("Vortex");

		auto noclipToggle = CCMenuItemToggler::createWithStandardSprites(
			this, menu_selector(CheatMenuPopup::onNoclip), 0.7f
		);
		noclipToggle->toggle(isNoclip());
		m_buttonMenu->addChildAtPosition(noclipToggle, Anchor::Center, ccp(-80, 30));

		auto noclipLabel = CCLabelBMFont::create("Noclip", "bigFont.fnt");
		noclipLabel->setScale(0.55f);
		noclipLabel->setAnchorPoint(ccp(0, 0.5f));
		m_mainLayer->addChildAtPosition(noclipLabel, Anchor::Center, ccp(-55, 30));

		auto speedTitle = CCLabelBMFont::create("Speed", "bigFont.fnt");
		speedTitle->setScale(0.55f);
		m_mainLayer->addChildAtPosition(speedTitle, Anchor::Center, ccp(0, -10));

		auto minusSpr = ButtonSprite::create("-");
		auto minusBtn = CCMenuItemSpriteExtra::create(
			minusSpr, this, menu_selector(CheatMenuPopup::onSpeedDown)
		);
		m_buttonMenu->addChildAtPosition(minusBtn, Anchor::Center, ccp(-70, -40));

		auto plusSpr = ButtonSprite::create("+");
		auto plusBtn = CCMenuItemSpriteExtra::create(
			plusSpr, this, menu_selector(CheatMenuPopup::onSpeedUp)
		);
		m_buttonMenu->addChildAtPosition(plusBtn, Anchor::Center, ccp(70, -40));

		m_speedLabel = CCLabelBMFont::create("1.00x", "goldFont.fnt");
		m_speedLabel->setScale(0.8f);
		m_mainLayer->addChildAtPosition(m_speedLabel, Anchor::Center, ccp(0, -40));
		this->refreshSpeedLabel();

		return true;
	}

	void refreshSpeedLabel() {
		m_speedLabel->setString(fmt::format("{:.2f}x", getSpeed()).c_str());
	}

	int currentSpeedIndex() {
		float current = getSpeed();
		int best = 3;
		float bestDiff = 1000.f;
		for (int i = 0; i < SPEED_COUNT; i++) {
			float diff = std::abs(SPEEDS[i] - current);
			if (diff < bestDiff) {
				bestDiff = diff;
				best = i;
			}
		}
		return best;
	}

	void onNoclip(CCObject* sender) {
		auto toggler = static_cast<CCMenuItemToggler*>(sender);
		Mod::get()->setSavedValue<bool>("noclip", !toggler->isToggled());
	}

	void onSpeedDown(CCObject*) {
		int i = this->currentSpeedIndex();
		if (i > 0) applySpeed(SPEEDS[i - 1]);
		this->refreshSpeedLabel();
	}

	void onSpeedUp(CCObject*) {
		int i = this->currentSpeedIndex();
		if (i < SPEED_COUNT - 1) applySpeed(SPEEDS[i + 1]);
		this->refreshSpeedLabel();
	}

public:
	static CheatMenuPopup* create() {
		auto ret = new CheatMenuPopup();
		if (ret->init()) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

class VortexBubble : public CCLayer {
protected:
	CCSprite* m_bubble = nullptr;
	float m_baseScale = 1.f;
	CCPoint m_touchStart = ccp(0, 0);
	CCPoint m_grabOffset = ccp(0, 0);
	bool m_moved = false;

	bool init() override {
		if (!CCLayer::init()) return false;

		m_bubble = CCSprite::create("bubble.png"_spr);
		if (!m_bubble) {
			log::error("Vortex: bubble.png not found, using fallback sprite");
			m_bubble = CCSprite::createWithSpriteFrameName("GJ_button_01.png");
		}
		if (!m_bubble) return false;

		m_baseScale = 38.f / m_bubble->getContentSize().width;
		m_bubble->setScale(m_baseScale);
		this->addChild(m_bubble);

		auto winSize = CCDirector::get()->getWinSize();
		float fx = Mod::get()->getSavedValue<float>("bubble-x", 0.06f);
		float fy = Mod::get()->getSavedValue<float>("bubble-y", 0.85f);
		m_bubble->setPosition(ccp(fx * winSize.width, fy * winSize.height));

		this->setTouchEnabled(true);
		return true;
	}

	void registerWithTouchDispatcher() override {
		CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -600, true);
	}

	float radius() {
		return m_bubble->getContentSize().width * m_baseScale / 2.f;
	}

	void savePosition() {
		auto winSize = CCDirector::get()->getWinSize();
		auto pos = m_bubble->getPosition();
		Mod::get()->setSavedValue<float>("bubble-x", pos.x / winSize.width);
		Mod::get()->setSavedValue<float>("bubble-y", pos.y / winSize.height);
	}

	void openMenu() {
		auto scene = CCDirector::get()->getRunningScene();
		if (!scene) return;
		if (scene->getChildByID("vortex-popup"_spr)) return;
		CheatMenuPopup::create()->show();
	}

public:
	bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
		auto pos = this->convertToNodeSpace(touch->getLocation());
		if (ccpDistance(pos, m_bubble->getPosition()) > this->radius()) return false;

		m_grabOffset = ccpSub(m_bubble->getPosition(), pos);
		m_touchStart = pos;
		m_moved = false;
		m_bubble->setScale(m_baseScale * 0.9f);
		return true;
	}

	void ccTouchMoved(CCTouch* touch, CCEvent*) override {
		auto pos = this->convertToNodeSpace(touch->getLocation());
		if (!m_moved && ccpDistance(pos, m_touchStart) > 8.f) m_moved = true;
		if (!m_moved) return;

		auto winSize = CCDirector::get()->getWinSize();
		float r = this->radius();
		auto target = ccpAdd(pos, m_grabOffset);
		target.x = std::clamp(target.x, r, winSize.width - r);
		target.y = std::clamp(target.y, r, winSize.height - r);
		m_bubble->setPosition(target);
	}

	void ccTouchEnded(CCTouch*, CCEvent*) override {
		m_bubble->setScale(m_baseScale);
		if (m_moved) {
			this->savePosition();
		} else {
			this->openMenu();
		}
	}

	void ccTouchCancelled(CCTouch*, CCEvent*) override {
		m_bubble->setScale(m_baseScale);
		if (m_moved) this->savePosition();
	}

	static VortexBubble* create() {
		auto ret = new VortexBubble();
		if (ret->init()) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

// Bubble on every scene, except inside a level or the editor.
class $modify(VortexDirector, CCDirector) {
	void willSwitchToScene(CCScene* newScene) {
		CCDirector::willSwitchToScene(newScene);

		if (!newScene) return;
		if (typeinfo_cast<CCTransitionScene*>(newScene)) return;
		if (newScene->getChildByType<PlayLayer>(0)) return;
		if (newScene->getChildByType<LevelEditorLayer>(0)) return;
		if (newScene->getChildByID("vortex-bubble"_spr)) return;

		if (auto bubble = VortexBubble::create()) {
			bubble->setID("vortex-bubble"_spr);
			newScene->addChild(bubble, 100);
		}
	}
};

class $modify(CheatPlayLayer, PlayLayer) {
	void destroyPlayer(PlayerObject* player, GameObject* object) {
		if (object == m_anticheatSpike || !isNoclip()) {
			PlayLayer::destroyPlayer(player, object);
		}
	}

	void levelComplete() {
		bool safe = Mod::get()->getSettingValue<bool>("safe-mode");
		if (safe && anyCheatActive()) {
			Notification::create(
				"Cheats active: completion not saved",
				NotificationIcon::Warning
			)->show();
			this->resetLevel();
			return;
		}
		PlayLayer::levelComplete();
	}
};

// Menu button in the pause menu (the bubble is hidden inside a level).
class $modify(VortexPauseLayer, PauseLayer) {
	void customSetup() {
		PauseLayer::customSetup();

		auto sprite = CCSprite::create("bubble.png"_spr);
		if (!sprite) sprite = CCSprite::createWithSpriteFrameName("GJ_button_01.png");
		sprite->setScale(36.f / sprite->getContentSize().width);

		auto btn = CCMenuItemSpriteExtra::create(
			sprite, this, menu_selector(VortexPauseLayer::onVortex)
		);
		btn->setID("vortex-pause-button"_spr);

		if (auto menu = this->getChildByID("right-button-menu")) {
			menu->addChild(btn);
			menu->updateLayout();
		} else {
			auto winSize = CCDirector::get()->getWinSize();
			auto fallbackMenu = CCMenu::create();
			fallbackMenu->setPosition(ccp(winSize.width - 40.f, 40.f));
			fallbackMenu->addChild(btn);
			this->addChild(fallbackMenu, 10);
		}
	}

	void onVortex(CCObject*) {
		CheatMenuPopup::create()->show();
	}
};
