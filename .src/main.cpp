#include <Geode/Geode.hpp>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/HardStreak.hpp>

#include "layout.hpp"
#include "macro.hpp"
#include "stepper.hpp"
#include "trajectory.hpp"

using namespace geode::prelude;

// ---------------------------------------------------------------
// Cheat state and options
// ---------------------------------------------------------------

static const float SPEED_MIN = 0.01f;
static const float SPEED_MAX = 10.f;
// steps of the - and + buttons; any other value can be typed in
static const float SPEEDS[] = {0.01f, 0.1f, 0.25f, 0.5f, 0.75f, 1.f, 1.25f, 1.5f, 2.f, 3.f, 5.f, 10.f};
static const int SPEED_COUNT = sizeof(SPEEDS) / sizeof(SPEEDS[0]);

static bool isNoclip() {
	return Mod::get()->getSavedValue<bool>("noclip", false);
}

static float getSpeed() {
	float v = Mod::get()->getSavedValue<float>("speed", 1.f);
	return std::clamp(v, SPEED_MIN, SPEED_MAX);
}

static bool opt(const char* name);

static bool anyCheatActive() {
	return isNoclip() || getSpeed() != 1.f || opt("autoclick") ||
		macro::isPlaying() || macro::usedThisAttempt() ||
		opt("trajectory") || trajectory::usedThisAttempt() ||
		opt("frame-step") || stepper::usedThisAttempt() ||
		layout::active();
}

static void applySpeed(float speed) {
	Mod::get()->setSavedValue<float>("speed", std::clamp(speed, SPEED_MIN, SPEED_MAX));
}

// speed that is really applied this frame (1 outside of gameplay)
static float s_appliedSpeed = 1.f;

// undoes the speedhack and time warp, for animations and counters that must run at normal speed
static float realDt(float dt) {
	float scale = CCDirector::get()->getScheduler()->getTimeScale() * s_appliedSpeed;
	return scale > 0.0001f ? dt / scale : dt;
}

// Simple on/off options of the Visual and Utilities tabs.
static const int TOGGLE_COUNT = 11;
static const char* TOGGLE_NAMES[TOGGLE_COUNT] = {
	"hide-attempts", "hitboxes", "fps", "confirm-exit",
	"no-markers", "hide-testmode", "quick-respawn", "autoclick", "trajectory",
	"frame-step", "layout"
};

// Autoclick rates (clicks per second)
static const int CPS_VALUES[] = {1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 30};
static const int CPS_COUNT = sizeof(CPS_VALUES) / sizeof(CPS_VALUES[0]);

static int cpsIndex() {
	int v = Mod::get()->getSavedValue<int>("cps-idx", 4);
	if (v < 0) v = 0;
	if (v >= CPS_COUNT) v = CPS_COUNT - 1;
	return v;
}

// Wave trail: 0 normal, 1 solid, 2 off
static const int WAVE_COUNT = 3;
static const char* WAVE_NAMES[WAVE_COUNT] = {"Normal", "Solid", "Off"};

static int waveMode() {
	int v = Mod::get()->getSavedValue<int>("wave-mode", 0);
	if (v < 0 || v >= WAVE_COUNT) v = 0;
	return v;
}

static double nowSeconds() {
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static bool opt(const char* name) {
	return Mod::get()->getSavedValue<bool>(fmt::format("opt-{}", name), false);
}

static void setOpt(const char* name, bool value) {
	Mod::get()->setSavedValue<bool>(fmt::format("opt-{}", name), value);
}

// Speedhack. The game resets the scheduler's time scale when a level starts, so the
// frame time itself is scaled instead. Only during gameplay: menus and the pause
// screen keep normal speed, so the menu stays usable even at 0.01x.
class $modify(VortexSpeed, CCScheduler) {
	void update(float dt) {
		auto play = PlayLayer::get();
		bool inGame = play && !play->m_isPaused && !play->m_hasCompletedLevel;
		s_appliedSpeed = inGame ? getSpeed() : 1.f;
		CCScheduler::update(dt * s_appliedSpeed);
	}
};

// ---------------------------------------------------------------
// Menu style: palette and drawing helpers
// ---------------------------------------------------------------

static const float PI_F = 3.14159265f;
static const char* VORTEX_VERSION = "v0.11.3";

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
	const int seg = 8;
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

// A draw node holding one rounded rectangle, bottom-left at the node origin.
static CCDrawNode* makeRoundedNode(float w, float h, float r, ccColor4F fill, float bw, ccColor4F border) {
	auto d = CCDrawNode::create();
	auto pts = roundedRect(w, h, r);
	d->drawPolygon(pts.data(), static_cast<unsigned int>(pts.size()), fill, bw, border);
	return d;
}

static const ccColor4F NO_BORDER = {0.f, 0.f, 0.f, 0.f};

// Translucent white for draw nodes: the color must be multiplied by its alpha.
static ccColor4F whiteA(float a) {
	return ccc4f(a, a, a, a);
}

static const int TAB_COUNT = 7;
static const char* TAB_NAMES[TAB_COUNT] = {"Cheats", "Utilities", "Visual", "Macro", "Practice", "Settings", "Level"};
// "Level" is shown fourth, between Visual and Macro
static const float TAB_Y[TAB_COUNT] = {188.f, 161.f, 134.f, 80.f, 53.f, 26.f, 107.f};

static float swatchX(int i) {
	return -52.f + 22.f * static_cast<float>(i);
}

// ---------------------------------------------------------------
// Spring button: grows under the finger, bounces back, leans towards the finger
// ---------------------------------------------------------------

class SpringButton : public CCMenuItem {
protected:
	static constexpr float MIN_GROW_TIME = 0.14f;

	CCNode* m_visual = nullptr;
	float m_s = 1.f;
	float m_vs = 0.f;
	float m_ts = 1.f;
	float m_x = 0.f;
	float m_vx = 0.f;
	float m_tx = 0.f;
	float m_grow = 1.14f;
	float m_acc = 0.f;
	float m_held = 0.f;   // seconds since the press started
	bool m_releasing = false;
	bool m_raised = false;
	static inline SpringButton* s_pressed = nullptr;

	bool setup(CCNode* visual, CCObject* target, SEL_MenuHandler cb, float grow) {
		if (!CCMenuItem::initWithTarget(target, cb)) return false;

		m_visual = visual;
		m_grow = grow;

		CCSize size = visual->getContentSize();
		this->setContentSize(size);
		this->setAnchorPoint(ccp(0.5f, 0.5f));
		this->ignoreAnchorPointForPosition(false);

		visual->setAnchorPoint(ccp(0.5f, 0.5f));
		visual->ignoreAnchorPointForPosition(false);
		visual->setPosition(ccp(size.width / 2.f, size.height / 2.f));
		this->addChild(visual);

		this->scheduleUpdate();
		return true;
	}

	float maxShift() {
		return std::min(6.f, this->getContentSize().width * 0.12f);
	}

	void applyTransform() {
		CCSize size = this->getContentSize();
		float shift = this->maxShift();
		float k = shift > 0.f ? std::min(1.f, std::abs(m_x) / shift) : 0.f;
		m_visual->setScaleX(m_s * (1.f + 0.05f * k));
		m_visual->setScaleY(m_s * (1.f - 0.025f * k));
		m_visual->setPosition(ccp(size.width / 2.f + m_x, size.height / 2.f));
	}

public:
	static SpringButton* pressed() {
		return s_pressed;
	}

	void selected() override {
		CCMenuItem::selected();
		s_pressed = this;
		m_ts = m_grow;
		m_held = 0.f;
		m_releasing = false;
		if (!m_raised) {
			m_raised = true;
			this->setZOrder(20);
		}
	}

	void unselected() override {
		CCMenuItem::unselected();
		if (s_pressed == this) s_pressed = nullptr;
		m_releasing = true;
		m_tx = 0.f;
	}

	// finger position in world coordinates while the button is held
	void follow(CCPoint world) {
		CCPoint local = this->convertToNodeSpace(world);
		float w = this->getContentSize().width;
		float dx = local.x - w / 2.f;
		m_tx = this->maxShift() * std::tanh(dx / (w * 0.5f));
	}

	void update(float dt) override {
		// speedhack scales dt, so undo it: the animation must not change speed
		dt = realDt(dt);

		m_held += dt;
		if (m_releasing && m_held >= MIN_GROW_TIME) {
			m_releasing = false;
			m_ts = 1.f;
		}

		const float STEP = 1.f / 60.f;
		m_acc += dt;
		int n = 0;
		while (m_acc >= STEP && n < 8) {
			m_vs += (m_ts - m_s) * 0.09f - m_vs * 0.17f;
			m_s += m_vs;
			m_vx += (m_tx - m_x) * 0.12f - m_vx * 0.22f;
			m_x += m_vx;
			m_acc -= STEP;
			n++;
		}
		if (n == 8) m_acc = 0.f;

		this->applyTransform();

		if (m_raised && s_pressed != this && !m_releasing && std::abs(m_s - 1.f) < 0.01f && std::abs(m_vs) < 0.01f) {
			m_raised = false;
			this->setZOrder(0);
		}
	}

	static SpringButton* create(CCNode* visual, CCObject* target, SEL_MenuHandler cb, float grow = 1.14f) {
		auto ret = new SpringButton();
		if (ret->setup(visual, target, cb, grow)) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

// A menu that tells the held spring button where the finger is.
class SpringMenu : public CCMenu {
public:
	void ccTouchMoved(CCTouch* touch, CCEvent* event) override {
		CCMenu::ccTouchMoved(touch, event);
		if (auto b = SpringButton::pressed()) b->follow(touch->getLocation());
	}

	static SpringMenu* create() {
		auto ret = new SpringMenu();
		if (ret->init()) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

// ---------------------------------------------------------------
// The menu popup
// ---------------------------------------------------------------

class CheatMenuPopup : public Popup {
protected:
	static constexpr float W = 400.f;
	static constexpr float H = 250.f;
	static constexpr float TAB_W = 90.f;
	static constexpr float TAB_H = 25.f;
	static constexpr float TAB_CX = 65.f;
	static constexpr float CX = 55.f;    // content area center (offset from window center)
	static constexpr float CY = -13.f;
	static constexpr float CARD_W = 246.f;
	static constexpr float CARD_H = 40.f;

	static float rowY(int i) {
		return CY + 70.f - 46.f * static_cast<float>(i);
	}

	CCLayerGradient* m_gradA = nullptr;
	CCLayerGradient* m_gradB = nullptr;
	CCMenu* m_springMenu = nullptr;
	CCNode* m_tabs[TAB_COUNT] = {};
	CCLabelBMFont* m_tabLabels[TAB_COUNT] = {};
	CCDrawNode* m_tabBg[TAB_COUNT] = {};
	CCDrawNode* m_selector = nullptr;
	CCDrawNode* m_markers[2] = {};
	CCDrawNode* m_noclipTrack = nullptr;
	CCDrawNode* m_noclipKnob = nullptr;
	CCDrawNode* m_animTrack = nullptr;
	CCDrawNode* m_animKnob = nullptr;
	CCDrawNode* m_togTrack[TOGGLE_COUNT] = {};
	CCDrawNode* m_togKnob[TOGGLE_COUNT] = {};
	TextInput* m_speedInput = nullptr;
	CCLabelBMFont* m_cpsLabel = nullptr;
	CCLabelBMFont* m_waveLabel = nullptr;
	CCLabelBMFont* m_lineLabel = nullptr;
	CCLabelBMFont* m_macroStatus = nullptr;
	CCLabelBMFont* m_macroName = nullptr;
	CCDrawNode* m_recTrack = nullptr;
	CCDrawNode* m_recKnob = nullptr;
	CCDrawNode* m_playTrack = nullptr;
	CCDrawNode* m_playKnob = nullptr;
	std::vector<std::string> m_macros;
	int m_macroIndex = 0;
	float m_time = 0.f;

	bool init() {
		if (!Popup::init(W, H)) return false;

		this->setID("vortex-popup"_spr);

		this->buildBackground();
		this->buildSpringMenu();
		this->buildHeader();
		this->buildTabBar();
		this->buildCheatsTab();
		this->buildUtilitiesTab();
		this->buildVisualTab();
		this->buildMacroTab();
		this->buildPracticeTab();
		this->buildSettingsTab();
		this->buildLevelTab();

		this->selectTab(0, false);
		this->refreshMarkers();
		this->applyBackground();
		this->scheduleUpdate();
		return true;
	}

	// ----- window background -----

	void buildBackground() {
		m_bgSprite->setVisible(false);

		// soft shadow
		for (int i = 0; i < 3; i++) {
			float grow = 3.f + 4.f * static_cast<float>(i);
			auto shadow = makeRoundedNode(
				W + grow * 2.f, H + grow * 2.f, 16.f + grow,
				ccc4f(0.f, 0.f, 0.f, 0.10f - 0.03f * static_cast<float>(i)), 0.f, NO_BORDER
			);
			shadow->setPosition(ccp(-grow, -grow - 3.f));
			m_mainLayer->addChild(shadow, -5);
		}

		// rounded clip with the animated gradient inside
		auto stencil = makeRoundedNode(W, H, 16.f, ccc4f(1.f, 1.f, 1.f, 1.f), 0.f, NO_BORDER);
		auto clip = CCClippingNode::create(stencil);
		m_mainLayer->addChild(clip, -4);

		m_gradA = CCLayerGradient::create(ccc4(139, 92, 246, 255), ccc4(34, 211, 238, 255));
		m_gradA->setContentSize(CCSize(W, H));
		clip->addChild(m_gradA, 0);

		m_gradB = CCLayerGradient::create(ccc4(34, 211, 238, 160), ccc4(139, 92, 246, 160));
		m_gradB->setContentSize(CCSize(W, H));
		clip->addChild(m_gradB, 1);

		// glass sheen on the upper half
		auto sheen = CCLayerGradient::create(ccc4(255, 255, 255, 46), ccc4(255, 255, 255, 0));
		sheen->setContentSize(CCSize(W, H * 0.5f));
		sheen->setPosition(ccp(0.f, H * 0.5f));
		sheen->setVector(ccp(0.f, -1.f));
		clip->addChild(sheen, 2);

		auto dim = CCLayerColor::create(ccc4(0, 0, 0, 38), W, H);
		clip->addChild(dim, 3);

		// thin outline around the window
		auto border = makeRoundedNode(
			W, H, 16.f, ccc4f(0.f, 0.f, 0.f, 0.f), 0.6f, whiteA(0.5f)
		);
		m_mainLayer->addChild(border, -3);

		// side panels
		this->addPanel(14.f, 14.f, 102.f, 196.f, 0.34f);
		this->addPanel(124.f, 14.f, 262.f, 196.f, 0.24f);
	}

	void addPanel(float x, float y, float w, float h, float alpha) {
		auto p = makeRoundedNode(w, h, 12.f, ccc4f(0.f, 0.f, 0.f, alpha), 0.f, NO_BORDER);
		p->setPosition(ccp(x, y));
		m_mainLayer->addChild(p, -2);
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
		dt = realDt(dt);
		m_time += dt;
		this->applyBackground();
		if (m_macroStatus) m_macroStatus->setString(macro::status().c_str());
	}

	// menu for the tab and close buttons (they animate like the rest)
	void buildSpringMenu() {
		m_springMenu = SpringMenu::create();
		m_springMenu->setContentSize(CCSize(W, H));
		m_springMenu->setAnchorPoint(ccp(0.5f, 0.5f));
		m_springMenu->ignoreAnchorPointForPosition(false);
		m_springMenu->setPosition(ccp(W / 2.f, H / 2.f));
		m_mainLayer->addChild(m_springMenu, 5);
	}

	// ----- header -----

	CCLabelBMFont* addText(CCNode* parent, const char* text, CCPoint off, float scale, bool left, GLubyte opacity = 255, const char* font = "chatFont.fnt") {
		auto label = CCLabelBMFont::create(text, font);
		label->setScale(scale);
		label->setOpacity(opacity);
		if (left) label->setAnchorPoint(ccp(0.f, 0.5f));
		parent->addChildAtPosition(label, Anchor::Center, off);
		return label;
	}

	void buildHeader() {
		auto logo = CCSprite::create("bubble.png"_spr);
		if (logo) {
			logo->setScale(26.f / logo->getContentSize().width);
			logo->setPosition(ccp(30.f, 231.f));
			m_mainLayer->addChild(logo, 1);
		}

		auto title = CCLabelBMFont::create("Vortex", "bigFont.fnt");
		title->setScale(0.5f);
		title->setAnchorPoint(ccp(0.f, 0.5f));
		title->setPosition(ccp(48.f, 232.f));
		m_mainLayer->addChild(title, 1);

		auto ver = CCLabelBMFont::create(VORTEX_VERSION, "chatFont.fnt");
		ver->setScale(0.5f);
		ver->setOpacity(150);
		ver->setAnchorPoint(ccp(1.f, 0.5f));
		ver->setPosition(ccp(W - 50.f, 232.f));
		m_mainLayer->addChild(ver, 1);

		// our own close button instead of the green one from the game
		m_closeBtn->setVisible(false);

		auto closeNode = CCNode::create();
		closeNode->setContentSize(CCSize(24.f, 24.f));
		closeNode->setAnchorPoint(ccp(0.5f, 0.5f));
		closeNode->ignoreAnchorPointForPosition(false);
		closeNode->addChild(makeRoundedNode(24.f, 24.f, 8.f, whiteA(0.20f), 0.6f, whiteA(0.45f)));
		auto x = CCLabelBMFont::create("x", "bigFont.fnt");
		x->setScale(0.5f);
		x->setPosition(ccp(12.f, 12.f));
		closeNode->addChild(x, 1);

		auto closeBtn = SpringButton::create(
			closeNode, this, menu_selector(CheatMenuPopup::onCloseBtn), 1.18f
		);
		m_springMenu->addChildAtPosition(closeBtn, Anchor::Center, ccp(W / 2.f - 26.f, 231.f - H / 2.f));
	}

	void onCloseBtn(CCObject* sender) {
		this->onClose(sender);
	}

	// ----- tabs (left column) -----

	CCNode* makeTab(int index, CCMenu*& menuOut) {
		auto node = CCNode::create();
		node->setContentSize(CCSize(W, H));
		node->setAnchorPoint(ccp(0.5f, 0.5f));
		node->ignoreAnchorPointForPosition(false);
		node->setPosition(ccp(W / 2.f, H / 2.f));

		auto menu = SpringMenu::create();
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

	void buildTabBar() {
		// the sliding highlight
		m_selector = makeRoundedNode(TAB_W, TAB_H, 10.f, ccc4f(0.80f, 0.74f, 1.f, 1.f), 0.f, NO_BORDER);
		m_mainLayer->addChild(m_selector, -1);

		// labels + touch areas
		for (int i = 0; i < TAB_COUNT; i++) {
			auto node = CCNode::create();
			node->setContentSize(CCSize(TAB_W, TAB_H));
			node->setAnchorPoint(ccp(0.5f, 0.5f));
			node->ignoreAnchorPointForPosition(false);

			// resting pill; hidden on the selected tab, where the highlight shows instead
			m_tabBg[i] = makeRoundedNode(
				TAB_W, TAB_H, 10.f, ccc4f(0.f, 0.f, 0.f, 0.30f), 0.6f, whiteA(0.30f)
			);
			node->addChild(m_tabBg[i]);

			auto label = CCLabelBMFont::create(TAB_NAMES[i], "chatFont.fnt");
			label->setScale(0.72f);
			label->setPosition(ccp(TAB_W / 2.f, TAB_H / 2.f));
			node->addChild(label, 1);
			m_tabLabels[i] = label;

			auto btn = SpringButton::create(
				node, this, menu_selector(CheatMenuPopup::onTab), 1.1f
			);
			btn->setTag(i);
			m_springMenu->addChildAtPosition(
				btn, Anchor::Center, ccp(TAB_CX - W / 2.f, TAB_Y[i] - H / 2.f)
			);
		}
	}

	void selectTab(int i, bool animate) {
		for (int k = 0; k < TAB_COUNT; k++) {
			m_tabs[k]->setVisible(k == i);
			m_tabBg[k]->setVisible(k != i);
			m_tabLabels[k]->setColor(k == i ? ccColor3B{36, 20, 86} : ccColor3B{240, 236, 255});
		}
		CCPoint target = ccp(TAB_CX - TAB_W / 2.f, TAB_Y[i] - TAB_H / 2.f);
		m_selector->stopAllActions();
		if (animate) {
			m_selector->runAction(CCEaseExponentialOut::create(CCMoveTo::create(0.28f, target)));
		} else {
			m_selector->setPosition(target);
		}
	}

	void onTab(CCObject* sender) {
		this->selectTab(static_cast<CCNode*>(sender)->getTag(), true);
	}

	// ----- reusable widgets -----

	void addCard(CCNode* parent, float cy) {
		auto card = makeRoundedNode(CARD_W, CARD_H, 9.f, ccc4f(0.f, 0.f, 0.f, 0.30f), 0.6f, whiteA(0.20f));
		card->setPosition(ccp(W / 2.f + CX - CARD_W / 2.f, H / 2.f + cy - CARD_H / 2.f));
		parent->addChild(card);
	}

	CCMenuItem* makeSwitch(bool on, SEL_MenuHandler cb, CCDrawNode** trackOut, CCDrawNode** knobOut) {
		auto node = CCNode::create();
		node->setContentSize(CCSize(40.f, 20.f));
		node->setAnchorPoint(ccp(0.5f, 0.5f));
		node->ignoreAnchorPointForPosition(false);

		auto track = CCDrawNode::create();
		node->addChild(track);

		auto knob = makeRoundedNode(14.f, 14.f, 6.5f, ccc4f(1.f, 1.f, 1.f, 1.f), 0.f, NO_BORDER);
		node->addChild(knob, 1);

		*trackOut = track;
		*knobOut = knob;
		this->setSwitch(track, knob, on, false);

		return SpringButton::create(node, this, cb, 1.14f);
	}

	void setSwitch(CCDrawNode* track, CCDrawNode* knob, bool on, bool animate) {
		track->clear();
		auto pts = roundedRect(40.f, 20.f, 9.5f);
		ccColor4F fill = on ? ccc4f(0.55f, 0.42f, 1.f, 1.f) : whiteA(0.16f);
		track->drawPolygon(pts.data(), static_cast<unsigned int>(pts.size()), fill, 0.6f, whiteA(0.40f));

		// knob center is at x = 10 (off) or 30 (on); the node origin is its corner
		CCPoint target = ccp((on ? 30.f : 10.f) - 7.f, 3.f);
		knob->stopAllActions();
		if (animate) {
			knob->runAction(CCEaseExponentialOut::create(CCMoveTo::create(0.18f, target)));
		} else {
			knob->setPosition(target);
		}
	}

	CCMenuItem* makeSmallButton(const char* text, SEL_MenuHandler cb, float width = 26.f, float textScale = 0.7f) {
		auto node = CCNode::create();
		node->setContentSize(CCSize(width, 22.f));
		node->setAnchorPoint(ccp(0.5f, 0.5f));
		node->ignoreAnchorPointForPosition(false);

		node->addChild(makeRoundedNode(width, 22.f, 8.f, whiteA(0.18f), 0.6f, whiteA(0.45f)));

		auto label = CCLabelBMFont::create(text, "bigFont.fnt");
		label->setScale(textScale);
		label->setPosition(ccp(width / 2.f, 11.f));
		node->addChild(label, 1);

		return SpringButton::create(node, this, cb, 1.18f);
	}

	// A card with a title, a description and an on/off switch bound to TOGGLE_NAMES[index].
	void addToggleRow(CCNode* node, CCMenu* menu, float cy, int index, const char* title, const char* sub) {
		this->addCard(node, cy);
		this->addText(node, title, ccp(-58.f, cy + 8.f), 0.72f, true);
		this->addText(node, sub, ccp(-58.f, cy - 8.f), 0.5f, true, 150);

		auto sw = this->makeSwitch(
			opt(TOGGLE_NAMES[index]), menu_selector(CheatMenuPopup::onToggle),
			&m_togTrack[index], &m_togKnob[index]
		);
		sw->setTag(index);
		menu->addChildAtPosition(sw, Anchor::Center, ccp(CX + 95.f, cy));
	}

	void onToggle(CCObject* sender) {
		int i = static_cast<CCNode*>(sender)->getTag();
		bool v = !opt(TOGGLE_NAMES[i]);
		setOpt(TOGGLE_NAMES[i], v);
		this->setSwitch(m_togTrack[i], m_togKnob[i], v, true);
	}

	// ----- tab: Cheats -----

	void buildCheatsTab() {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(0, menu);

		float c1 = rowY(0);
		float c2 = rowY(1);

		this->addCard(node, c1);
		this->addText(node, "Noclip", ccp(-58.f, c1 + 8.f), 0.72f, true);
		this->addText(node, "Pass through obstacles", ccp(-58.f, c1 - 8.f), 0.5f, true, 150);
		auto noclipSwitch = this->makeSwitch(
			isNoclip(), menu_selector(CheatMenuPopup::onNoclip), &m_noclipTrack, &m_noclipKnob
		);
		menu->addChildAtPosition(noclipSwitch, Anchor::Center, ccp(CX + 95.f, c1));

		this->addCard(node, c2);
		this->addText(node, "Speed", ccp(-58.f, c2 + 8.f), 0.72f, true);
		this->addText(node, "0.01 - 10, tap to type", ccp(-58.f, c2 - 8.f), 0.5f, true, 150);

		auto minusBtn = this->makeSmallButton("-", menu_selector(CheatMenuPopup::onSpeedDown));
		menu->addChildAtPosition(minusBtn, Anchor::Center, ccp(CX + 32.f, c2));

		m_speedInput = TextInput::create(86.f, "1", "bigFont.fnt");
		m_speedInput->setFilter("0123456789.,");
		m_speedInput->setMaxCharCount(5);
		m_speedInput->setScale(0.5f);
		m_speedInput->setCallback([](std::string const& text) {
			std::string value = text;
			std::replace(value.begin(), value.end(), ',', '.');
			float speed = std::strtof(value.c_str(), nullptr);
			// ignore unfinished input such as "0."
			if (speed > 0.f) applySpeed(speed);
		});
		node->addChildAtPosition(m_speedInput, Anchor::Center, ccp(CX + 67.f, c2));

		auto plusBtn = this->makeSmallButton("+", menu_selector(CheatMenuPopup::onSpeedUp));
		menu->addChildAtPosition(plusBtn, Anchor::Center, ccp(CX + 102.f, c2));
		this->refreshSpeedInput();

		this->addToggleRow(node, menu, rowY(2), 7, "Autoclick", "Click automatically in a level");

		float c4 = rowY(3);
		this->addCard(node, c4);
		this->addText(node, "Click rate", ccp(-58.f, c4 + 8.f), 0.72f, true);
		this->addText(node, "Clicks per second", ccp(-58.f, c4 - 8.f), 0.5f, true, 150);

		auto cpsMinus = this->makeSmallButton("-", menu_selector(CheatMenuPopup::onCpsDown));
		menu->addChildAtPosition(cpsMinus, Anchor::Center, ccp(CX + 32.f, c4));

		m_cpsLabel = CCLabelBMFont::create("5", "goldFont.fnt");
		m_cpsLabel->setScale(0.5f);
		node->addChildAtPosition(m_cpsLabel, Anchor::Center, ccp(CX + 67.f, c4));

		auto cpsPlus = this->makeSmallButton("+", menu_selector(CheatMenuPopup::onCpsUp));
		menu->addChildAtPosition(cpsPlus, Anchor::Center, ccp(CX + 102.f, c4));
		this->refreshCpsLabel();
	}

	void refreshCpsLabel() {
		m_cpsLabel->setString(fmt::format("{}", CPS_VALUES[cpsIndex()]).c_str());
	}

	void onCpsDown(CCObject*) {
		int i = cpsIndex();
		if (i > 0) Mod::get()->setSavedValue<int>("cps-idx", i - 1);
		this->refreshCpsLabel();
	}

	void onCpsUp(CCObject*) {
		int i = cpsIndex();
		if (i < CPS_COUNT - 1) Mod::get()->setSavedValue<int>("cps-idx", i + 1);
		this->refreshCpsLabel();
	}

	void refreshSpeedInput() {
		m_speedInput->setString(fmt::format("{:g}", getSpeed()));
	}

	void onNoclip(CCObject*) {
		bool v = !isNoclip();
		Mod::get()->setSavedValue<bool>("noclip", v);
		this->setSwitch(m_noclipTrack, m_noclipKnob, v, true);
	}

	void onSpeedDown(CCObject*) {
		float current = getSpeed();
		for (int i = SPEED_COUNT - 1; i >= 0; i--) {
			if (SPEEDS[i] < current - 0.001f) {
				applySpeed(SPEEDS[i]);
				break;
			}
		}
		this->refreshSpeedInput();
	}

	void onSpeedUp(CCObject*) {
		float current = getSpeed();
		for (int i = 0; i < SPEED_COUNT; i++) {
			if (SPEEDS[i] > current + 0.001f) {
				applySpeed(SPEEDS[i]);
				break;
			}
		}
		this->refreshSpeedInput();
	}

	// ----- tab: Utilities -----

	void buildUtilitiesTab() {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(1, menu);

		this->addToggleRow(node, menu, rowY(0), 2, "FPS counter", "Show frames per second");
		this->addToggleRow(node, menu, rowY(1), 3, "Confirm exit", "Ask before leaving a level");
		this->addToggleRow(node, menu, rowY(2), 6, "Quick respawn", "Restart instantly after death");
		this->addToggleRow(node, menu, rowY(3), 5, "Hide testmode text", "Hide the Testmode label");
	}

	// ----- tab: Visual -----

	void buildVisualTab() {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(2, menu);

		this->addToggleRow(node, menu, rowY(0), 0, "Hide attempts", "Hide the attempt counter");
		this->addToggleRow(node, menu, rowY(1), 1, "Show hitboxes", "Draw player and object hitboxes");
		this->addToggleRow(node, menu, rowY(2), 4, "No death markers", "Hide markers of past deaths");

		float c4 = rowY(3);
		this->addCard(node, c4);
		this->addText(node, "Wave trail", ccp(-58.f, c4 + 8.f), 0.72f, true);
		this->addText(node, "Normal, solid or off", ccp(-58.f, c4 - 8.f), 0.5f, true, 150);

		auto prev = this->makeSmallButton("<", menu_selector(CheatMenuPopup::onWavePrev));
		menu->addChildAtPosition(prev, Anchor::Center, ccp(CX + 32.f, c4));

		m_waveLabel = CCLabelBMFont::create("Normal", "goldFont.fnt");
		m_waveLabel->setScale(0.42f);
		node->addChildAtPosition(m_waveLabel, Anchor::Center, ccp(CX + 67.f, c4));

		auto next = this->makeSmallButton(">", menu_selector(CheatMenuPopup::onWaveNext));
		menu->addChildAtPosition(next, Anchor::Center, ccp(CX + 102.f, c4));
		this->refreshWaveLabel();
	}

	void refreshWaveLabel() {
		m_waveLabel->setString(WAVE_NAMES[waveMode()]);
	}

	void changeWave(int step) {
		Mod::get()->setSavedValue<int>("wave-mode", (waveMode() + step + WAVE_COUNT) % WAVE_COUNT);
		this->refreshWaveLabel();
	}

	void onWavePrev(CCObject*) {
		this->changeWave(-1);
	}

	void onWaveNext(CCObject*) {
		this->changeWave(1);
	}

	// ----- tab: Level -----

	void buildLevelTab() {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(6, menu);

		this->addToggleRow(node, menu, rowY(0), 10, "Layout mode", "Only gameplay, no decoration");

		float c2 = rowY(1);
		this->addCard(node, c2);
		this->addText(node, "How to apply", ccp(-58.f, c2 + 8.f), 0.72f, true);
		this->addText(node, "Leave the level and enter it again", ccp(-58.f, c2 - 8.f), 0.45f, true, 170);
	}

	// ----- tab: Macro -----

	void buildPracticeTab() {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(4, menu);

		this->addToggleRow(node, menu, rowY(0), 8, "Trajectory", "Green: hold. Red: release");

		float c2 = rowY(1);
		this->addCard(node, c2);
		this->addText(node, "Line length", ccp(-58.f, c2 + 8.f), 0.72f, true);
		this->addText(node, "Long is heavier", ccp(-58.f, c2 - 8.f), 0.5f, true, 150);

		auto prev = this->makeSmallButton("<", menu_selector(CheatMenuPopup::onLinePrev));
		menu->addChildAtPosition(prev, Anchor::Center, ccp(CX + 32.f, c2));

		m_lineLabel = CCLabelBMFont::create("Medium", "goldFont.fnt");
		m_lineLabel->setScale(0.42f);
		node->addChildAtPosition(m_lineLabel, Anchor::Center, ccp(CX + 67.f, c2));

		auto next = this->makeSmallButton(">", menu_selector(CheatMenuPopup::onLineNext));
		menu->addChildAtPosition(next, Anchor::Center, ccp(CX + 102.f, c2));
		this->changeLine(0);

		float c3 = rowY(2);
		this->addCard(node, c3);
		this->addText(node, "Practice macros", ccp(-58.f, c3 + 8.f), 0.72f, true);
		this->addText(node, "Turn on Record and use checkpoints", ccp(-58.f, c3 - 8.f), 0.45f, true, 150);

		this->addToggleRow(node, menu, rowY(3), 9, "Frame stepper", "Stop and Step buttons in a level");
	}

	void changeLine(int step) {
		static const char* NAMES[3] = {"Short", "Medium", "Long"};
		int i = std::clamp(Mod::get()->getSavedValue<int>("traj-len", 1), 0, 2);
		i = (i + step + 3) % 3;
		Mod::get()->setSavedValue<int>("traj-len", i);
		m_lineLabel->setString(NAMES[i]);
	}

	void onLinePrev(CCObject*) {
		this->changeLine(-1);
	}

	void onLineNext(CCObject*) {
		this->changeLine(1);
	}

	void buildMacroTab() {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(3, menu);

		float r1 = rowY(0);
		this->addCard(node, r1);
		this->addText(node, "Record", ccp(-58.f, r1 + 8.f), 0.72f, true);
		m_macroStatus = this->addText(node, "", ccp(-58.f, r1 - 8.f), 0.5f, true, 170);
		m_macroStatus->setString(macro::status().c_str());
		auto rec = this->makeSwitch(
			macro::isRecording(), menu_selector(CheatMenuPopup::onRecord), &m_recTrack, &m_recKnob
		);
		menu->addChildAtPosition(rec, Anchor::Center, ccp(CX + 95.f, r1));

		float r2 = rowY(1);
		this->addCard(node, r2);
		this->addText(node, "Play", ccp(-58.f, r2 + 8.f), 0.72f, true);
		this->addText(node, "Replay the current macro", ccp(-58.f, r2 - 8.f), 0.5f, true, 150);
		auto play = this->makeSwitch(
			macro::isPlaying(), menu_selector(CheatMenuPopup::onPlayMacro), &m_playTrack, &m_playKnob
		);
		menu->addChildAtPosition(play, Anchor::Center, ccp(CX + 95.f, r2));

		float r3 = rowY(2);
		this->addCard(node, r3);
		this->addText(node, "Save", ccp(-58.f, r3 + 8.f), 0.72f, true);
		this->addText(node, ".vrtx / import GDR", ccp(-58.f, r3 - 8.f), 0.5f, true, 112);
		auto gdrBtn = this->makeSmallButton("GDR", menu_selector(CheatMenuPopup::onImportGdr), 40.f, 0.42f);
		menu->addChildAtPosition(gdrBtn, Anchor::Center, ccp(CX + 36.f, r3));
		auto saveBtn = this->makeSmallButton("Save", menu_selector(CheatMenuPopup::onSaveMacro), 52.f, 0.45f);
		menu->addChildAtPosition(saveBtn, Anchor::Center, ccp(CX + 89.f, r3));

		float r4 = rowY(3);
		this->addCard(node, r4);
		this->addText(node, "Load", ccp(-58.f, r4 + 8.f), 0.72f, true);
		m_macroName = this->addText(node, "", ccp(-58.f, r4 - 8.f), 0.5f, true, 170);
		auto prev = this->makeSmallButton("<", menu_selector(CheatMenuPopup::onMacroPrev));
		menu->addChildAtPosition(prev, Anchor::Center, ccp(CX + 36.f, r4));
		auto next = this->makeSmallButton(">", menu_selector(CheatMenuPopup::onMacroNext));
		menu->addChildAtPosition(next, Anchor::Center, ccp(CX + 66.f, r4));
		auto loadBtn = this->makeSmallButton("Load", menu_selector(CheatMenuPopup::onLoadMacro), 34.f, 0.36f);
		menu->addChildAtPosition(loadBtn, Anchor::Center, ccp(CX + 100.f, r4));

		m_macros = macro::list();
		this->refreshMacroName();
	}

	void refreshMacroName() {
		int count = static_cast<int>(m_macros.size());
		if (count == 0) {
			m_macroName->setString("No saved macros");
		} else {
			m_macroIndex = (m_macroIndex % count + count) % count;
			m_macroName->setString(
				fmt::format("{}/{} {}", m_macroIndex + 1, count, m_macros[m_macroIndex]).c_str()
			);
		}
		m_macroName->limitLabelWidth(130.f, 0.5f, 0.2f);
	}

	void refreshMacroSwitches() {
		this->setSwitch(m_recTrack, m_recKnob, macro::isRecording(), true);
		this->setSwitch(m_playTrack, m_playKnob, macro::isPlaying(), true);
		m_macroStatus->setString(macro::status().c_str());
	}

	void notify(std::string const& text) {
		Notification::create(text, NotificationIcon::Info)->show();
	}

	void onRecord(CCObject*) {
		macro::setRecording(!macro::isRecording());
		this->refreshMacroSwitches();
	}

	void onPlayMacro(CCObject*) {
		if (!macro::setPlaying(!macro::isPlaying())) {
			this->notify("Record or load a macro first");
		}
		this->refreshMacroSwitches();
	}

	void onSaveMacro(CCObject*) {
		this->notify(macro::save());
		m_macros = macro::list();
		this->refreshMacroName();
	}

	// pick a GDR file and convert it to .vrtx
	void onImportGdr(CCObject*) {
		Ref<CheatMenuPopup> self = this;
		async::spawn(
			file::pick(file::PickMode::OpenFile, file::FilePickOptions {
				.filters = { file::FilePickOptions::Filter {
					.description = "GDR macros",
					.files = { "*.gdr", "*.gdr2", "*.json" },
				}}
			}),
			[self](file::PickResult result) {
				if (result.isErr()) {
					Notification::create("Could not open the file picker", NotificationIcon::Error)->show();
					return;
				}
				auto picked = std::move(result).unwrap();
				if (!picked) return;  // cancelled

				auto message = macro::importGdr(picked->string());
				Notification::create(message, NotificationIcon::Info, 3.f)->show();

				// the menu may have been closed in the meantime
				if (!self->getParent()) return;
				self->m_macros = macro::list();
				self->refreshMacroName();
				self->refreshMacroSwitches();
			}
		);
	}

	void onMacroPrev(CCObject*) {
		m_macroIndex--;
		this->refreshMacroName();
	}

	void onMacroNext(CCObject*) {
		m_macroIndex++;
		this->refreshMacroName();
	}

	void onLoadMacro(CCObject*) {
		if (m_macros.empty()) return;
		this->notify(macro::load(m_macros[m_macroIndex]));
		this->refreshMacroSwitches();
	}

	// ----- tab: Settings -----

	void buildSettingsTab() {
		CCMenu* menu = nullptr;
		auto node = this->makeTab(5, menu);

		float rowCy[2] = {rowY(0), rowY(1)};
		const char* rowName[2] = {"Color 1", "Color 2"};

		for (int k = 0; k < 2; k++) {
			this->addCard(node, rowCy[k]);
			this->addText(node, rowName[k], ccp(-58.f, rowCy[k] + 11.f), 0.68f, true);

			auto marker = makeRoundedNode(
				24.f, 24.f, 7.f, ccc4f(0.f, 0.f, 0.f, 0.f), 1.2f, ccc4f(1.f, 1.f, 1.f, 1.f)
			);
			node->addChild(marker, 1);
			m_markers[k] = marker;

			for (int i = 0; i < PALETTE_COUNT; i++) {
				auto sw = CCNode::create();
				sw->setContentSize(CCSize(18.f, 18.f));
				sw->setAnchorPoint(ccp(0.5f, 0.5f));
				sw->ignoreAnchorPointForPosition(false);
				sw->addChild(makeRoundedNode(
					18.f, 18.f, 5.f,
					ccc4f(PALETTE[i].r / 255.f, PALETTE[i].g / 255.f, PALETTE[i].b / 255.f, 1.f),
					0.f, NO_BORDER
				));
				auto btn = SpringButton::create(
					sw, this,
					k == 0 ? menu_selector(CheatMenuPopup::onPickColor1)
					       : menu_selector(CheatMenuPopup::onPickColor2),
					1.2f
				);
				btn->setTag(i);
				menu->addChildAtPosition(btn, Anchor::Center, ccp(swatchX(i), rowCy[k] - 8.f));
			}
		}

		float c3 = rowY(2);
		this->addCard(node, c3);
		this->addText(node, "Animated", ccp(-58.f, c3 + 8.f), 0.72f, true);
		this->addText(node, "Off = static gradient", ccp(-58.f, c3 - 8.f), 0.5f, true, 150);
		auto animSwitch = this->makeSwitch(
			isAnimated(), menu_selector(CheatMenuPopup::onAnimToggle), &m_animTrack, &m_animKnob
		);
		menu->addChildAtPosition(animSwitch, Anchor::Center, ccp(CX + 95.f, c3));

		this->addText(node, "Drag the bubble to move it", ccp(CX, CY - 88.f), 0.5f, false, 110);
	}

	float markerRowY(int k) {
		return rowY(k) - 8.f;
	}

	void refreshMarkers() {
		int idx[2] = {colorIndex(1), colorIndex(2)};
		for (int k = 0; k < 2; k++) {
			m_markers[k]->setPosition(ccp(
				W / 2.f + swatchX(idx[k]) - 12.f,
				H / 2.f + this->markerRowY(k) - 12.f
			));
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

	void onAnimToggle(CCObject*) {
		bool v = !isAnimated();
		Mod::get()->setSavedValue<bool>("ui-anim", v);
		this->setSwitch(m_animTrack, m_animKnob, v, true);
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

// ---------------------------------------------------------------
// FPS counter (top-right corner, shown when the option is on)
// ---------------------------------------------------------------

class VortexFps : public CCNode {
protected:
	CCLabelBMFont* m_label = nullptr;
	float m_acc = 0.f;
	int m_frames = 0;

	bool init() override {
		if (!CCNode::init()) return false;

		m_label = CCLabelBMFont::create("FPS", "chatFont.fnt");
		m_label->setScale(0.55f);
		m_label->setOpacity(200);
		m_label->setAnchorPoint(ccp(1.f, 1.f));
		auto winSize = CCDirector::get()->getWinSize();
		m_label->setPosition(ccp(winSize.width - 6.f, winSize.height - 4.f));
		this->addChild(m_label);

		this->setVisible(opt("fps"));
		this->scheduleUpdate();
		return true;
	}

	void update(float dt) override {
		this->setVisible(opt("fps"));

		// speedhack scales dt, so undo it to measure real frames
		dt = realDt(dt);

		m_acc += dt;
		m_frames++;
		if (m_acc >= 0.5f) {
			int fps = static_cast<int>(static_cast<float>(m_frames) / m_acc + 0.5f);
			m_label->setString(fmt::format("{} FPS", fps).c_str());
			m_acc = 0.f;
			m_frames = 0;
		}
	}

public:
	static VortexFps* create() {
		auto ret = new VortexFps();
		if (ret->init()) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

// Overlays on every scene: FPS counter everywhere, bubble everywhere except inside a level.
class $modify(VortexDirector, CCDirector) {
	void willSwitchToScene(CCScene* newScene) {
		CCDirector::willSwitchToScene(newScene);

		if (!newScene) return;
		if (typeinfo_cast<CCTransitionScene*>(newScene)) return;

		if (!newScene->getChildByID("vortex-fps"_spr)) {
			if (auto fps = VortexFps::create()) {
				fps->setID("vortex-fps"_spr);
				newScene->addChild(fps, 1000);
			}
		}

		if (newScene->getChildByType<PlayLayer>(0)) return;
		if (newScene->getChildByType<LevelEditorLayer>(0)) return;
		if (newScene->getChildByID("vortex-bubble"_spr)) return;

		if (auto bubble = VortexBubble::create()) {
			bubble->setID("vortex-bubble"_spr);
			newScene->addChild(bubble, 100);
		}
	}
};

// ---------------------------------------------------------------
// Gameplay hooks
// ---------------------------------------------------------------

class $modify(CheatPlayLayer, PlayLayer) {
	struct Fields {
		bool forcedDebug = false;
		bool hidMarkers = false;
		// quick respawn
		bool respawnQueued = false;
		bool ourReset = false;
		double suppressUntil = 0.0;
		// autoclick
		bool clickDown = false;
		float clickPhase = 0.f;
	};

	void destroyPlayer(PlayerObject* player, GameObject* object) {
		if (object == m_anticheatSpike || !isNoclip()) {
			PlayLayer::destroyPlayer(player, object);

			// Quick respawn: restart right after death instead of waiting
			if (object != m_anticheatSpike && opt("quick-respawn") && !m_fields->respawnQueued) {
				bool dead = (m_player1 && m_player1->m_isDead) || (m_player2 && m_player2->m_isDead);
				if (dead) {
					m_fields->respawnQueued = true;
					this->runAction(CCSequence::create(
						CCDelayTime::create(0.f),
						CCCallFunc::create(this, callfunc_selector(CheatPlayLayer::instantReset)),
						nullptr
					));
				}
			}
		}
	}

	void instantReset() {
		m_fields->respawnQueued = false;
		m_fields->ourReset = true;
		this->delayedResetLevel();
		m_fields->ourReset = false;
		m_fields->suppressUntil = nowSeconds() + 1.5;
	}

	// The game's own delayed restart arrives later; skip it if we already restarted.
	void delayedResetLevel() {
		if (!m_fields->ourReset && opt("quick-respawn") && nowSeconds() < m_fields->suppressUntil) {
			return;
		}
		PlayLayer::delayedResetLevel();
	}

	void levelComplete() {
		macro::onLevelComplete();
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

	// Hide attempts
	void updateAttempts() {
		PlayLayer::updateAttempts();
		if (opt("hide-attempts") && m_attemptLabel) {
			m_attemptLabel->setVisible(false);
		}
	}

	// Hide the Testmode label
	void updateTestModeLabel() {
		PlayLayer::updateTestModeLabel();
		if (opt("hide-testmode") && m_statusLabel) {
			m_statusLabel->setVisible(false);
		}
	}

	// Show hitboxes
	bool shouldDrawDebugHitboxes() {
		if (opt("hitboxes")) return true;
		return PlayLayer::shouldDrawDebugHitboxes();
	}

	void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);

		// hitboxes
		if (opt("hitboxes")) {
			if (m_debugDrawNode) {
				if (!m_isDebugDrawEnabled) {
					m_isDebugDrawEnabled = true;
					m_fields->forcedDebug = true;
				}
				m_debugDrawNode->setVisible(true);
			}
		} else if (m_fields->forcedDebug) {
			m_fields->forcedDebug = false;
			m_isDebugDrawEnabled = false;
			if (m_debugDrawNode) {
				m_debugDrawNode->clear();
				m_debugDrawNode->setVisible(false);
			}
			if (m_debugDrawNode2) m_debugDrawNode2->clear();
		}

		// death markers
		if (opt("no-markers")) {
			if (m_localDeathMarkerLayer) m_localDeathMarkerLayer->setVisible(false);
			if (m_globalDeathMarkerLayer) m_globalDeathMarkerLayer->setVisible(false);
			m_fields->hidMarkers = true;
		} else if (m_fields->hidMarkers) {
			m_fields->hidMarkers = false;
			if (m_localDeathMarkerLayer) m_localDeathMarkerLayer->setVisible(true);
			if (m_globalDeathMarkerLayer) m_globalDeathMarkerLayer->setVisible(true);
		}

		// autoclick
		this->runAutoclick(dt);
	}

	void runAutoclick(float dt) {
		bool on = opt("autoclick") && !macro::isPlaying() && !stepper::isFrozen() && m_player1 && !m_player1->m_isDead && !m_isPaused;

		if (!on) {
			if (m_fields->clickDown) {
				this->setClick(false);
				m_fields->clickDown = false;
			}
			m_fields->clickPhase = 0.f;
			return;
		}

		// speedhack scales dt, so undo it: the rate is clicks per real second
		dt = realDt(dt);

		float period = 1.f / static_cast<float>(CPS_VALUES[cpsIndex()]);
		m_fields->clickPhase += dt;

		if (!m_fields->clickDown && m_fields->clickPhase >= period) {
			m_fields->clickPhase = 0.f;
			m_fields->clickDown = true;
			this->setClick(true);
		} else if (m_fields->clickDown && m_fields->clickPhase >= period * 0.5f) {
			m_fields->clickDown = false;
			this->setClick(false);
		}
	}

	void setClick(bool down) {
		this->handleButton(down, 1, true);
		if (m_gameState.m_isDualMode) this->handleButton(down, 1, false);
	}
};

// Wave trail: solid or hidden
class $modify(VortexStreak, HardStreak) {
	void updateStroke(float dt) {
		int mode = waveMode();
		if (mode == 1) {
			// normal blending instead of the see-through glow
			m_isSolid = true;
			this->setBlendFunc(ccBlendFunc{GL_ONE, GL_ONE_MINUS_SRC_ALPHA});
		}
		HardStreak::updateStroke(dt);
		if (mode == 2) this->clear();
	}
};

// Menu button in the pause menu (the bubble is hidden inside a level) + Confirm exit.
class $modify(VortexPauseLayer, PauseLayer) {
	struct Fields {
		bool confirmed = false;
	};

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

    void onQuit(CCObject* sender) {
		// after the user confirmed, let every nested call through
		if (m_fields->confirmed || !opt("confirm-exit")) {
			PauseLayer::onQuit(sender);
			return;
		}

		Ref<VortexPauseLayer> self = this;
		createQuickPopup(
			"Quit level?", "Do you really want to leave this level?", "Stay", "Quit",
			[self, sender](FLAlertLayer*, bool btn2) {
				if (!btn2) return;
				self->m_fields->confirmed = true;
				self->onQuit(sender);
			}
		);
	}
};
