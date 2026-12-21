#include <Geode/Geode.hpp>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

using namespace geode::prelude;

// ---------------------------------------------------------------
// Cheat state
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

$on_mod(Loaded) {
	CCDirector::get()->getScheduler()->setTimeScale(getSpeed());
}

// ---------------------------------------------------------------
// Menu style: palette and helpers
// ---------------------------------------------------------------

static const float PI_F = 3.14159265f;

static const int PALETTE_COUNT = 10;
static const ccColor3B PALETTE[PALETTE_COUNT] = {
	{139, 92, 246},   // purple
	{34, 211, 238},   // cyan
	{244, 114, 182},  // pink
	{59, 130, 246},   // blue
	{34, 197, 94},    // green
	{250, 204, 21},   // yellow
	{249, 115, 22},   // orange
	{239, 68, 68},    // red
	{11, 6, 32},      // night
	{255, 255, 255}   // white
};

static int colorIndex(int slot) {
	int v = Mod::get()->getSavedValue<int>(slot == 1 ? "ui-c1" : "ui-c2", slot == 1 ? 0 : 1);
	if (v < 0) v = 0;
	if (v >= PALETTE_COUNT) v = PALETTE_COUNT - 1;
	return v;
}

static bool isAnimated() {
	return Mod::get()->getSavedValue<bool>("ui-anim", true);
}

static ccColor3B lerpColor(ccColor3B a, ccColor3B b, float t) {
	if (t < 0.f) t = 0.f;
	if (t > 1.f) t = 1.f;
	return ccColor3B{
		static_cast<GLubyte>(a.r + (b.r - a.r) * t),
		static_cast<GLubyte>(a.g + (b.g - a.g) * t),
		static_cast<GLubyte>(a.b + (b.b - a.b) * t)
	};
}

// Points of a rounded rectangle (counter-clockwise), origin at bottom-left.
static std::vector<CCPoint> roundedRect(float w, float h, float r) {
	std::vector<CCPoint> pts;
	const int seg = 6;
	auto arc = [&](float cx, float cy, float a0) {
		for (int i = 0; i <= seg; i++) {
			float a = a0 + (PI_F / 2.f) * static_cast<float>(i) / static_cast<float>(seg);
			pts.push_back(ccp(cx + r * std::cos(a), cy + r * std::sin(a)));
		}
	};
	arc(w - r, h - r, 0.f);
	arc(r, h - r, PI_F / 2.f);
	arc(r, r, PI_F);
	arc(w - r, r, PI_F * 1.5f);
	return pts;
}

static const int TAB_COUNT = 4;
static const char* TAB_NAMES[TAB_COUNT] = {"Cheats", "Utilities", "Visual", "Settings"};
static const float TAB_Y[TAB_COUNT] = {180.f, 142.f, 104.f, 66.f};
static const float ROW_Y[2] = {28.f, -22.f};

static float swatchX(int i) {
	return -32.f + 20.f * static_cast<float>(i);
}

// ---------------------------------------------------------------
// The menu popup
// ---------------------------------------------------------------

class CheatMenuPopup : public Popup {
protected:
	static constexpr float W = 400.f;
	static constexpr float H = 250.f;
	static constexpr float TAB_W = 88.f;
	static constexpr float TAB_H = 28.f;
	static constexpr float TAB_CX = 66.f;
	static constexpr float CX = 58.f;

	CCLayerGradient* m_gradA = nullptr;
	CCLayerGradient* m_gradB = nullptr;
	CCLayerColor* m_dim = nullptr;
	CCNode* m_tabs[TAB_COUNT] = {};
	CCDrawNode* m_tabBg[TAB_COUNT] = {};
	CCLabelBMFont* m_tabLabels[TAB_COUNT] = {};
	CCLayerColor* m_markers[2] = {};
	CCLabelBMFont* m_speedLabel = nullptr;
	float m_time = 0.f;

	bool init() {
		if (!Popup::init(W, H)) return false;

		this->setID("vortex-popup"_spr);
		this->setTitle("Vortex");

		this->buildBackground();
		this->buildTabBar();
		this->buildCheatsTab();
		this->buildPlaceholderTab(1, "Utilities: coming soon");
		this->buildPlaceholderTab(2, "Visual: coming soon");
		this->buildSettingsTab();

		this->selectTab(0);
		this->refreshMarkers();
		this->applyBackground();
		this->scheduleUpdate();
		return true;
	}

	// ----- background -----

	void addPanel(float x, float y, float w, float h, float alpha) {
		auto d = CCDrawNode::create();
		auto pts = roundedRect(w, h, 10.f);
		d->drawPolygon(
			pts.data(), static_cast<unsigned int>(pts.size()),
			ccc4f(0.f, 0.f, 0.f, alpha), 1.f, ccc4f(1.f, 1.f, 1.f, 0.18f)
		);
		d->setPosition(ccp(x, y));
		m_mainLayer->addChild(d, -1);
	}

	void buildBackground() {
		float inset = 8.f;
		CCSize inner(W - inset * 2.f, H - inset * 2.f);

		m_mainLayer->reorderChild(m_bgSprite, -2);

		m_gradA = CCLayerGradient::create(ccc4(139, 92, 246, 255), ccc4(34, 211, 238, 255));
		m_gradA->setContentSize(inner);
		m_gradA->setPosition(ccp(inset, inset));
		m_mainLayer->addChild(m_gradA, -1);

		m_gradB = CCLayerGradient::create(ccc4(34, 211, 238, 160), ccc4(139, 92, 246, 160));
		m_gradB->setContentSize(inner);
		m_gradB->setPosition(ccp(inset, inset));
		m_mainLayer->addChild(m_gradB, -1);

		m_dim = CCLayerColor::create(ccc4(0, 0, 0, 40), inner.width, inner.height);
		m_dim->setPosition(ccp(inset, inset));
		m_mainLayer->addChild(m_dim, -1);

		this->addPanel(16.f, 16.f, 100.f, 198.f, 0.35f);
		this->addPanel(124.f, 16.f, 268.f, 198.f, 0.25f);
	}

	void applyBackground() {
		ccColor3B c1 = PALETTE[colorIndex(1)];
		ccColor3B c2 = PALETTE[colorIndex(2)];

		if (!isAnimated()) {
			m_gradA->setStartColor(c1);
			m_gradA->setEndColor(c2);
			m_gradA->setStartOpacity(255);
			m_gradA->setEndOpacity(255);
			m_gradA->setVector(ccp(0.f, -1.f));
			m_gradB->setVisible(false);
			return;
		}

		float t = m_time;
		float s = 0.5f + 0.5f * std::sin(t * 0.9f);

		m_gradA->setStartColor(lerpColor(c1, c2, s));
		m_gradA->setEndColor(lerpColor(c2, c1, s));
		m_gradA->setStartOpacity(255);
		m_gradA->setEndOpacity(255);
		m_gradA->setVector(ccp(std::cos(t * 0.45f), std::sin(t * 0.45f)));

		float a = -t * 0.3f + 1.0f;
		GLubyte op = static_cast<GLubyte>(110.f + 60.f * std::sin(t * 1.3f));
		m_gradB->setVisible(true);
		m_gradB->setStartColor(c2);
		m_gradB->setEndColor(c1);
		m_gradB->setStartOpacity(op);
		m_gradB->setEndOpacity(op);
		m_gradB->setVector(ccp(std::cos(a), std::sin(a)));
	}

	void update(float dt) override {
		// Keep the animation speed steady even when speedhack is on.
		float scale = CCDirector::get()->getScheduler()->getTimeScale();
		if (scale > 0.01f) dt /= scale;
		m_time += dt;
		this->applyBackground();
	}

	// ----- tabs (left column) -----

	CCNode* makeTab(int index, CCMenu*& menuOut) {
		auto node = CCNode::create();
		node->setContentSize(CCSize(W, H));
		node->setAnchorPoint(ccp(0.5f, 0.5f));
		node->ignoreAnchorPointForPosition(false);
		node->setPosition(ccp(W / 2.f, H / 2.f));

		auto menu = CCMenu::create();
		menu->setContentSize(CCSize(W, H));
		menu->setAnchorPoint(ccp(0.5f, 0.5f));
		menu->ignoreAnchorPointForPosition(false);
		menu->setPosition(ccp(W / 2.f, H / 2.f));
		node->addChild(menu, 2);

		m_mainLayer->addChild(node, 1);
		m_tabs[index] = node;
		menuOut = menu;
		return node;
	}

	CCLabelBMFont* addLabel(CCNode* parent, const char* text, CCPoint off, float scale, bool left) {
		auto label = CCLabelBMFont::create(text, "bigFont.fnt");
		label->setScale(scale);
		if (left) label->setAnchorPoint(ccp(0.f, 0.5f));
		parent->addChildAtPosition(label, Anchor::Center, off);
		return label;
	}

	void buildTabBar() {
		for (int i = 0; i < TAB_COUNT; i++) {
			auto node = CCNode::create();
			node->setContentSize(CCSize(TAB_W, TAB_H));
			node->setAnchorPoint(ccp(0.5f, 0.5f));
			node->ignoreAnchorPointForPosition(false);

			auto draw = CCDrawNode::create();
			node->addChild(draw);

			auto label = CCLabelBMFont::create(TAB_NAMES[i], "bigFont.fnt");
			label->setScale(0.45f);
			label->setPosition(ccp(TAB_W / 2.f, TAB_H / 2.f));
			node->addChild(label, 1);

			m_tabBg[i] = draw;
			m_tabLabels[i] = label;

			auto btn = CCMenuItemSpriteExtra::create(
				node, this, menu_selector(CheatMenuPopup::onTab)
			);
			btn->setTag(i);
			m_buttonMenu->addChildAtPosition(
				btn, Anchor::Center, ccp(TAB_CX - W / 2.f, TAB_Y[i] - H / 2.f)
			);
		}
	}

	void styleTab(int i, bool selected) {
		auto d = m_tabBg[i];
		d->clear();
		auto pts = roundedRect(TAB_W, TAB_H, 9.f);
		ccColor4F fill = selected ? ccc4f(0.78f, 0.72f, 1.f, 1.f) : ccc4f(0.04f, 0.02f, 0.12f, 0.45f);
		ccColor4F border = selected ? ccc4f(1.f, 1.f, 1.f, 0.9f) : ccc4f(1.f, 1.f, 1.f, 0.25f);
		d->drawPolygon(pts.data(), static_cast<unsigned int>(pts.size()), fill, 1.f, border);
		m_tabLabels[i]->setColor(selected ? ccColor3B{40, 20, 90} : ccColor3B{235, 230, 255});
	}

	void selectTab(int i) {
		for (int k = 0; k < TAB_COUNT; k++) {
			m_tabs[k]->setVisible(k == i);
			this->styleTab(k, k == i);
		}
	}

	void onTab(CCObject* sender) {
		this->selectTab(static_cast<CCNode*>(sender)->getTag());
	}

	// ----- tab: Cheats -----

	void buildCheatsTab() {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(0, menu);

		auto noclipToggle = CCMenuItemToggler::createWithStandardSprites(
			this, menu_selector(CheatMenuPopup::onNoclip), 0.7f
		);
		noclipToggle->toggle(isNoclip());
		menu->addChildAtPosition(noclipToggle, Anchor::Center, ccp(-56.f, 40.f));
		this->addLabel(node, "Noclip", ccp(-34.f, 40.f), 0.55f, true);

		this->addLabel(node, "Speed", ccp(CX, 0.f), 0.55f, false);

		auto minusBtn = CCMenuItemSpriteExtra::create(
			ButtonSprite::create("-"), this, menu_selector(CheatMenuPopup::onSpeedDown)
		);
		menu->addChildAtPosition(minusBtn, Anchor::Center, ccp(CX - 70.f, -35.f));

		auto plusBtn = CCMenuItemSpriteExtra::create(
			ButtonSprite::create("+"), this, menu_selector(CheatMenuPopup::onSpeedUp)
		);
		menu->addChildAtPosition(plusBtn, Anchor::Center, ccp(CX + 70.f, -35.f));

		m_speedLabel = CCLabelBMFont::create("1.00x", "goldFont.fnt");
		m_speedLabel->setScale(0.8f);
		node->addChildAtPosition(m_speedLabel, Anchor::Center, ccp(CX, -35.f));
		this->refreshSpeedLabel();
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

	// ----- tabs: Utilities / Visual (placeholders) -----

	void buildPlaceholderTab(int index, const char* text) {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(index, menu);
		this->addLabel(node, text, ccp(CX, 0.f), 0.5f, false);
	}

	// ----- tab: Settings -----

	void buildSettingsTab() {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(3, menu);

		this->addLabel(node, "Color 1", ccp(-68.f, ROW_Y[0] + 20.f), 0.4f, true);
		this->addLabel(node, "Color 2", ccp(-68.f, ROW_Y[1] + 20.f), 0.4f, true);

		for (int k = 0; k < 2; k++) {
			auto marker = CCLayerColor::create(ccc4(255, 255, 255, 255), 22.f, 22.f);
			marker->ignoreAnchorPointForPosition(false);
			marker->setAnchorPoint(ccp(0.5f, 0.5f));
			node->addChild(marker, 1);
			m_markers[k] = marker;
		}

		for (int i = 0; i < PALETTE_COUNT; i++) {
			for (int k = 0; k < 2; k++) {
				auto sw = CCLayerColor::create(
					ccc4(PALETTE[i].r, PALETTE[i].g, PALETTE[i].b, 255), 17.f, 17.f
				);
				sw->ignoreAnchorPointForPosition(false);
				auto btn = CCMenuItemSpriteExtra::create(
					sw, this,
					k == 0 ? menu_selector(CheatMenuPopup::onPickColor1)
					       : menu_selector(CheatMenuPopup::onPickColor2)
				);
				btn->setTag(i);
				menu->addChildAtPosition(btn, Anchor::Center, ccp(swatchX(i), ROW_Y[k]));
			}
		}

		auto animToggle = CCMenuItemToggler::createWithStandardSprites(
			this, menu_selector(CheatMenuPopup::onAnimToggle), 0.7f
		);
		animToggle->toggle(isAnimated());
		menu->addChildAtPosition(animToggle, Anchor::Center, ccp(-56.f, -62.f));
		this->addLabel(node, "Animated", ccp(-34.f, -62.f), 0.55f, true);

		this->addLabel(node, "Off = static gradient", ccp(CX, -92.f), 0.35f, false);
	}

	void refreshMarkers() {
		int idx[2] = {colorIndex(1), colorIndex(2)};
		for (int k = 0; k < 2; k++) {
			m_markers[k]->setPosition(ccp(W / 2.f + swatchX(idx[k]), H / 2.f + ROW_Y[k]));
		}
	}

	void onPickColor1(CCObject* sender) {
		Mod::get()->setSavedValue<int>("ui-c1", static_cast<CCNode*>(sender)->getTag());
		this->refreshMarkers();
	}

	void onPickColor2(CCObject* sender) {
		Mod::get()->setSavedValue<int>("ui-c2", static_cast<CCNode*>(sender)->getTag());
		this->refreshMarkers();
	}

	void onAnimToggle(CCObject* sender) {
		auto toggler = static_cast<CCMenuItemToggler*>(sender);
		Mod::get()->setSavedValue<bool>("ui-anim", !toggler->isToggled());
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
// Draggable bubble: tap = open menu, drag = move
// ---------------------------------------------------------------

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
