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

#include "clickbot.hpp"
#include "features.hpp"
#include "renderer.hpp"
#include "layout.hpp"
#include "macro.hpp"
#include "pathfinder.hpp"
#include "stepper.hpp"
#include "themes.hpp"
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
	return isNoclip() || getSpeed() != 1.f || opt("autoclick") || pathfinder::isRunning() ||
		macro::isPlaying() || macro::usedThisAttempt() ||
		opt("trajectory") || trajectory::usedThisAttempt() ||
		opt("frame-step") || stepper::usedThisAttempt() ||
		layout::active() || features::tps() > 240 || features::usedTpsThisAttempt();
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
		// a render gives every frame exactly the same length
		float step = renderer::beforeFrame();
		if (step > 0.f) {
			s_appliedSpeed = 1.f;
			CCScheduler::update(step);
			renderer::afterFrame();
			return;
		}

		auto play = PlayLayer::get();
		bool inGame = play && !play->m_isPaused && !play->m_hasCompletedLevel;
		// the search runs ten times faster than the game
		s_appliedSpeed = inGame ? (pathfinder::isRunning() ? 10.f : getSpeed()) : 1.f;
		CCScheduler::update(dt * s_appliedSpeed);
	}
};

// ---------------------------------------------------------------
// Menu style: palette and drawing helpers
// ---------------------------------------------------------------

static const float PI_F = 3.14159265f;
static const char* VORTEX_VERSION = "v0.27.2";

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

// The tabs on the left, then the pages opened by a tile's "..." button.
static const int TAB_COUNT = 7;
enum Page {
	PAGE_FAVORITES, PAGE_CHEATS, PAGE_VISUAL, PAGE_PRACTICE, PAGE_INTERFACE, PAGE_MACRO, PAGE_SETTINGS,
	PAGE_SPEED, PAGE_CPS, PAGE_RENAME, PAGE_THEMES, PAGE_CLICKS, PAGE_PRACTICE2, PAGE_STATS, PAGE_SEARCH, PAGE_EXPORT, PAGE_COUNT
};

static const char* PAGE_TITLES[PAGE_COUNT] = {
	"Favorites", "Cheats", "Visual", "Practice", "Interface", "Macro", "Settings", "Speed", "Autoclick", "Rename", "Themes", "Clickbot", "Practice", "Level stats", "Search", "Export"
};
static const char* PAGE_HINTS[PAGE_COUNT] = {
	"Your pinned tiles", "Game advantages", "Icon, level and effects", "Training tools", "Labels and buttons",
	"Record and replay", "Look of the menu", "From 0.01x to 10x", "Clicks per second", "Latin letters and digits", "Flip through and apply", "Keyboard sounds for clicks", "New training tools", "Last played level", "Type a name or a word", "Video of a macro and GDR"
};

// every tile of the menu
enum Tile {
	TILE_NOCLIP, TILE_SPEED, TILE_AUTOCLICK, TILE_ACCURACY, TILE_MUSIC,
	TILE_LAYOUT, TILE_WAVE, TILE_RAINBOW, TILE_DEATH, TILE_PARTICLES, TILE_EFFECTS, TILE_SHAKE, TILE_PULSE,
	TILE_STEPPER, TILE_HITBOXES, TILE_TRAJECTORY, TILE_LINE, TILE_RESPAWN, TILE_STARTPOS,
	TILE_ATTEMPTS, TILE_MARKERS, TILE_TESTMODE, TILE_FPS, TILE_EXIT, TILE_PERCENT, TILE_CPSCOUNT,
	TILE_RECORD, TILE_PLAY, TILE_SAVE, TILE_GDR, TILE_LOAD,
	TILE_ANIMATION, TILE_THEME, TILE_CLICKBOT,
	TILE_TRAIL, TILE_SMARTSTART, TILE_GHOST, TILE_AUTOCP, TILE_STATS, TILE_CLICKSHOW, TILE_TPS, TILE_INDICATOR,
	TILE_VIDEOSIZE, TILE_VIDEOFPS, TILE_VIDEOSOUND, TILE_RENDER, TILE_SAVEVIDEO, TILE_EXPORTGDR,
	TILE_PATHFINDER,
	TILE_COUNT
};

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

	float held() const {
		return m_held;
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

// Text in the mod's own smooth font.
static CCLabelBMFont* uiLabel(char const* text, float scale) {
	auto label = CCLabelBMFont::create(text, "ui.fnt"_spr);
	if (!label) label = CCLabelBMFont::create(text, "chatFont.fnt");
	label->setScale(scale);
	return label;
}

// draw nodes want colors already multiplied by their alpha
static ccColor4F tint(ccColor3B c, float a) {
	return ccc4f(c.r / 255.f * a, c.g / 255.f * a, c.b / 255.f * a, a);
}

static CCNode* boxNode(float w, float h) {
	auto node = CCNode::create();
	node->setContentSize(CCSize(w, h));
	node->setAnchorPoint(ccp(0.5f, 0.5f));
	node->ignoreAnchorPointForPosition(false);
	return node;
}

static void redraw(CCDrawNode* d, float w, float h, float r, ccColor4F fill, float bw, ccColor4F border) {
	d->clear();
	auto pts = roundedRect(w, h, r);
	d->drawPolygon(pts.data(), static_cast<unsigned int>(pts.size()), fill, bw, border);
}

// ---------------------------------------------------------------
// The round Vortex icon in the style of the theme
// ---------------------------------------------------------------

class VortexBadge : public CCNode {
protected:
	CCSprite* m_logo = nullptr;  // the normal logo, used by the Custom theme
	CCDrawNode* m_draw = nullptr;
	float m_radius = 19.f;
	float m_time = 0.f;
	float m_wait = 0.f;
	int m_forced = -1;
	int m_drawn = -1;

	bool setup(float radius) {
		if (!CCNode::init()) return false;
		m_radius = radius;
		this->setContentSize(CCSize(radius * 2.f, radius * 2.f));
		this->setAnchorPoint(ccp(0.5f, 0.5f));
		this->ignoreAnchorPointForPosition(false);

		m_logo = CCSprite::create("bubble.png"_spr);
		if (m_logo) {
			m_logo->setScale(radius * 2.f / m_logo->getContentSize().width);
			m_logo->setPosition(ccp(radius, radius));
			this->addChild(m_logo);
		} else {
			log::error("Vortex: bubble.png not found, drawing the icon");
		}

		m_draw = CCDrawNode::create();
		// the ornaments reach outside of the node
		m_draw->m_bUseArea = false;
		m_draw->setPosition(ccp(radius, radius));
		this->addChild(m_draw, 1);

		this->refresh();
		this->scheduleUpdate();
		return true;
	}

	int themeIndex() {
		return m_forced >= 0 ? m_forced : themes::current();
	}

	void refresh() {
		int index = this->themeIndex();
		m_drawn = index;
		m_draw->clear();
		bool useLogo = index == 0 && m_logo;
		if (m_logo) m_logo->setVisible(useLogo);
		if (!useLogo) themes::badge(m_draw, index, m_radius, m_time);
	}

public:
	// shows this theme instead of the saved one
	void force(int index) {
		m_forced = index;
		this->refresh();
	}

	void update(float dt) override {
		if (this->themeIndex() != m_drawn) {
			this->refresh();
			return;
		}
		if (m_drawn == 0 || !isAnimated()) return;
		dt = realDt(dt);
		m_time += dt;
		m_wait += dt;
		if (m_wait < 1.f / 31.f) return;
		m_wait = 0.f;
		this->refresh();
	}

	static VortexBadge* create(float radius) {
		auto ret = new VortexBadge();
		if (ret->setup(radius)) {
			ret->autorelease();
			return ret;
		}
		delete ret;
		return nullptr;
	}
};

// ---------------------------------------------------------------
// "Are you sure?" window in the style of the theme
// ---------------------------------------------------------------

class VortexConfirm : public Popup {
protected:
	static constexpr float W = 260.f;
	static constexpr float H = 130.f;

	themes::View* m_background = nullptr;
	std::function<void()> m_onYes;

	bool setup(char const* title, std::string const& text, char const* no, char const* yes, std::function<void()> onYes) {
		if (!Popup::init(W, H)) return false;
		m_onYes = std::move(onYes);
		m_bgSprite->setVisible(false);
		m_closeBtn->setVisible(false);

		int theme = themes::current();
		m_background = themes::View::create(W, H);
		m_background->show(theme, PALETTE[colorIndex(1)], PALETTE[colorIndex(2)], isAnimated());
		m_mainLayer->addChild(m_background, -4);
		m_mainLayer->addChild(m_background->front(), 6);

		auto panel = makeRoundedNode(W - 20.f, H - 16.f, 12.f, ccc4f(0.f, 0.f, 0.f, 0.28f), 0.f, NO_BORDER);
		panel->setPosition(ccp(10.f, 8.f));
		m_mainLayer->addChild(panel, -2);

		auto head = uiLabel(title, 0.9f);
		head->setPosition(ccp(W / 2.f, H - 30.f));
		head->limitLabelWidth(W - 36.f, 0.9f, 0.3f);
		m_mainLayer->addChild(head, 1);

		auto body = uiLabel(text.c_str(), 0.58f);
		body->setPosition(ccp(W / 2.f, H - 56.f));
		body->limitLabelWidth(W - 32.f, 0.58f, 0.2f);
		m_mainLayer->addChild(body, 1);

		auto menu = SpringMenu::create();
		menu->setContentSize(CCSize(W, H));
		menu->setAnchorPoint(ccp(0.5f, 0.5f));
		menu->ignoreAnchorPointForPosition(false);
		menu->setPosition(ccp(W / 2.f, H / 2.f));
		m_mainLayer->addChild(menu, 2);

		ccColor3B accent = themes::accent(theme);
		char const* names[2] = {no, yes};
		for (int i = 0; i < 2; i++) {
			auto node = boxNode(90.f, 32.f);
			node->addChild(makeRoundedNode(90.f, 32.f, 9.f, whiteA(i ? 0.30f : 0.12f), 0.7f, tint(accent, i ? 1.f : 0.75f)));
			auto label = uiLabel(names[i], 0.75f);
			label->setPosition(ccp(45.f, 16.f));
			node->addChild(label, 1);
			auto button = SpringButton::create(node, this, menu_selector(VortexConfirm::onAnswer), 1.1f);
			button->setTag(i);
			button->setPosition(ccp(W / 2.f + (i ? 52.f : -52.f), 32.f));
			menu->addChild(button);
		}

		this->scheduleUpdate();
		return true;
	}

	void onAnswer(CCObject* sender) {
		bool yes = static_cast<CCNode*>(sender)->getTag() == 1;
		auto action = m_onYes;
		this->onClose(sender);
		if (yes && action) action();
	}

public:
	void update(float dt) override {
		m_background->tick(realDt(dt));
	}

	static void ask(char const* title, std::string const& text, char const* no, char const* yes, std::function<void()> onYes) {
		auto ret = new VortexConfirm();
		if (ret->setup(title, text, no, yes, std::move(onYes))) {
			ret->autorelease();
			ret->show();
			return;
		}
		delete ret;
	}
};

// what a tile does, shown while it is held
static char const* tileHelp(int tile) {
	switch (tile) {
		case TILE_NOCLIP: return "Walk through spikes and blocks\nwithout dying.";
		case TILE_SPEED: return "Make the whole game slower or faster.\nThe ... button sets the number.";
		case TILE_AUTOCLICK: return "Clicks for you.\nThe ... button sets clicks per second.";
		case TILE_ACCURACY: return "With noclip: shows how much of the\nrun you would have survived.";
		case TILE_MUSIC: return "The song follows the speedhack.";
		case TILE_CLICKBOT: return "Plays keyboard sounds when you click.";
		case TILE_TPS: return "More physics steps per second.\nExperimental.";
		case TILE_INDICATOR: return "A dot in the level. Red: cheats were\nused and the win will not be saved.";
		case TILE_LAYOUT: return "Shows only the gameplay objects,\nwithout decoration.";
		case TILE_RAINBOW: return "Your icon changes colors.";
		case TILE_WAVE: return "Changes how the wave trail looks.";
		case TILE_DEATH: return "No explosion when you die.";
		case TILE_PARTICLES: return "Hides particles.";
		case TILE_EFFECTS: return "Hides level effects.";
		case TILE_SHAKE: return "The camera does not shake.";
		case TILE_PULSE: return "Objects and colors do not pulse.";
		case TILE_STEPPER: return "Freeze the level and move\nframe by frame.";
		case TILE_HITBOXES: return "Outlines of what can hit you.";
		case TILE_TRAJECTORY: return "Shows where you fly\nif you click or do not.";
		case TILE_LINE: return "How far the trajectory looks ahead.";
		case TILE_RESPAWN: return "Starts again right after death.";
		case TILE_STARTPOS: return "Switch between StartPos objects\nof the level.";
		case TILE_TRAIL: return "Draws your path and the spot\nwhere you hit something.";
		case TILE_GHOST: return "A shadow of your best attempt\nplays next to you.";
		case TILE_SMARTSTART: return "After death, offers to practice\nfrom just before that place.";
		case TILE_AUTOCP: return "Places checkpoints for you\nin practice mode.";
		case TILE_STATS: return "Deaths, time and the places\nwhere you die most.";
		case TILE_ATTEMPTS: return "Hides the attempt counter.";
		case TILE_TESTMODE: return "Hides the Testmode label.";
		case TILE_MARKERS: return "No death markers in practice.";
		case TILE_FPS: return "Frames per second on screen.";
		case TILE_EXIT: return "Asks before you leave a level.";
		case TILE_PERCENT: return "Percent with decimals.";
		case TILE_CPSCOUNT: return "Your clicks per second on screen.";
		case TILE_CLICKSHOW: return "Shows the buttons you press.";
		case TILE_RECORD: return "Records your clicks as a macro.";
		case TILE_PLAY: return "Plays the macro back.";
		case TILE_SAVE: return "Saves the macro as .vrtx.";
		case TILE_GDR: return "Loads a macro made by another bot.";
		case TILE_LOAD: return "Loads the chosen macro.";
		case TILE_ANIMATION: return "Moving background of the menu.";
		case TILE_THEME: return "Choose how the menu looks.";
		case TILE_VIDEOSIZE: return "Size of the video.\nBigger renders slower.";
		case TILE_VIDEOFPS: return "Frames per second of the video.";
		case TILE_VIDEOSOUND: return "Adds the song of the level.";
		case TILE_RENDER: return "Pause in a level, then press.\nThe macro plays from the start.";
		case TILE_SAVEVIDEO: return "Copies the last video to your files.";
		case TILE_EXPORTGDR: return "Saves the macro for other bots.";
		case TILE_PATHFINDER: return "Experimental: searches for a way\nthrough a level.";
		default: return "";
	}
}

static std::string lowercase(std::string text) {
	for (auto& c : text) {
		if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
		if (c == '\n') c = ' ';
	}
	return text;
}

class CheatMenuPopup : public Popup {
protected:
	static constexpr float W = 420.f;
	static constexpr float H = 270.f;
	// the area right of the tabs
	static constexpr float LEFT = 112.f;
	static constexpr float WIDTH = 298.f;
	static constexpr float TILE_W = 146.f;
	static constexpr float TILE_H = 50.f;
	static constexpr float MORE_W = 32.f;  // the "..." part of a tile

	struct TileView {
		CCDrawNode* bg = nullptr;
		CCDrawNode* dot = nullptr;
		CCLabelBMFont* sub = nullptr;
		CCNode* button = nullptr;
		CCNode* more = nullptr;
		CCDrawNode* pin = nullptr;  // star shown while favorites are edited
		float width = 0.f;
	};
	static constexpr int FAVORITE_MAX = 8;

	static float rowY(int row) {
		return H - 46.f - TILE_H / 2.f - 56.f * static_cast<float>(row);
	}
	static float colX(int col) {
		return LEFT + TILE_W / 2.f + (TILE_W + 6.f) * static_cast<float>(col);
	}
	static float tabY(int i) {
		return 208.f - 28.f * static_cast<float>(i);
	}

	themes::View* m_background = nullptr;
	// the theme picker
	themes::View* m_preview = nullptr;
	CCLabelBMFont* m_themeName = nullptr;
	int m_shownTheme = 0;  // the theme on screen, saved only by Apply
	VortexBadge* m_logoBadge = nullptr;
	CCMenu* m_springMenu = nullptr;
	CCNode* m_pages[PAGE_COUNT] = {};
	CCMenu* m_menus[PAGE_COUNT] = {};
	CCLabelBMFont* m_tabLabels[TAB_COUNT] = {};
	CCDrawNode* m_selector = nullptr;
	CCLabelBMFont* m_title = nullptr;
	CCLabelBMFont* m_hint = nullptr;
	TileView m_tiles[TILE_COUNT];
	std::string m_titles[TILE_COUNT];
	int m_moreOf[TILE_COUNT] = {};
	bool m_pinnable[TILE_COUNT] = {};
	// copies of the pinned tiles on the Favorites page
	std::vector<std::pair<int, TileView>> m_favoriteTiles;
	CCLabelBMFont* m_favoritesEmpty = nullptr;
	CCNode* m_done = nullptr;
	bool m_editing = false;
	// level statistics
	CCLabelBMFont* m_statsName = nullptr;
	CCLabelBMFont* m_statsNumbers[2] = {};
	CCDrawNode* m_statsChart = nullptr;
	// card shown while a tile is held
	CCNode* m_help = nullptr;
	CCLabelBMFont* m_helpTitle = nullptr;
	CCLabelBMFont* m_helpText = nullptr;
	CCObject* m_skipTap = nullptr;  // the held tile must not switch on release
	// search
	TextInput* m_searchInput = nullptr;
	CCLabelBMFont* m_searchEmpty = nullptr;
	std::vector<std::pair<int, TileView>> m_searchTiles;
	CCDrawNode* m_markers[2] = {};
	TextInput* m_speedInput = nullptr;
	TextInput* m_nameInput = nullptr;
	CCLabelBMFont* m_cpsLabel = nullptr;
	CCLabelBMFont* m_macroName = nullptr;
	CCLabelBMFont* m_packLabel = nullptr;
	CCLabelBMFont* m_volumeLabel = nullptr;
	std::vector<std::string> m_macros;
	int m_macroIndex = 0;
	int m_page = PAGE_CHEATS;

	bool init() override {
		if (!Popup::init(W, H)) return false;

		this->setID("vortex-popup"_spr);
		m_macros = macro::list();
		m_shownTheme = themes::current();

		this->buildBackground();
		this->buildHeader();
		this->buildTabs();
		for (int i = 0; i < PAGE_COUNT; i++) this->makePage(i);
		this->buildCheatsPage();
		this->buildVisualPage();
		this->buildPracticePage();
		this->buildInterfacePage();
		this->buildMacroPage();
		this->buildSettingsPage();
		this->buildSpeedPage();
		this->buildCpsPage();
		this->buildRenamePage();
		this->buildThemesPage();
		this->buildClicksPage();
		this->buildPractice2Page();
		this->buildStatsPage();
		this->buildFavoritesPage();
		this->buildSearchPage();
		this->buildExportPage();
		this->buildHelp();

		this->applyColors();
		this->refreshTiles();
		this->refreshMarkers();
		this->showPage(PAGE_CHEATS, false);
		// the opening effect of the theme (not with Animation off)
		m_background->open();
		this->scheduleUpdate();
		return true;
	}

	// ----- background: drawn by the chosen theme -----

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

		m_background = themes::View::create(W, H);
		m_mainLayer->addChild(m_background, -4);
		// decorations of the theme go above the buttons
		m_mainLayer->addChild(m_background->front(), 6);

		// dark panels under the tabs and the tiles
		this->addPanel(8.f, 8.f, 96.f, H - 16.f, 0.34f);
		this->addPanel(LEFT - 5.f, 3.f, WIDTH + 10.f, 225.f, 0.24f);
	}

	void addPanel(float x, float y, float w, float h, float alpha) {
		auto p = makeRoundedNode(w, h, 12.f, ccc4f(0.f, 0.f, 0.f, alpha), 0.f, NO_BORDER);
		p->setPosition(ccp(x, y));
		m_mainLayer->addChild(p, -2);
	}

	// everything that depends on the theme and the two chosen colors
	void applyColors() {
		this->applyBackground();
		m_logoBadge->force(m_shownTheme);
		redraw(m_selector, 84.f, 28.f, 9.f, whiteA(0.24f), 0.7f, tint(themes::accent(m_shownTheme), 0.7f));
	}

	void applyBackground() {
		m_background->show(m_shownTheme, PALETTE[colorIndex(1)], PALETTE[colorIndex(2)], isAnimated());
	}

	void update(float dt) override {
		// Keep the animation speed steady even when speedhack is on.
		m_background->tick(realDt(dt));
		if (m_page == PAGE_THEMES) m_preview->tick(realDt(dt));
		if (m_page == PAGE_MACRO) this->refreshStatus();
		this->updateHelp();
	}

	// ----- hold a tile to read about it -----

	void buildHelp() {
		m_help = CCNode::create();
		auto card = makeRoundedNode(WIDTH, 68.f, 12.f, ccc4f(0.f, 0.f, 0.f, 0.92f), 0.7f, whiteA(0.5f));
		card->setPosition(ccp(0.f, -34.f));
		m_help->addChild(card);

		m_helpTitle = uiLabel("", 0.75f);
		m_helpTitle->setPosition(ccp(WIDTH / 2.f, 20.f));
		m_help->addChild(m_helpTitle, 1);

		m_helpText = uiLabel("", 0.55f);
		m_helpText->setAlignment(kCCTextAlignmentCenter);
		m_helpText->setPosition(ccp(WIDTH / 2.f, -9.f));
		m_help->addChild(m_helpText, 1);

		m_help->setVisible(false);
		m_mainLayer->addChild(m_help, 30);
	}

	int tileOfButton(CCNode* button) {
		for (int i = 0; i < TILE_COUNT; i++) {
			if (m_tiles[i].button == button) return i;
		}
		for (auto& [tile, view] : m_favoriteTiles) {
			if (view.button == button) return tile;
		}
		for (auto& [tile, view] : m_searchTiles) {
			if (view.button == button) return tile;
		}
		return -1;
	}

	void updateHelp() {
		auto button = SpringButton::pressed();
		if (!button) {
			m_help->setVisible(false);
			m_skipTap = nullptr;
			return;
		}
		if (m_help->isVisible() || button->held() < 0.5f) return;
		int tile = this->tileOfButton(button);
		if (tile < 0) return;

		m_skipTap = button;
		m_helpTitle->setString(m_titles[tile].c_str());
		m_helpText->setString(tileHelp(tile));
		m_helpText->limitLabelWidth(WIDTH - 20.f, 0.55f, 0.2f);
		// on the other half of the menu than the finger
		float y = button->getPositionY() > H / 2.f - 20.f ? 52.f : 180.f;
		m_help->setPosition(ccp(LEFT, y));
		m_help->setVisible(true);
	}

	// ----- search -----

	void buildSearchPage() {
		float middle = LEFT + WIDTH / 2.f;

		m_searchInput = TextInput::create(300.f, "Search", "ui.fnt"_spr);
		m_searchInput->setFilter("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ");
		m_searchInput->setMaxCharCount(20);
		m_searchInput->setScale(0.9f);
		m_searchInput->setPosition(ccp(middle, rowY(0)));
		m_searchInput->setCallback([this](std::string const&) {
			this->rebuildSearch();
		});
		m_pages[PAGE_SEARCH]->addChild(m_searchInput, 3);

		m_searchEmpty = uiLabel("Nothing found", 0.7f);
		m_searchEmpty->setPosition(ccp(middle, rowY(2)));
		m_searchEmpty->setVisible(false);
		m_pages[PAGE_SEARCH]->addChild(m_searchEmpty, 1);

		this->addButton(
			m_menus[PAGE_CHEATS], this->roundButton("Search", 52.f, 26.f, 0.62f), ccp(W - 68.f, H - 23.f),
			menu_selector(CheatMenuPopup::onMore), PAGE_SEARCH
		);
	}

	void rebuildSearch() {
		for (auto& [tile, view] : m_searchTiles) {
			if (view.button) view.button->removeFromParent();
			if (view.more) view.more->removeFromParent();
		}
		m_searchTiles.clear();

		std::string query = lowercase(m_searchInput->getString());
		if (query.empty()) {
			m_searchEmpty->setVisible(false);
			return;
		}

		// names first, then descriptions
		std::vector<int> found;
		for (int pass = 0; pass < 2; pass++) {
			for (int i = 0; i < TILE_COUNT && found.size() < 6; i++) {
				if (!m_pinnable[i] || std::find(found.begin(), found.end(), i) != found.end()) continue;
				std::string text = lowercase(pass ? tileHelp(i) : m_titles[i]);
				if (text.find(query) != std::string::npos) found.push_back(i);
			}
		}

		for (int i = 0; i < static_cast<int>(found.size()); i++) {
			int tile = found[i];
			auto view = this->makeTile(
				PAGE_SEARCH, 1 + i / 2, i % 2, tile, m_titles[tile].c_str(), m_moreOf[tile], TILE_W
			);
			m_searchTiles.push_back({tile, view});
		}
		m_searchEmpty->setVisible(found.empty());
		this->refreshTiles();
	}

	// only touches the label when the text really changed
	void refreshStatus() {
		std::string status = macro::status();
		if (status == m_hint->getString()) return;
		m_hint->setString(status.c_str());
		m_hint->limitLabelWidth(250.f, 0.6f, 0.2f);
	}

	// ----- header and tabs -----

	CCNode* roundButton(char const* text, float w, float h, float textScale) {
		auto node = boxNode(w, h);
		node->addChild(makeRoundedNode(w, h, 9.f, whiteA(0.09f), 0.5f, whiteA(0.16f)));
		auto label = uiLabel(text, textScale);
		label->setPosition(ccp(w / 2.f, h / 2.f));
		node->addChild(label, 1);
		return node;
	}

	SpringButton* addButton(CCMenu* menu, CCNode* visual, CCPoint pos, SEL_MenuHandler cb, int tag = 0, float grow = 1.1f) {
		auto button = SpringButton::create(visual, this, cb, grow);
		button->setTag(tag);
		button->setPosition(pos);
		menu->addChild(button);
		return button;
	}

	void buildHeader() {
		m_springMenu = SpringMenu::create();
		m_springMenu->setContentSize(CCSize(W, H));
		m_springMenu->setAnchorPoint(ccp(0.5f, 0.5f));
		m_springMenu->ignoreAnchorPointForPosition(false);
		m_springMenu->setPosition(ccp(W / 2.f, H / 2.f));
		m_mainLayer->addChild(m_springMenu, 5);

		m_logoBadge = VortexBadge::create(12.f);
		m_logoBadge->setPosition(ccp(27.f, H - 27.f));
		m_mainLayer->addChild(m_logoBadge, 1);

		auto name = uiLabel("Vortex", 0.85f);
		name->setAnchorPoint(ccp(0.f, 0.5f));
		name->setPosition(ccp(43.f, H - 27.f));
		m_mainLayer->addChild(name, 1);

		auto version = uiLabel(VORTEX_VERSION, 0.55f);
		version->setOpacity(170);
		version->setPosition(ccp(56.f, 19.f));
		m_mainLayer->addChild(version, 1);

		m_title = uiLabel("", 1.f);
		m_title->setAnchorPoint(ccp(0.f, 0.5f));
		m_title->setPosition(ccp(LEFT + 2.f, H - 18.f));
		m_mainLayer->addChild(m_title, 1);

		m_hint = uiLabel("", 0.6f);
		m_hint->setOpacity(215);
		m_hint->setAnchorPoint(ccp(0.f, 0.5f));
		m_hint->setPosition(ccp(LEFT + 2.f, H - 35.f));
		m_mainLayer->addChild(m_hint, 1);

		// our own close button instead of the green one from the game
		m_closeBtn->setVisible(false);
		this->addButton(
			m_springMenu, this->roundButton("X", 26.f, 26.f, 0.8f), ccp(W - 23.f, H - 23.f),
			menu_selector(CheatMenuPopup::onCloseBtn), 0, 1.18f
		);
	}

public:
	void closeMenu() {
		this->onClose(nullptr);
	}

protected:
	void onCloseBtn(CCObject* sender) {
		this->onClose(sender);
	}

	void buildTabs() {
		m_selector = CCDrawNode::create();
		m_mainLayer->addChild(m_selector, -1);

		for (int i = 0; i < TAB_COUNT; i++) {
			auto node = boxNode(84.f, 28.f);
			auto label = uiLabel(PAGE_TITLES[i], 0.72f);
			label->setPosition(ccp(42.f, 14.f));
			node->addChild(label);
			m_tabLabels[i] = label;

			this->addButton(
				m_springMenu, node, ccp(56.f, tabY(i)),
				menu_selector(CheatMenuPopup::onTab), i
			);
		}
	}

	void makePage(int index) {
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
		m_pages[index] = node;
		m_menus[index] = menu;
	}

	void showPage(int page, bool animate) {
		if (m_searchInput && page != PAGE_SEARCH) m_searchInput->unfocus();
		// leaving the picker without Apply brings the saved theme back
		if (m_page == PAGE_THEMES && page != PAGE_THEMES && m_shownTheme != themes::current()) {
			m_shownTheme = themes::current();
			this->applyColors();
			this->refreshTiles();
		}
		m_page = page;
		if (page == PAGE_FAVORITES) this->rebuildFavorites();
		if (page == PAGE_STATS) this->refreshStats();
		if (m_preview) m_preview->front()->setVisible(page == PAGE_THEMES);
		for (int i = 0; i < PAGE_COUNT; i++) m_pages[i]->setVisible(i == page);

		m_title->setString(PAGE_TITLES[page]);
		m_hint->setString(PAGE_HINTS[page]);
		m_hint->setScale(0.6f);
		if (m_editing) m_hint->setString("Tap tiles to pin or unpin");
		if (page == PAGE_MACRO) this->refreshStatus();
		this->showDone();

		// a "..." page belongs to the Cheats tab
		int tab = page < TAB_COUNT ? page
			: page == PAGE_RENAME || page == PAGE_EXPORT ? PAGE_MACRO
			: page == PAGE_THEMES ? PAGE_SETTINGS
			: page == PAGE_PRACTICE2 || page == PAGE_STATS ? PAGE_PRACTICE
			: PAGE_CHEATS;
		for (int i = 0; i < TAB_COUNT; i++) m_tabLabels[i]->setOpacity(i == tab ? 255 : 150);

		CCPoint target = ccp(56.f - 42.f, tabY(tab) - 14.f);
		m_selector->stopAllActions();
		if (animate) {
			m_selector->runAction(CCEaseExponentialOut::create(CCMoveTo::create(0.3f, target)));
		} else {
			m_selector->setPosition(target);
		}

		// the new page slides in from the right
		auto node = m_pages[page];
		node->stopAllActions();
		node->setPosition(ccp(W / 2.f, H / 2.f));
		if (animate) {
			node->setPosition(ccp(W / 2.f + 16.f, H / 2.f));
			node->runAction(CCEaseExponentialOut::create(CCMoveTo::create(0.3f, ccp(W / 2.f, H / 2.f))));
		}
	}

	void onTab(CCObject* sender) {
		int tab = static_cast<CCNode*>(sender)->getTag();
		if (tab != m_page) this->showPage(tab, true);
	}

	void onBack(CCObject*) {
		this->showPage(PAGE_CHEATS, true);
	}

	// ----- tiles -----

	// A tile with a name and a line under it. With "more" set, a narrow "..." button
	// on its right opens that page.
	void addTile(int page, int row, int col, int tile, char const* title, int more = -1, float width = TILE_W) {
		m_titles[tile] = title;
		m_moreOf[tile] = more;
		m_pinnable[tile] = page != PAGE_MACRO && page != PAGE_SETTINGS && page != PAGE_EXPORT;
		m_tiles[tile] = this->makeTile(page, row, col, tile, title, more, width);
	}

	TileView makeTile(int page, int row, int col, int tile, char const* title, int more, float width) {
		float main = more >= 0 ? width - MORE_W - 2.f : width;
		float left = colX(col) - TILE_W / 2.f;
		TileView view;
		view.width = main;

		auto node = boxNode(main, TILE_H);
		view.bg = CCDrawNode::create();
		node->addChild(view.bg);

		view.dot = makeRoundedNode(6.f, 6.f, 2.9f, ccc4f(1.f, 1.f, 1.f, 1.f), 0.f, NO_BORDER);
		view.dot->setPosition(ccp(main - 14.f, TILE_H - 15.f));
		node->addChild(view.dot, 1);

		auto name = uiLabel(title, 0.78f);
		name->setAnchorPoint(ccp(0.f, 0.5f));
		name->setPosition(ccp(11.f, 32.f));
		name->limitLabelWidth(main - 28.f, 0.78f, 0.3f);
		node->addChild(name, 1);

		view.sub = uiLabel("", 0.56f);
		view.sub->setOpacity(200);
		view.sub->setAnchorPoint(ccp(0.f, 0.5f));
		view.sub->setPosition(ccp(11.f, 15.f));
		node->addChild(view.sub, 1);

		view.pin = CCDrawNode::create();
		CCPoint star[10];
		for (int i = 0; i < 10; i++) {
			float a = PI_F / 2.f + PI_F * static_cast<float>(i) / 5.f;
			float r = i % 2 ? 3.f : 6.5f;
			star[i] = ccp(main - 13.f + r * std::cos(a), 14.f + r * std::sin(a));
		}
		for (int i = 0; i < 10; i += 2) {
			CCPoint tip[4] = {ccp(main - 13.f, 14.f), star[(i + 9) % 10], star[i], star[i + 1]};
			view.pin->drawPolygon(tip, 4, ccc4f(1.f, 0.85f, 0.2f, 1.f), 0.f, NO_BORDER);
		}
		view.pin->setVisible(false);
		node->addChild(view.pin, 2);

		view.button = this->addButton(
			m_menus[page], node, ccp(left + main / 2.f, rowY(row)),
			menu_selector(CheatMenuPopup::onTile), tile, 1.05f
		);

		if (more >= 0) {
			view.more = this->addButton(
				m_menus[page], this->roundButton("...", MORE_W, TILE_H, 0.8f),
				ccp(left + width - MORE_W / 2.f, rowY(row)),
				menu_selector(CheatMenuPopup::onMore), more
			);
		}
		return view;
	}

	bool tileOn(int tile) {
		switch (tile) {
			case TILE_NOCLIP: return isNoclip();
			case TILE_SPEED: return getSpeed() != 1.f;
			case TILE_AUTOCLICK: return opt("autoclick");
			case TILE_CLICKBOT: return opt("clickbot");
			case TILE_RESPAWN: return opt("quick-respawn");
			case TILE_EXIT: return opt("confirm-exit");
			case TILE_LAYOUT: return opt("layout");
			case TILE_HITBOXES: return opt("hitboxes");
			case TILE_WAVE: return waveMode() != 0;
			case TILE_ATTEMPTS: return opt("hide-attempts");
			case TILE_MARKERS: return opt("no-markers");
			case TILE_TESTMODE: return opt("hide-testmode");
			case TILE_FPS: return opt("fps");
			case TILE_TRAJECTORY: return opt("trajectory");
			case TILE_RAINBOW: return opt("rainbow");
			case TILE_DEATH: return opt("no-death");
			case TILE_PARTICLES: return opt("no-particles");
			case TILE_EFFECTS: return opt("no-effects");
			case TILE_SHAKE: return opt("no-shake");
			case TILE_PULSE: return opt("no-pulse");
			case TILE_ACCURACY: return opt("accuracy");
			case TILE_MUSIC: return opt("music-speed");
			case TILE_STARTPOS: return opt("startpos");
			case TILE_PERCENT: return opt("exact-percent");
			case TILE_CPSCOUNT: return opt("cps");
			case TILE_STEPPER: return opt("frame-step");
			case TILE_RECORD: return macro::isRecording();
			case TILE_PLAY: return macro::isPlaying();
			case TILE_ANIMATION: return isAnimated();
			case TILE_TRAIL: return opt("hit-trail");
			case TILE_SMARTSTART: return opt("smart-start");
			case TILE_GHOST: return opt("ghost");
			case TILE_AUTOCP: return features::autoCheckpointDelay() > 0.f;
			case TILE_CLICKSHOW: return opt("clicks-show");
			case TILE_TPS: return features::tps() > 240;
			case TILE_INDICATOR: return !opt("indicator-off");
			case TILE_VIDEOSOUND: return renderer::sound();
			case TILE_PATHFINDER: return pathfinder::isRunning();
			default: return false;
		}
	}

	std::string tileText(int tile) {
		static const char* LENGTHS[3] = {"Short", "Medium", "Long"};
		bool on = this->tileOn(tile);
		switch (tile) {
			case TILE_NOCLIP: return on ? "No deaths" : "Off";
			case TILE_SPEED: return fmt::format("x{:g}", getSpeed());
			case TILE_AUTOCLICK: return fmt::format("{}, {} CPS", on ? "On" : "Off", CPS_VALUES[cpsIndex()]);
			case TILE_RESPAWN: return "Restart at once";
			case TILE_EXIT: return "Ask before leaving";
			case TILE_LAYOUT: return "Re-enter the level";
			case TILE_HITBOXES: return "Show outlines";
			case TILE_WAVE: return WAVE_NAMES[waveMode()];
			case TILE_ATTEMPTS: return "Attempt counter";
			case TILE_MARKERS: return "Of past deaths";
			case TILE_TESTMODE: return "Testmode label";
			case TILE_FPS: return "Frames per second";
			case TILE_TRAJECTORY: return "Path preview";
			case TILE_RAINBOW: return "Changing colors";
			case TILE_DEATH: return "No explosion";
			case TILE_PARTICLES: return "Hide particles";
			case TILE_EFFECTS: return "Circles and flashes";
			case TILE_SHAKE: return "Still camera";
			case TILE_PULSE: return "No music pulsing";
			case TILE_ACCURACY: return "Shown with Noclip";
			case TILE_MUSIC: return "Follows Speed";
			case TILE_STARTPOS: return "Arrows in level";
			case TILE_PERCENT: return "Like 47.35%";
			case TILE_CPSCOUNT: return "Your clicks";
			case TILE_LINE: return LENGTHS[std::clamp(Mod::get()->getSavedValue<int>("traj-len", 1), 0, 2)];
			case TILE_STEPPER: return "Stop and Step";
			case TILE_RECORD: return "Also in practice";
			case TILE_PLAY: return "Current macro";
			case TILE_SAVE: return "As .vrtx";
			case TILE_GDR: return "Convert a file";
			case TILE_LOAD: return "The one shown above";
			case TILE_ANIMATION: return on ? "Moving" : "Still";
			case TILE_THEME: return themes::name(themes::current());
			case TILE_CLICKBOT: return fmt::format("{}, {}", on ? "On" : "Off", clickbot::packName(clickbot::pack()));
			case TILE_TRAIL: return "Path and hit spot";
			case TILE_SMARTSTART: return "Retry from death";
			case TILE_GHOST: return "Your best attempt";
			case TILE_AUTOCP:
				return on ? fmt::format("Every {:g} s", features::autoCheckpointDelay()) : std::string("Off");
			case TILE_STATS: return "Deaths and time";
			case TILE_INDICATOR: return on ? "Dot in the level" : "Hidden";
			case TILE_VIDEOSIZE: {
				int height = renderer::height();
				return fmt::format("{}p{}", height, height == 1440 ? " (2K)" : height == 2160 ? " (4K)" : "");
			}
			case TILE_VIDEOFPS: return fmt::format("{} FPS", renderer::fps());
			case TILE_VIDEOSOUND: return on ? "Song of the level" : "No sound";
			case TILE_RENDER: return renderer::available() ? "Macro to .mp4" : "Android only";
			case TILE_SAVEVIDEO: return "The last one";
			case TILE_EXPORTGDR: return "For other bots";
			case TILE_PATHFINDER: return pathfinder::status();
			case TILE_CLICKSHOW: return "Buttons on screen";
			case TILE_TPS:
				return on ? fmt::format("{} TPS", features::tps()) : std::string("Off, experimental");
			default: return "";
		}
	}

	// redraws every tile; only runs after a tap
	void refreshTiles() {
		for (int i = 0; i < TILE_COUNT; i++) this->refreshTile(i, m_tiles[i]);
		for (auto& [tile, view] : m_favoriteTiles) this->refreshTile(tile, view);
		for (auto& [tile, view] : m_searchTiles) this->refreshTile(tile, view);
	}

	void refreshTile(int tile, TileView& view) {
		if (!view.bg) return;
		bool on = this->tileOn(tile);
		// themes color the frames of the tiles
		ccColor3B accent = themes::accent(m_shownTheme);
		float edge = m_shownTheme == 0 ? (on ? 0.90f : 0.18f) : (on ? 1.f : 0.6f);
		redraw(
			view.bg, view.width, TILE_H, 10.f,
			on ? whiteA(0.30f) : ccc4f(0.f, 0.f, 0.f, 0.26f),
			on ? 0.9f : 0.5f,
			tint(accent, edge)
		);
		view.dot->setVisible(on);
		view.pin->setVisible(m_editing && this->isFavorite(tile));
		view.sub->setString(this->tileText(tile).c_str());
		view.sub->limitLabelWidth(view.width - 18.f, 0.56f, 0.2f);
	}

	// ----- favorites -----

	std::vector<int> favorites() {
		std::vector<int> list;
		std::string saved = Mod::get()->getSavedValue<std::string>("favorites", "");
		int value = -1;
		for (char c : saved + ",") {
			if (c >= '0' && c <= '9') {
				value = (value < 0 ? 0 : value * 10) + (c - '0');
			} else {
				if (value >= 0 && value < TILE_COUNT && m_pinnable[value]) list.push_back(value);
				value = -1;
			}
		}
		return list;
	}

	bool isFavorite(int tile) {
		auto list = this->favorites();
		return std::find(list.begin(), list.end(), tile) != list.end();
	}

	void toggleFavorite(int tile) {
		auto list = this->favorites();
		auto it = std::find(list.begin(), list.end(), tile);
		if (it != list.end()) {
			list.erase(it);
		} else if (static_cast<int>(list.size()) >= FAVORITE_MAX) {
			this->notify("Only 8 tiles fit");
			return;
		} else {
			list.push_back(tile);
		}
		std::string saved;
		for (int value : list) saved += fmt::format("{},", value);
		Mod::get()->setSavedValue<std::string>("favorites", saved);
	}

	void buildFavoritesPage() {
		float middle = LEFT + WIDTH / 2.f;
		m_favoritesEmpty = uiLabel("Press Edit, then tap tiles", 0.7f);
		m_favoritesEmpty->setPosition(ccp(middle, rowY(1)));
		m_pages[PAGE_FAVORITES]->addChild(m_favoritesEmpty, 1);

		this->addButton(
			m_menus[PAGE_FAVORITES], this->roundButton("Edit", 48.f, 26.f, 0.7f), ccp(W - 68.f, H - 23.f),
			menu_selector(CheatMenuPopup::onEditFavorites)
		);
		// shown on every tab while editing
		m_done = this->addButton(
			m_springMenu, this->roundButton("Done", 50.f, 26.f, 0.7f), ccp(W - 122.f, H - 23.f),
			menu_selector(CheatMenuPopup::onDoneFavorites)
		);
		m_done->setVisible(false);
		static_cast<CCMenuItem*>(m_done)->setEnabled(false);
		this->rebuildFavorites();
	}

	void rebuildFavorites() {
		for (auto& [tile, view] : m_favoriteTiles) {
			if (view.button) view.button->removeFromParent();
			if (view.more) view.more->removeFromParent();
		}
		m_favoriteTiles.clear();
		if (!m_favoritesEmpty) return;

		auto list = this->favorites();
		for (int i = 0; i < static_cast<int>(list.size()) && i < FAVORITE_MAX; i++) {
			int tile = list[i];
			auto view = this->makeTile(
				PAGE_FAVORITES, i / 2, i % 2, tile, m_titles[tile].c_str(), m_moreOf[tile], TILE_W
			);
			m_favoriteTiles.push_back({tile, view});
		}
		m_favoritesEmpty->setVisible(list.empty());
		this->refreshTiles();
	}

	// the Macro page has its export button where Done would be
	void showDone() {
		if (!m_done) return;
		bool shown = m_editing && m_page != PAGE_MACRO && m_page != PAGE_RENAME && m_page != PAGE_EXPORT;
		m_done->setVisible(shown);
		static_cast<CCMenuItem*>(m_done)->setEnabled(shown);
	}

	void setEditing(bool on) {
		m_editing = on;
		this->refreshTiles();
	}

	void onEditFavorites(CCObject*) {
		this->setEditing(true);
		this->showPage(PAGE_CHEATS, true);
	}

	void onDoneFavorites(CCObject*) {
		this->setEditing(false);
		this->showPage(PAGE_FAVORITES, true);
	}

	// ----- second practice page and statistics -----

	void buildPractice2Page() {
		this->addTile(PAGE_PRACTICE2, 0, 0, TILE_TRAIL, "Hitbox trail");
		this->addTile(PAGE_PRACTICE2, 0, 1, TILE_GHOST, "Best ghost");
		this->addTile(PAGE_PRACTICE2, 1, 0, TILE_SMARTSTART, "Smart StartPos");
		this->addTile(PAGE_PRACTICE2, 1, 1, TILE_AUTOCP, "Auto checkpoints");
		this->addTile(PAGE_PRACTICE2, 2, 0, TILE_STATS, "Level stats");
		this->addTile(PAGE_PRACTICE2, 2, 1, TILE_PATHFINDER, "Pathfinder");

		// the two pages of the Practice tab
		this->addButton(
			m_menus[PAGE_PRACTICE], this->roundButton("1/2 >", 50.f, 26.f, 0.65f), ccp(W - 68.f, H - 23.f),
			menu_selector(CheatMenuPopup::onMore), PAGE_PRACTICE2
		);
		this->addButton(
			m_menus[PAGE_PRACTICE2], this->roundButton("< 2/2", 50.f, 26.f, 0.65f), ccp(W - 68.f, H - 23.f),
			menu_selector(CheatMenuPopup::onMore), PAGE_PRACTICE
		);
	}

	void buildStatsPage() {
		auto node = m_pages[PAGE_STATS];
		float middle = LEFT + WIDTH / 2.f;

		m_statsName = uiLabel("", 0.8f);
		m_statsName->setPosition(ccp(middle, 208.f));
		node->addChild(m_statsName, 1);

		for (int i = 0; i < 2; i++) {
			m_statsNumbers[i] = uiLabel("", 0.6f);
			m_statsNumbers[i]->setPosition(ccp(middle, 186.f - 18.f * static_cast<float>(i)));
			node->addChild(m_statsNumbers[i], 1);
		}

		auto card = makeRoundedNode(WIDTH, 102.f, 10.f, ccc4f(0.f, 0.f, 0.f, 0.35f), 0.5f, whiteA(0.12f));
		card->setPosition(ccp(LEFT, 48.f));
		node->addChild(card);

		m_statsChart = CCDrawNode::create();
		node->addChild(m_statsChart, 1);

		auto caption = uiLabel("Where you die", 0.55f);
		caption->setPosition(ccp(middle, 140.f));
		node->addChild(caption, 2);
		char const* marks[3] = {"0%", "50%", "100%"};
		for (int i = 0; i < 3; i++) {
			auto mark = uiLabel(marks[i], 0.45f);
			mark->setPosition(ccp(LEFT + 18.f + (WIDTH - 36.f) * static_cast<float>(i) / 2.f, 56.f));
			node->addChild(mark, 2);
		}

		this->addButton(
			m_menus[PAGE_STATS], this->roundButton("Reset", 90.f, 30.f, 0.7f), ccp(middle - 55.f, 26.f),
			menu_selector(CheatMenuPopup::onStatsReset)
		);
		this->addButton(
			m_menus[PAGE_STATS], this->roundButton("Back", 90.f, 30.f, 0.7f), ccp(middle + 55.f, 26.f),
			menu_selector(CheatMenuPopup::onMore), PAGE_PRACTICE2
		);
	}

	void refreshStats() {
		if (!m_statsName) return;
		auto const& stats = features::stats();
		std::string name = features::statsName();
		m_statsName->setString(name.empty() ? "Play a level first" : name.c_str());
		m_statsName->limitLabelWidth(260.f, 0.8f, 0.3f);

		int minutes = static_cast<int>(stats.seconds) / 60;
		m_statsNumbers[0]->setString(
			fmt::format("Deaths {}   Completed {}", stats.deaths, stats.completes).c_str()
		);
		m_statsNumbers[1]->setString(
			fmt::format("Best {:.1f}%   Time {}h {}m", stats.best, minutes / 60, minutes % 60).c_str()
		);

		int most = 1;
		for (int bin : stats.bins) most = std::max(most, bin);
		m_statsChart->clear();
		ccColor3B accent = themes::accent(m_shownTheme);
		float step = (WIDTH - 20.f) / 20.f;
		for (int i = 0; i < 20; i++) {
			float height = 66.f * static_cast<float>(stats.bins[i]) / static_cast<float>(most);
			// an empty place keeps a thin line
			height = std::max(height, 1.5f);
			float x = LEFT + 10.f + step * static_cast<float>(i);
			CCPoint bar[4] = {
				ccp(x + 1.5f, 66.f), ccp(x + step - 1.5f, 66.f),
				ccp(x + step - 1.5f, 66.f + height), ccp(x + 1.5f, 66.f + height)
			};
			m_statsChart->drawPolygon(bar, 4, tint(accent, stats.bins[i] ? 0.95f : 0.3f), 0.f, NO_BORDER);
		}
	}

	void onStatsReset(CCObject*) {
		Ref<CheatMenuPopup> self = this;
		VortexConfirm::ask(
			"Reset statistics?", "The numbers of this level will be erased.", "Keep", "Reset",
			[self]() {
				features::resetStats();
				self->refreshStats();
			}
		);
	}

	// ----- GDR export -----

	void buildExportPage() {
		this->addTile(PAGE_EXPORT, 0, 0, TILE_VIDEOSIZE, "Video size");
		this->addTile(PAGE_EXPORT, 0, 1, TILE_VIDEOFPS, "Video FPS");
		this->addTile(PAGE_EXPORT, 1, 0, TILE_VIDEOSOUND, "Video sound");
		this->addTile(PAGE_EXPORT, 1, 1, TILE_RENDER, "Render video");
		this->addTile(PAGE_EXPORT, 2, 0, TILE_SAVEVIDEO, "Save video");
		this->addTile(PAGE_EXPORT, 2, 1, TILE_EXPORTGDR, "Export GDR");
		this->addButton(
			m_menus[PAGE_EXPORT], this->roundButton("Back", 90.f, 30.f, 0.7f), ccp(LEFT + WIDTH / 2.f, rowY(3)),
			menu_selector(CheatMenuPopup::onMore), PAGE_MACRO
		);
	}

	// closes the menu and the pause screen, then the renderer takes over
	void startRender() {
		std::string error = renderer::request();
		if (!error.empty()) {
			this->notify(error);
			return;
		}
		auto scene = CCDirector::get()->getRunningScene();
		auto pause = scene ? scene->getChildByType<PauseLayer>(0) : nullptr;
		this->onClose(nullptr);
		if (pause) pause->onResume(nullptr);
	}

	void saveVideo() {
		std::string video = renderer::lastVideo();
		if (video.empty()) {
			this->notify("Render a video first");
			return;
		}
		std::string name = std::filesystem::path(video).filename().string();
		async::spawn(
			file::pick(file::PickMode::SaveFile, file::FilePickOptions {
				.defaultPath = asp::fs::Path(name),
				.filters = { file::FilePickOptions::Filter {
					.description = "Video",
					.files = { "*.mp4" },
				}}
			}),
			[video](file::PickResult result) {
				if (result.isErr()) {
					Notification::create("Could not open the file picker", NotificationIcon::Error)->show();
					return;
				}
				auto picked = std::move(result).unwrap();
				if (!picked) return;  // cancelled
				std::error_code ec;
				std::filesystem::copy_file(
					video, std::filesystem::path(picked->string()),
					std::filesystem::copy_options::overwrite_existing, ec
				);
				Notification::create(
					ec ? "Could not save the video" : "Video saved",
					ec ? NotificationIcon::Error : NotificationIcon::Success
				)->show();
			}
		);
	}

	void onExportGdr(CCObject*) {
		if (!macro::hasInputs()) {
			this->notify("Record or load a macro first");
			return;
		}
		async::spawn(
			file::pick(file::PickMode::SaveFile, file::FilePickOptions {
				.defaultPath = asp::fs::Path(macro::exportName()),
				.filters = { file::FilePickOptions::Filter {
					.description = "GDR macro",
					.files = { "*.gdr" },
				}}
			}),
			[](file::PickResult result) {
				if (result.isErr()) {
					Notification::create("Could not open the file picker", NotificationIcon::Error)->show();
					return;
				}
				auto picked = std::move(result).unwrap();
				if (!picked) return;  // cancelled
				Notification::create(macro::exportGdr(picked->string()), NotificationIcon::Info, 3.f)->show();
			}
		);
	}

	void flipOpt(char const* name) {
		setOpt(name, !opt(name));
	}

	void onTile(CCObject* sender) {
		// the finger was held to read about the tile
		if (sender == m_skipTap) {
			m_skipTap = nullptr;
			return;
		}
		int tile = static_cast<CCNode*>(sender)->getTag();
		if (m_editing && m_pinnable[tile]) {
			this->toggleFavorite(tile);
			this->refreshTiles();
			// the list is rebuilt after the tapped button is done
			if (m_page == PAGE_FAVORITES) {
				this->runAction(CCSequence::create(
					CCDelayTime::create(0.f),
					CCCallFunc::create(this, callfunc_selector(CheatMenuPopup::rebuildFavorites)),
					nullptr
				));
			}
			return;
		}
		// these would break a running search
		if (pathfinder::isRunning() && (tile == TILE_NOCLIP || tile == TILE_AUTOCLICK || tile == TILE_TRAJECTORY ||
			tile == TILE_STEPPER || tile == TILE_TPS || tile == TILE_SMARTSTART || tile == TILE_RECORD ||
			tile == TILE_PLAY || tile == TILE_LOAD || tile == TILE_GDR)) {
			this->notify("Stop Pathfinder first");
			return;
		}
		switch (tile) {
			case TILE_NOCLIP: Mod::get()->setSavedValue<bool>("noclip", !isNoclip()); break;
			case TILE_SPEED: {
				// a tap switches between normal speed and the last chosen one
				if (getSpeed() != 1.f) {
					Mod::get()->setSavedValue<float>("speed-last", getSpeed());
					applySpeed(1.f);
				} else {
					applySpeed(Mod::get()->getSavedValue<float>("speed-last", 0.5f));
				}
				this->refreshSpeedInput();
				break;
			}
			case TILE_AUTOCLICK: this->flipOpt("autoclick"); break;
			case TILE_RESPAWN: this->flipOpt("quick-respawn"); break;
			case TILE_EXIT: this->flipOpt("confirm-exit"); break;
			case TILE_LAYOUT: this->flipOpt("layout"); break;
			case TILE_HITBOXES: this->flipOpt("hitboxes"); break;
			case TILE_WAVE: Mod::get()->setSavedValue<int>("wave-mode", (waveMode() + 1) % WAVE_COUNT); break;
			case TILE_ATTEMPTS: this->flipOpt("hide-attempts"); break;
			case TILE_MARKERS: this->flipOpt("no-markers"); break;
			case TILE_TESTMODE: this->flipOpt("hide-testmode"); break;
			case TILE_FPS: this->flipOpt("fps"); break;
			case TILE_TRAJECTORY: this->flipOpt("trajectory"); break;
			case TILE_RAINBOW: this->flipOpt("rainbow"); break;
			case TILE_DEATH: this->flipOpt("no-death"); break;
			case TILE_PARTICLES: this->flipOpt("no-particles"); break;
			case TILE_EFFECTS: this->flipOpt("no-effects"); break;
			case TILE_SHAKE: this->flipOpt("no-shake"); break;
			case TILE_PULSE: this->flipOpt("no-pulse"); break;
			case TILE_ACCURACY: this->flipOpt("accuracy"); break;
			case TILE_MUSIC: this->flipOpt("music-speed"); break;
			case TILE_STARTPOS: this->flipOpt("startpos"); break;
			case TILE_PERCENT: this->flipOpt("exact-percent"); break;
			case TILE_CPSCOUNT: this->flipOpt("cps"); break;
			case TILE_LINE: {
				int length = std::clamp(Mod::get()->getSavedValue<int>("traj-len", 1), 0, 2);
				Mod::get()->setSavedValue<int>("traj-len", (length + 1) % 3);
				break;
			}
			case TILE_STEPPER: this->flipOpt("frame-step"); break;
			case TILE_RECORD: macro::setRecording(!macro::isRecording()); break;
			case TILE_PLAY:
				if (!macro::setPlaying(!macro::isPlaying())) this->notify("Record or load a macro first");
				break;
			case TILE_SAVE:
				this->notify(macro::save());
				m_macros = macro::list();
				this->refreshMacroName();
				break;
			case TILE_GDR: this->importGdr(); break;
			case TILE_LOAD:
				if (!m_macros.empty()) this->notify(macro::load(m_macros[m_macroIndex]));
				break;
			case TILE_ANIMATION:
				Mod::get()->setSavedValue<bool>("ui-anim", !isAnimated());
				this->applyBackground();
				break;
			case TILE_THEME: this->openThemes(); break;
			case TILE_CLICKBOT: this->flipOpt("clickbot"); break;
			case TILE_TRAIL: this->flipOpt("hit-trail"); break;
			case TILE_SMARTSTART: this->flipOpt("smart-start"); break;
			case TILE_GHOST: this->flipOpt("ghost"); break;
			case TILE_AUTOCP: features::cycleAutoCheckpoint(); break;
			case TILE_STATS: this->showPage(PAGE_STATS, true); break;
			case TILE_CLICKSHOW: this->flipOpt("clicks-show"); break;
			case TILE_TPS: features::cycleTps(); break;
			case TILE_INDICATOR: this->flipOpt("indicator-off"); break;
			case TILE_VIDEOSIZE: renderer::cycleHeight(); break;
			case TILE_VIDEOFPS: renderer::cycleFps(); break;
			case TILE_VIDEOSOUND: renderer::toggleSound(); break;
			case TILE_RENDER: this->startRender(); return;
			case TILE_SAVEVIDEO: this->saveVideo(); break;
			case TILE_EXPORTGDR: this->onExportGdr(nullptr); break;
			case TILE_PATHFINDER:
				if (pathfinder::isRunning()) {
					this->notify(pathfinder::stop());
				} else if (isNoclip() || opt("autoclick") || opt("trajectory") || opt("frame-step") || opt("smart-start") || features::tps() > 240) {
					this->notify("Turn off noclip, autoclick, trajectory, stepper, Smart StartPos and TPS bypass");
				} else {
					this->notify(pathfinder::start());
				}
				break;
			default: break;
		}
		this->refreshTiles();
		if (m_page == PAGE_MACRO) this->refreshStatus();
	}

	void onMore(CCObject* sender) {
		this->showPage(static_cast<CCNode*>(sender)->getTag(), true);
	}

	void notify(std::string const& text) {
		Notification::create(text, NotificationIcon::Info)->show();
	}

	// ----- pages -----

	void buildCheatsPage() {
		this->addTile(PAGE_CHEATS, 0, 0, TILE_NOCLIP, "Noclip");
		this->addTile(PAGE_CHEATS, 0, 1, TILE_SPEED, "Speed", PAGE_SPEED);
		this->addTile(PAGE_CHEATS, 1, 0, TILE_AUTOCLICK, "Autoclick", PAGE_CPS);
		this->addTile(PAGE_CHEATS, 1, 1, TILE_ACCURACY, "Noclip accuracy");
		this->addTile(PAGE_CHEATS, 2, 0, TILE_MUSIC, "Music speed");
		this->addTile(PAGE_CHEATS, 2, 1, TILE_CLICKBOT, "Clickbot", PAGE_CLICKS);
		this->addTile(PAGE_CHEATS, 3, 0, TILE_TPS, "TPS bypass");
		this->addTile(PAGE_CHEATS, 3, 1, TILE_INDICATOR, "Cheat indicator");
	}

	void buildVisualPage() {
		this->addTile(PAGE_VISUAL, 0, 0, TILE_LAYOUT, "Layout mode");
		this->addTile(PAGE_VISUAL, 0, 1, TILE_RAINBOW, "Rainbow icon");
		this->addTile(PAGE_VISUAL, 1, 0, TILE_WAVE, "Wave trail");
		this->addTile(PAGE_VISUAL, 1, 1, TILE_DEATH, "No death effect");
		this->addTile(PAGE_VISUAL, 2, 0, TILE_PARTICLES, "No particles");
		this->addTile(PAGE_VISUAL, 2, 1, TILE_EFFECTS, "No effects");
		this->addTile(PAGE_VISUAL, 3, 0, TILE_SHAKE, "No shake");
		this->addTile(PAGE_VISUAL, 3, 1, TILE_PULSE, "No pulse");
	}

	void buildPracticePage() {
		this->addTile(PAGE_PRACTICE, 0, 0, TILE_STEPPER, "Frame stepper");
		this->addTile(PAGE_PRACTICE, 0, 1, TILE_HITBOXES, "Hitboxes");
		this->addTile(PAGE_PRACTICE, 1, 0, TILE_TRAJECTORY, "Trajectory");
		this->addTile(PAGE_PRACTICE, 1, 1, TILE_LINE, "Line length");
		this->addTile(PAGE_PRACTICE, 2, 0, TILE_RESPAWN, "Quick respawn");
		this->addTile(PAGE_PRACTICE, 2, 1, TILE_STARTPOS, "StartPos switch");
	}

	void buildInterfacePage() {
		this->addTile(PAGE_INTERFACE, 0, 0, TILE_ATTEMPTS, "Hide attempts");
		this->addTile(PAGE_INTERFACE, 0, 1, TILE_TESTMODE, "Hide testmode");
		this->addTile(PAGE_INTERFACE, 1, 0, TILE_MARKERS, "No death markers");
		this->addTile(PAGE_INTERFACE, 1, 1, TILE_FPS, "FPS counter");
		this->addTile(PAGE_INTERFACE, 2, 0, TILE_EXIT, "Confirm exit");
		this->addTile(PAGE_INTERFACE, 2, 1, TILE_PERCENT, "Exact percent");
		this->addTile(PAGE_INTERFACE, 3, 0, TILE_CPSCOUNT, "CPS counter");
		this->addTile(PAGE_INTERFACE, 3, 1, TILE_CLICKSHOW, "Click display");
	}

	void buildMacroPage() {
		this->addButton(
			m_menus[PAGE_MACRO], this->roundButton("Export >", 72.f, 26.f, 0.65f), ccp(W - 80.f, H - 23.f),
			menu_selector(CheatMenuPopup::onMore), PAGE_EXPORT
		);
		this->addTile(PAGE_MACRO, 0, 0, TILE_RECORD, "Record");
		this->addTile(PAGE_MACRO, 0, 1, TILE_PLAY, "Play");
		this->addTile(PAGE_MACRO, 1, 0, TILE_SAVE, "Save");
		this->addTile(PAGE_MACRO, 1, 1, TILE_GDR, "Import GDR");
		this->addTile(PAGE_MACRO, 3, 0, TILE_LOAD, "Load");
		this->addButton(
			m_menus[PAGE_MACRO], this->roundButton("Rename", 72.f, TILE_H, 0.66f),
			ccp(colX(1) - 37.f, rowY(3)), menu_selector(CheatMenuPopup::onRenameOpen)
		);
		this->addButton(
			m_menus[PAGE_MACRO], this->roundButton("Delete", 72.f, TILE_H, 0.66f),
			ccp(colX(1) + 37.f, rowY(3)), menu_selector(CheatMenuPopup::onDelete)
		);

		// the list of saved macros
		auto bar = makeRoundedNode(WIDTH, TILE_H, 10.f, ccc4f(0.f, 0.f, 0.f, 0.35f), 0.5f, whiteA(0.12f));
		bar->setPosition(ccp(LEFT, rowY(2) - TILE_H / 2.f));
		m_pages[PAGE_MACRO]->addChild(bar);

		m_macroName = uiLabel("", 0.72f);
		m_macroName->setPosition(ccp(LEFT + WIDTH / 2.f, rowY(2)));
		m_pages[PAGE_MACRO]->addChild(m_macroName, 1);

		this->addButton(
			m_menus[PAGE_MACRO], this->roundButton("<", 36.f, 36.f, 0.9f), ccp(LEFT + 26.f, rowY(2)),
			menu_selector(CheatMenuPopup::onMacroPrev)
		);
		this->addButton(
			m_menus[PAGE_MACRO], this->roundButton(">", 36.f, 36.f, 0.9f), ccp(LEFT + WIDTH - 26.f, rowY(2)),
			menu_selector(CheatMenuPopup::onMacroNext)
		);
		this->refreshMacroName();
	}

	void refreshMacroName() {
		int count = static_cast<int>(m_macros.size());
		if (count == 0) {
			m_macroName->setString("No saved macros");
		} else {
			m_macroIndex = (m_macroIndex % count + count) % count;
			m_macroName->setString(
				fmt::format("{}/{}  {}", m_macroIndex + 1, count, m_macros[m_macroIndex]).c_str()
			);
		}
		m_macroName->limitLabelWidth(190.f, 0.72f, 0.2f);
	}

	void onMacroPrev(CCObject*) {
		m_macroIndex--;
		this->refreshMacroName();
	}

	void onMacroNext(CCObject*) {
		m_macroIndex++;
		this->refreshMacroName();
	}

	// ----- rename and delete -----

	void buildRenamePage() {
		float middle = LEFT + WIDTH / 2.f;
		auto card = makeRoundedNode(WIDTH, 80.f, 12.f, ccc4f(0.f, 0.f, 0.f, 0.35f), 0.5f, whiteA(0.12f));
		card->setPosition(ccp(LEFT, 130.f));
		m_pages[PAGE_RENAME]->addChild(card);

		m_nameInput = TextInput::create(300.f, "New name", "ui.fnt"_spr);
		m_nameInput->setFilter("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_");
		m_nameInput->setMaxCharCount(30);
		m_nameInput->setScale(0.85f);
		m_nameInput->setPosition(ccp(middle, 170.f));
		m_pages[PAGE_RENAME]->addChild(m_nameInput, 3);

		this->addButton(
			m_menus[PAGE_RENAME], this->roundButton("Back", 100.f, 34.f, 0.75f), ccp(middle - 58.f, 90.f),
			menu_selector(CheatMenuPopup::onRenameBack)
		);
		this->addButton(
			m_menus[PAGE_RENAME], this->roundButton("Save", 100.f, 34.f, 0.75f), ccp(middle + 58.f, 90.f),
			menu_selector(CheatMenuPopup::onRenameSave)
		);
	}

	void onRenameOpen(CCObject*) {
		if (m_macros.empty()) {
			this->notify("No saved macros");
			return;
		}
		m_nameInput->setString(m_macros[m_macroIndex]);
		this->showPage(PAGE_RENAME, true);
	}

	void onRenameBack(CCObject*) {
		this->showPage(PAGE_MACRO, true);
	}

	void onRenameSave(CCObject*) {
		if (m_macros.empty()) return;
		std::string typed = m_nameInput->getString();
		this->notify(macro::rename(m_macros[m_macroIndex], typed));
		m_macros = macro::list();
		// keep the renamed macro on screen
		auto found = std::find(m_macros.begin(), m_macros.end(), typed);
		if (found != m_macros.end()) m_macroIndex = static_cast<int>(found - m_macros.begin());
		this->refreshMacroName();
		this->showPage(PAGE_MACRO, true);
	}

	void onDelete(CCObject*) {
		if (m_macros.empty()) {
			this->notify("No saved macros");
			return;
		}
		std::string name = m_macros[m_macroIndex];
		Ref<CheatMenuPopup> self = this;
		VortexConfirm::ask(
			"Delete macro?", fmt::format("Delete {}.vrtx? This cannot be undone.", name), "Keep", "Delete",
			[self, name]() {
				self->notify(macro::remove(name));
				self->m_macros = macro::list();
				self->refreshMacroName();
			}
		);
	}

	// pick a GDR file and convert it to .vrtx
	void importGdr() {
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
				self->refreshTiles();
			}
		);
	}

	// a minus button, the value in the middle and a plus button
	void addStepper(int page, SEL_MenuHandler minus, SEL_MenuHandler plus) {
		float middle = LEFT + WIDTH / 2.f;
		auto card = makeRoundedNode(WIDTH, 80.f, 12.f, ccc4f(0.f, 0.f, 0.f, 0.35f), 0.5f, whiteA(0.12f));
		card->setPosition(ccp(LEFT, 130.f));
		m_pages[page]->addChild(card);

		this->addButton(m_menus[page], this->roundButton("-", 48.f, 48.f, 1.2f), ccp(middle - 100.f, 170.f), minus);
		this->addButton(m_menus[page], this->roundButton("+", 48.f, 48.f, 1.2f), ccp(middle + 100.f, 170.f), plus);
		this->addButton(
			m_menus[page], this->roundButton("Back", 100.f, 34.f, 0.75f), ccp(middle, 90.f),
			menu_selector(CheatMenuPopup::onBack)
		);
	}

	void buildSpeedPage() {
		this->addStepper(
			PAGE_SPEED, menu_selector(CheatMenuPopup::onSpeedDown), menu_selector(CheatMenuPopup::onSpeedUp)
		);

		m_speedInput = TextInput::create(150.f, "1", "ui.fnt"_spr);
		m_speedInput->setFilter("0123456789.,");
		m_speedInput->setMaxCharCount(5);
		m_speedInput->setScale(0.8f);
		m_speedInput->setCallback([this](std::string const& text) {
			std::string value = text;
			std::replace(value.begin(), value.end(), ',', '.');
			float speed = std::strtof(value.c_str(), nullptr);
			// ignore unfinished input such as "0."
			if (speed > 0.f) applySpeed(speed);
			this->refreshTiles();
		});
		m_speedInput->setPosition(ccp(LEFT + WIDTH / 2.f, 170.f));
		m_pages[PAGE_SPEED]->addChild(m_speedInput, 3);
		this->refreshSpeedInput();
	}

	void refreshSpeedInput() {
		if (m_speedInput) m_speedInput->setString(fmt::format("{:g}", getSpeed()));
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
		this->refreshTiles();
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
		this->refreshTiles();
	}

	void buildCpsPage() {
		this->addStepper(
			PAGE_CPS, menu_selector(CheatMenuPopup::onCpsDown), menu_selector(CheatMenuPopup::onCpsUp)
		);
		m_cpsLabel = uiLabel("", 1.6f);
		m_cpsLabel->setPosition(ccp(LEFT + WIDTH / 2.f, 170.f));
		m_pages[PAGE_CPS]->addChild(m_cpsLabel, 1);
		this->changeCps(0);
	}

	void changeCps(int step) {
		int i = std::clamp(cpsIndex() + step, 0, CPS_COUNT - 1);
		Mod::get()->setSavedValue<int>("cps-idx", i);
		m_cpsLabel->setString(fmt::format("{}", CPS_VALUES[i]).c_str());
	}

	void onCpsDown(CCObject*) {
		this->changeCps(-1);
		this->refreshTiles();
	}

	void onCpsUp(CCObject*) {
		this->changeCps(1);
		this->refreshTiles();
	}

	// ----- settings -----

	static float swatchX(int i) {
		return LEFT + 24.f + 27.8f * static_cast<float>(i);
	}

	void buildSettingsPage() {
		auto node = m_pages[PAGE_SETTINGS];
		char const* names[2] = {"Color 1 (Custom)", "Color 2 (Custom)"};

		for (int k = 0; k < 2; k++) {
			float y = rowY(k);
			auto card = makeRoundedNode(WIDTH, TILE_H, 10.f, ccc4f(0.f, 0.f, 0.f, 0.35f), 0.5f, whiteA(0.12f));
			card->setPosition(ccp(LEFT, y - TILE_H / 2.f));
			node->addChild(card);

			auto name = uiLabel(names[k], 0.66f);
			name->setAnchorPoint(ccp(0.f, 0.5f));
			name->setPosition(ccp(LEFT + 11.f, y + 13.f));
			node->addChild(name, 1);

			m_markers[k] = makeRoundedNode(
				24.f, 24.f, 8.f, ccc4f(0.f, 0.f, 0.f, 0.f), 1.2f, ccc4f(1.f, 1.f, 1.f, 1.f)
			);
			node->addChild(m_markers[k], 3);

			for (int i = 0; i < PALETTE_COUNT; i++) {
				auto swatch = boxNode(18.f, 18.f);
				swatch->addChild(makeRoundedNode(18.f, 18.f, 6.f, tint(PALETTE[i], 1.f), 0.f, NO_BORDER));
				this->addButton(
					m_menus[PAGE_SETTINGS], swatch, ccp(swatchX(i), y - 8.f),
					k == 0 ? menu_selector(CheatMenuPopup::onPickColor1)
					       : menu_selector(CheatMenuPopup::onPickColor2),
					i, 1.2f
				);
			}
		}

		this->addTile(PAGE_SETTINGS, 2, 0, TILE_ANIMATION, "Animation");
		this->addTile(PAGE_SETTINGS, 2, 1, TILE_THEME, "Theme");

		auto hint = uiLabel("Drag the bubble to move it", 0.56f);
		hint->setOpacity(180);
		hint->setPosition(ccp(LEFT + WIDTH / 2.f, rowY(3)));
		node->addChild(hint);
	}

	void refreshMarkers() {
		for (int k = 0; k < 2; k++) {
			m_markers[k]->setPosition(ccp(swatchX(colorIndex(k + 1)) - 12.f, rowY(k) - 8.f - 12.f));
		}
	}

	void pickColor(int slot, CCObject* sender) {
		Mod::get()->setSavedValue<int>(slot == 1 ? "ui-c1" : "ui-c2", static_cast<CCNode*>(sender)->getTag());
		this->refreshMarkers();
		// the two colors are the Custom theme
		themes::save(0);
		m_shownTheme = 0;
		this->applyColors();
		this->refreshTiles();
	}

	void onPickColor1(CCObject* sender) {
		this->pickColor(1, sender);
	}

	void onPickColor2(CCObject* sender) {
		this->pickColor(2, sender);
	}

	// ----- clickbot -----

	void buildClicksPage() {
		auto node = m_pages[PAGE_CLICKS];
		float middle = LEFT + WIDTH / 2.f;

		for (int row = 0; row < 2; row++) {
			auto card = makeRoundedNode(WIDTH, 52.f, 12.f, ccc4f(0.f, 0.f, 0.f, 0.35f), 0.5f, whiteA(0.12f));
			card->setPosition(ccp(LEFT, rowY(row) - 26.f));
			node->addChild(card);
		}

		m_packLabel = uiLabel("", 0.85f);
		m_packLabel->setPosition(ccp(middle, rowY(0)));
		node->addChild(m_packLabel, 1);

		m_volumeLabel = uiLabel("", 0.75f);
		m_volumeLabel->setPosition(ccp(middle, rowY(1)));
		node->addChild(m_volumeLabel, 1);

		auto menu = m_menus[PAGE_CLICKS];
		this->addButton(menu, this->roundButton("<", 36.f, 36.f, 0.9f), ccp(LEFT + 26.f, rowY(0)),
			menu_selector(CheatMenuPopup::onPackPrev));
		this->addButton(menu, this->roundButton(">", 36.f, 36.f, 0.9f), ccp(LEFT + WIDTH - 26.f, rowY(0)),
			menu_selector(CheatMenuPopup::onPackNext));
		this->addButton(menu, this->roundButton("-", 36.f, 36.f, 0.9f), ccp(LEFT + 26.f, rowY(1)),
			menu_selector(CheatMenuPopup::onVolumeDown));
		this->addButton(menu, this->roundButton("+", 36.f, 36.f, 0.9f), ccp(LEFT + WIDTH - 26.f, rowY(1)),
			menu_selector(CheatMenuPopup::onVolumeUp));
		this->addButton(menu, this->roundButton("Listen", 130.f, 40.f, 0.8f), ccp(middle, rowY(2)),
			menu_selector(CheatMenuPopup::onListen));
		this->addButton(menu, this->roundButton("Back", 100.f, 34.f, 0.75f), ccp(middle, rowY(3)),
			menu_selector(CheatMenuPopup::onBack));
		this->refreshClicks();
	}

	void refreshClicks() {
		m_packLabel->setString(clickbot::packName(clickbot::pack()));
		m_packLabel->limitLabelWidth(200.f, 0.85f, 0.3f);
		m_volumeLabel->setString(fmt::format("Volume {}", clickbot::volume()).c_str());
		this->refreshTiles();
	}

	// a press now and the release a moment later, like a real key
	void onListen(CCObject*) {
		clickbot::test(true);
		this->runAction(CCSequence::create(
			CCDelayTime::create(0.11f),
			CCCallFunc::create(this, callfunc_selector(CheatMenuPopup::listenRelease)),
			nullptr
		));
	}

	void listenRelease() {
		clickbot::test(false);
	}

	void onPackPrev(CCObject*) {
		clickbot::setPack(clickbot::pack() - 1);
		this->refreshClicks();
		this->onListen(nullptr);
	}

	void onPackNext(CCObject*) {
		clickbot::setPack(clickbot::pack() + 1);
		this->refreshClicks();
		this->onListen(nullptr);
	}

	void onVolumeDown(CCObject*) {
		clickbot::setVolume(clickbot::volume() - 1);
		this->refreshClicks();
		this->onListen(nullptr);
	}

	void onVolumeUp(CCObject*) {
		clickbot::setVolume(clickbot::volume() + 1);
		this->refreshClicks();
		this->onListen(nullptr);
	}

	// ----- theme picker -----

	static constexpr float PREVIEW = 0.48f;  // size of the card compared to the window

	void buildThemesPage() {
		auto node = m_pages[PAGE_THEMES];
		float middle = LEFT + WIDTH / 2.f;
		CCPoint corner = ccp(middle - W * PREVIEW / 2.f, 118.f - H * PREVIEW / 2.f);

		m_preview = themes::View::create(W, H);
		m_preview->setScale(PREVIEW);
		m_preview->setAnchorPoint(ccp(0.f, 0.f));
		m_preview->setPosition(corner);
		node->addChild(m_preview, 0);

		auto front = m_preview->front();
		front->setScale(PREVIEW);
		front->setAnchorPoint(ccp(0.f, 0.f));
		front->setPosition(corner);
		front->setVisible(false);
		node->addChild(front, 1);

		m_themeName = uiLabel("", 0.85f);
		m_themeName->setPosition(ccp(middle, 209.f));
		node->addChild(m_themeName, 3);

		this->addButton(
			m_menus[PAGE_THEMES], this->roundButton("<", 28.f, 60.f, 0.9f), ccp(LEFT + 14.f, 118.f),
			menu_selector(CheatMenuPopup::onThemePrev)
		);
		this->addButton(
			m_menus[PAGE_THEMES], this->roundButton(">", 28.f, 60.f, 0.9f), ccp(LEFT + WIDTH - 14.f, 118.f),
			menu_selector(CheatMenuPopup::onThemeNext)
		);
		this->addButton(
			m_menus[PAGE_THEMES], this->roundButton("Back", 100.f, 30.f, 0.75f), ccp(middle - 58.f, 24.f),
			menu_selector(CheatMenuPopup::onThemeBack)
		);
		this->addButton(
			m_menus[PAGE_THEMES], this->roundButton("Apply", 100.f, 30.f, 0.75f), ccp(middle + 58.f, 24.f),
			menu_selector(CheatMenuPopup::onThemeApply)
		);
	}

	void openThemes() {
		m_shownTheme = themes::current();
		this->showPage(PAGE_THEMES, true);
		this->showTheme(0);
	}

	// the card and the whole menu show the theme at once
	void showTheme(int step) {
		int count = themes::count();
		m_shownTheme = (m_shownTheme + step + count) % count;
		m_preview->show(m_shownTheme, PALETTE[colorIndex(1)], PALETTE[colorIndex(2)], isAnimated());
		m_themeName->setString(themes::name(m_shownTheme));
		m_hint->setString(fmt::format(
			"{} of {}{}", m_shownTheme + 1, count, m_shownTheme == themes::current() ? ", in use" : ""
		).c_str());
		this->applyColors();
		// flipping to a theme shows its effect too
		if (step != 0) m_background->open();
		this->refreshTiles();
	}

	void onThemePrev(CCObject*) {
		this->showTheme(-1);
	}

	void onThemeNext(CCObject*) {
		this->showTheme(1);
	}

	void onThemeBack(CCObject*) {
		this->showPage(PAGE_SETTINGS, true);
	}

	void onThemeApply(CCObject*) {
		themes::save(m_shownTheme);
		this->showPage(PAGE_SETTINGS, true);
		this->refreshTiles();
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
	VortexBadge* m_bubble = nullptr;
	float m_baseScale = 1.f;
	CCPoint m_touchStart = ccp(0, 0);
	CCPoint m_grabOffset = ccp(0, 0);
	bool m_moved = false;

	bool init() override {
		if (!CCLayer::init()) return false;

		m_bubble = VortexBadge::create(19.f);
		if (!m_bubble) return false;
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

// The key from the mod settings opens and closes the menu.
static void toggleMenu() {
	auto scene = CCDirector::get()->getRunningScene();
	if (!scene || typeinfo_cast<CCTransitionScene*>(scene)) return;
	if (auto open = scene->getChildByID("vortex-popup"_spr)) {
		static_cast<CheatMenuPopup*>(open)->closeMenu();
		return;
	}
	auto level = PlayLayer::get();
	if (level && !level->m_isPaused && !level->m_hasCompletedLevel) level->pauseGame(false);
	CheatMenuPopup::create()->show();
}

$execute {
	listenForKeybindSettingPresses("open-menu", [](Keybind const&, bool down, bool repeat, double) {
		if (down && !repeat) toggleMenu();
	});
}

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
		// noclip accuracy
		bool hit = false;     // something deadly was touched in this frame
		bool wasHit = false;
		int frames = 0;
		int badFrames = 0;
		int deaths = 0;
		CCLabelBMFont* accuracy = nullptr;
		bool cheated = false;  // a cheat was on at any moment of this attempt
		CCDrawNode* indicator = nullptr;
		int indicatorColor = -1;
	};

	void destroyPlayer(PlayerObject* player, GameObject* object) {
		if (object != m_anticheatSpike && isNoclip()) m_fields->hit = true;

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
		// a level passed by the search is never saved, whatever the safe mode setting says
		if (pathfinder::isRunning()) {
			pathfinder::onLevelComplete();
			this->resetLevel();
			return;
		}
		macro::onLevelComplete();
		bool safe = Mod::get()->getSettingValue<bool>("safe-mode");
		if (safe && (anyCheatActive() || m_fields->cheated)) {
			// the renderer restarts the level when the video is done
			if (renderer::holdCompletion()) return;
			Notification::create(
				"Cheats active: completion not saved",
				NotificationIcon::Warning
			)->show();
			this->resetLevel();
			return;
		}
		renderer::holdCompletion();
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

	void updateIndicator() {
		if (!m_isPaused && anyCheatActive()) m_fields->cheated = true;
		if (!m_uiLayer) return;

		auto& dot = m_fields->indicator;
		if (!dot) {
			dot = CCDrawNode::create();
			auto winSize = CCDirector::get()->getWinSize();
			dot->setPosition(ccp(9.f, winSize.height - 9.f));
			m_uiLayer->addChild(dot, 100);
		}
		dot->setVisible(!opt("indicator-off"));

		int red = m_fields->cheated ? 1 : 0;
		if (red == m_fields->indicatorColor) return;
		m_fields->indicatorColor = red;
		dot->clear();
		dot->drawDot(ccp(0.f, 0.f), 5.f, ccc4f(0.f, 0.f, 0.f, 0.6f));
		dot->drawDot(ccp(0.f, 0.f), 3.5f, red ? ccc4f(1.f, 0.25f, 0.25f, 1.f) : ccc4f(0.3f, 0.95f, 0.4f, 1.f));
	}

	void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);
		this->updateIndicator();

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

		this->updateAccuracy();
	}

	void updateAccuracy() {
		bool on = isNoclip() && opt("accuracy");
		bool running = !stepper::isFrozen() && !m_hasCompletedLevel && !m_isPaused &&
			m_player1 && !m_player1->m_isDead;

		if (running) {
			m_fields->frames++;
			if (m_fields->hit) {
				m_fields->badFrames++;
				// touching for several frames in a row is one death
				if (!m_fields->wasHit) m_fields->deaths++;
			}
			m_fields->wasHit = m_fields->hit;
			m_fields->hit = false;
		}

		if (on && !m_fields->accuracy && m_uiLayer) {
			auto label = CCLabelBMFont::create("", "chatFont.fnt");
			label->setScale(0.55f);
			label->setAnchorPoint(ccp(0.f, 1.f));
			label->setPosition(ccp(6.f, CCDirector::get()->getWinSize().height - 4.f));
			m_uiLayer->addChild(label, 100);
			m_fields->accuracy = label;
		}
		if (!m_fields->accuracy) return;

		m_fields->accuracy->setVisible(on);
		if (!on) return;

		float clean = m_fields->frames > 0
			? 100.f * (1.f - static_cast<float>(m_fields->badFrames) / static_cast<float>(m_fields->frames))
			: 100.f;
		auto text = fmt::format("Acc {:.2f}%  |  Deaths {}", clean, m_fields->deaths);
		if (text != m_fields->accuracy->getString()) m_fields->accuracy->setString(text.c_str());
		// red while something is being touched
		m_fields->accuracy->setColor(m_fields->wasHit ? ccColor3B{255, 90, 90} : ccColor3B{255, 255, 255});
	}

	void resetLevel() {
		m_fields->hit = false;
		m_fields->wasHit = false;
		m_fields->frames = 0;
		m_fields->badFrames = 0;
		m_fields->deaths = 0;
		// a platformer checkpoint continues the same run
		if (!m_isPlatformer || !m_checkpointArray || m_checkpointArray->count() == 0) {
			m_fields->cheated = false;
		}
		PlayLayer::resetLevel();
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

		auto btn = CCMenuItemSpriteExtra::create(
			VortexBadge::create(18.f), this, menu_selector(VortexPauseLayer::onVortex)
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
		VortexConfirm::ask(
			"Quit level?", "Do you really want to leave this level?", "Stay", "Quit",
			[self, sender]() {
				self->m_fields->confirmed = true;
				self->onQuit(sender);
			}
		);
	}
};
