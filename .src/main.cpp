#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

// ---------------------------------------------------------------
// Settings helpers
// ---------------------------------------------------------------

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

// Restore the saved speed when the game starts.
$on_mod(Loaded) {
	CCDirector::get()->getScheduler()->setTimeScale(getSpeed());
}

// ---------------------------------------------------------------
// The menu popup
// ---------------------------------------------------------------

class CheatMenuPopup : public Popup {
protected:
	CCLabelBMFont* m_speedLabel = nullptr;

	bool init() {
		if (!Popup::init(280.f, 220.f)) return false;

		this->setTitle("Vortex");

		// --- Noclip toggle ---
		auto noclipToggle = CCMenuItemToggler::createWithStandardSprites(
			this, menu_selector(CheatMenuPopup::onNoclip), 0.7f
		);
		noclipToggle->toggle(isNoclip());
		m_buttonMenu->addChildAtPosition(noclipToggle, Anchor::Center, ccp(-80, 30));

		auto noclipLabel = CCLabelBMFont::create("Noclip", "bigFont.fnt");
		noclipLabel->setScale(0.55f);
		noclipLabel->setAnchorPoint(ccp(0, 0.5f));
		m_mainLayer->addChildAtPosition(noclipLabel, Anchor::Center, ccp(-55, 30));

		// --- Speedhack ---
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
		// The toggler flips its state after this callback, so the new
		// value is the opposite of what it currently shows.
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

// ---------------------------------------------------------------
// Button in the main menu that opens the popup
// ---------------------------------------------------------------

class $modify(CheatMenuLayer, MenuLayer) {
	bool init() {
		if (!MenuLayer::init()) return false;

		auto sprite = ButtonSprite::create("Vortex");
		sprite->setScale(0.8f);
		auto button = CCMenuItemSpriteExtra::create(
			sprite, this, menu_selector(CheatMenuLayer::onOpenCheatMenu)
		);
		button->setID("cheat-menu-button"_spr);

		// Own menu at a fixed position (top-left), so it does not depend
		// on the layout of the game's built-in menus.
		auto winSize = CCDirector::get()->getWinSize();
		auto menu = CCMenu::create();
		menu->setID("cheat-menu"_spr);
		menu->setPosition(ccp(70.f, winSize.height - 30.f));
		menu->addChild(button);
		this->addChild(menu, 100);

		log::info("Vortex: menu button added");
		return true;
	}

	void onOpenCheatMenu(CCObject*) {
		CheatMenuPopup::create()->show();
	}
};

// ---------------------------------------------------------------
// Gameplay hooks
// ---------------------------------------------------------------

class $modify(CheatPlayLayer, PlayLayer) {
	void destroyPlayer(PlayerObject* player, GameObject* object) {
		// Always let the anti-cheat spike kill the player.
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
