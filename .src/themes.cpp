#include "themes.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;

namespace {

    constexpr float PI2 = 6.28318531f;
    constexpr float RADIUS = 16.f;  // corners of the window

    enum class Fx {
        None, Stars, Galaxy, Aurora, Sunset, Sakura, Ocean, Snow, Cyber, Matrix, Lava, Forest,
        Rain, Synth, Thunder, Gold, Ice, BloodMoon, Candy, Void, Rainbow,
        Christmas, Eclipse, Gingerbread, Crystal
    };

    struct Theme {
        char const* name;
        ccColor3B c1;      // top left
        ccColor3B c2;      // bottom right
        ccColor3B accent;  // tile frames
        Fx fx;
        GLubyte dim;       // extra darkening, so white text stays readable
    };

    const Theme THEMES[] = {
        {"Custom",       {139, 92, 246},  {34, 211, 238},  {255, 255, 255}, Fx::None,        38},
        {"Starry Night", {26, 20, 70},    {76, 47, 143},   {196, 181, 253}, Fx::Stars,       0},
        {"Galaxy",       {59, 7, 100},    {160, 32, 180},  {240, 171, 252}, Fx::Galaxy,      20},
        {"Aurora",       {6, 62, 60},     {60, 25, 120},   {110, 231, 183}, Fx::Aurora,      0},
        {"Sunset",       {249, 115, 22},  {124, 58, 237},  {253, 224, 71},  Fx::Sunset,      50},
        {"Sakura",       {236, 130, 188}, {150, 20, 80},   {251, 207, 232}, Fx::Sakura,      36},
        {"Ocean",        {3, 105, 161},   {4, 47, 46},     {125, 211, 252}, Fx::Ocean,       0},
        {"Snowfall",     {96, 150, 230},  {30, 58, 138},   {224, 242, 254}, Fx::Snow,        30},
        {"Cyberpunk",    {190, 30, 110},  {8, 110, 150},   {103, 232, 249}, Fx::Cyber,       30},
        {"Matrix",       {2, 44, 22},     {0, 0, 0},       {74, 222, 128},  Fx::Matrix,      0},
        {"Lava",         {200, 36, 36},   {60, 8, 8},      {253, 186, 116}, Fx::Lava,        10},
        {"Forest",       {20, 83, 45},    {5, 46, 22},     {190, 242, 100}, Fx::Forest,      0},
        {"Neon Rain",    {30, 27, 75},    {14, 100, 125},  {103, 232, 249}, Fx::Rain,        0},
        {"Synthwave",    {74, 4, 78},     {30, 27, 75},    {232, 121, 249}, Fx::Synth,       0},
        {"Thunder",      {51, 65, 85},    {15, 23, 42},    {186, 230, 253}, Fx::Thunder,     0},
        {"Gold",         {161, 98, 7},    {28, 20, 0},     {253, 224, 71},  Fx::Gold,        0},
        {"Ice",          {110, 200, 225}, {14, 100, 130},  {207, 250, 254}, Fx::Ice,         55},
        {"Blood Moon",   {28, 5, 7},      {127, 29, 29},   {252, 165, 165}, Fx::BloodMoon,   0},
        {"Candy",        {230, 100, 170}, {40, 150, 215},  {253, 224, 71},  Fx::Candy,       48},
        {"Void",         {17, 17, 20},    {0, 0, 0},       {140, 140, 155}, Fx::Void,        0},
        {"Rainbow",      {239, 68, 68},   {139, 92, 246},  {255, 255, 255}, Fx::Rainbow,     60},
        {"Christmas",    {36, 122, 62},   {20, 66, 36},    {242, 80, 84},   Fx::Christmas,   0},
        {"Eclipse",      {42, 30, 92},    {13, 9, 40},     {250, 196, 60},  Fx::Eclipse,     0},
        {"Gingerbread",  {138, 58, 30},   {72, 26, 14},    {255, 236, 228}, Fx::Gingerbread, 0},
        {"Crystal",      {132, 130, 240}, {62, 56, 160},   {224, 222, 255}, Fx::Crystal,     30}
    };
    constexpr int THEME_COUNT = static_cast<int>(sizeof(THEMES) / sizeof(THEMES[0]));

    Theme const& theme(int index) {
        return THEMES[index >= 0 && index < THEME_COUNT ? index : 0];
    }

    // draw nodes want colors already multiplied by their alpha
    ccColor4F rgba(int r, int g, int b, float a = 1.f) {
        a = std::clamp(a, 0.f, 1.f);
        return ccc4f(r / 255.f * a, g / 255.f * a, b / 255.f * a, a);
    }

    // a fixed "random" number from 0 to 1 for particle i
    float rnd(int i, int salt) {
        float v = std::sin(static_cast<float>(i) * 12.9898f + static_cast<float>(salt) * 78.233f) * 43758.5453f;
        return v - std::floor(v);
    }

    // keeps a moving value inside 0..size
    float wrap(float v, float size) {
        float r = std::fmod(v, size);
        return r < 0.f ? r + size : r;
    }

    // ----- shapes -----

    void polygon(CCDrawNode* d, std::vector<CCPoint> pts, ccColor4F color) {
        d->drawPolygon(pts.data(), static_cast<unsigned int>(pts.size()), color, 0.f, ccc4f(0.f, 0.f, 0.f, 0.f));
    }

    void oval(CCDrawNode* d, float x, float y, float rx, float ry, float angle, ccColor4F color, int sides = 14) {
        std::vector<CCPoint> pts;
        float ca = std::cos(angle), sa = std::sin(angle);
        for (int i = 0; i < sides; i++) {
            float a = PI2 * i / sides;
            float px = rx * std::cos(a), py = ry * std::sin(a);
            pts.push_back(ccp(x + px * ca - py * sa, y + px * sa + py * ca));
        }
        polygon(d, pts, color);
    }

    void disc(CCDrawNode* d, float x, float y, float r, ccColor4F color) {
        oval(d, x, y, r, r, 0.f, color, r > 8.f ? 24 : 12);
    }

    void line(CCDrawNode* d, float x1, float y1, float x2, float y2, float half, ccColor4F color) {
        d->drawSegment(ccp(x1, y1), ccp(x2, y2), half, color);
    }

    // a square end line, without the round caps of drawSegment
    void bar(CCDrawNode* d, float x, float y, float w, float h, ccColor4F color) {
        polygon(d, {ccp(x, y), ccp(x + w, y), ccp(x + w, y + h), ccp(x, y + h)}, color);
    }

    // four thin spikes
    void sparkle(CCDrawNode* d, float x, float y, float s, ccColor4F color) {
        float t = s * 0.18f;
        polygon(d, {ccp(x - s, y), ccp(x, y - t), ccp(x + s, y), ccp(x, y + t)}, color);
        polygon(d, {ccp(x, y - s), ccp(x + t, y), ccp(x, y + s), ccp(x - t, y)}, color);
    }

    // five-pointed star, built from convex pieces
    void star(CCDrawNode* d, float x, float y, float r, ccColor4F color) {
        CCPoint outer[5], inner[5];
        for (int i = 0; i < 5; i++) {
            float a = PI2 / 4.f + PI2 * i / 5.f;
            outer[i] = ccp(x + r * std::cos(a), y + r * std::sin(a));
            float b = a + PI2 / 10.f;
            inner[i] = ccp(x + r * 0.45f * std::cos(b), y + r * 0.45f * std::sin(b));
        }
        polygon(d, {inner[0], inner[1], inner[2], inner[3], inner[4]}, color);
        for (int i = 0; i < 5; i++) polygon(d, {inner[(i + 4) % 5], outer[i], inner[i]}, color);
    }

    // outline of the window, moved inwards by "inset"
    void frame(CCDrawNode* d, float w, float h, float inset, float half, ccColor4F color) {
        float r = RADIUS - inset;
        std::vector<CCPoint> pts;
        const float cx[4] = {w - inset - r, inset + r, inset + r, w - inset - r};
        const float cy[4] = {h - inset - r, h - inset - r, inset + r, inset + r};
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i <= 6; i++) {
                float a = PI2 / 4.f * (c + i / 6.f);
                pts.push_back(ccp(cx[c] + r * std::cos(a), cy[c] + r * std::sin(a)));
            }
        }
        for (size_t i = 0; i < pts.size(); i++) {
            d->drawSegment(pts[i], pts[(i + 1) % pts.size()], half, color);
        }
    }

    std::vector<CCPoint> windowShape(float w, float h) {
        std::vector<CCPoint> pts;
        const float cx[4] = {w - RADIUS, RADIUS, RADIUS, w - RADIUS};
        const float cy[4] = {h - RADIUS, h - RADIUS, RADIUS, RADIUS};
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i <= 8; i++) {
                float a = PI2 / 4.f * (c + i / 8.f);
                pts.push_back(ccp(cx[c] + RADIUS * std::cos(a), cy[c] + RADIUS * std::sin(a)));
            }
        }
        return pts;
    }

    CCDrawNode* drawNode() {
        auto d = CCDrawNode::create();
        // by default GD does not draw what is outside the node's own area
        d->m_bUseArea = false;
        return d;
    }

    ccColor3B mix(ccColor3B a, ccColor3B b, float t) {
        t = std::clamp(t, 0.f, 1.f);
        return ccColor3B{
            static_cast<GLubyte>(a.r + (b.r - a.r) * t),
            static_cast<GLubyte>(a.g + (b.g - a.g) * t),
            static_cast<GLubyte>(a.b + (b.b - a.b) * t)
        };
    }

    void snowfall(CCDrawNode* d, float w, float h, float t, int n) {
        for (int i = 0; i < n; i++) {
            float speed = 10.f + 22.f * rnd(i, 3);
            float x = rnd(i, 1) * w + std::sin(t * 0.8f + i) * 6.f;
            float y = wrap(rnd(i, 2) * h - t * speed, h + 8.f) - 4.f;
            disc(d, x, y, 0.8f + 1.8f * rnd(i, 4), rgba(255, 255, 255, 0.45f + 0.45f * rnd(i, 5)));
        }
    }

    void starfield(CCDrawNode* d, float w, float h, float t, int n) {
        for (int i = 0; i < n; i++) {
            float blink = 0.55f + 0.45f * std::sin(t * (1.f + 2.f * rnd(i, 3)) + i);
            disc(d, rnd(i, 1) * w, rnd(i, 2) * h, 0.5f + 1.1f * rnd(i, 4), rgba(255, 255, 255, blink));
        }
    }

    // bulbs on a sagging wire from x1 to x2
    void garland(CCDrawNode* d, float x1, float x2, float y, float t, int shift) {
        static const int COLORS[4][3] = {{255, 120, 220}, {90, 240, 255}, {255, 235, 90}, {120, 255, 140}};
        float px = x1, py = y;
        int i = 0;
        for (float x = x1 + 9.f; x <= x2; x += 9.f, i++) {
            float wy = y - 4.f * std::abs(std::sin((x - x1) * 3.14159265f / 36.f));
            line(d, px, py, x, wy, 0.5f, rgba(20, 30, 24, 0.9f));
            auto c = COLORS[(i + shift) % 4];
            float glow = 0.55f + 0.45f * std::sin(t * 3.f + i * 1.9f + shift);
            disc(d, x, wy - 2.5f, 5.f, rgba(c[0], c[1], c[2], 0.28f * glow));
            oval(d, x, wy - 2.5f, 1.9f, 2.8f, 0.f, rgba(c[0], c[1], c[2], 0.65f + 0.35f * glow), 8);
            px = x;
            py = wy;
        }
    }

    void snowman(CCDrawNode* d, float x, float y) {
        auto white = rgba(245, 248, 255);
        auto shade = rgba(196, 208, 232);
        auto dark = rgba(30, 30, 40);
        disc(d, x, y + 11.f, 12.f, shade);
        disc(d, x - 1.f, y + 12.f, 10.5f, white);
        disc(d, x, y + 28.f, 8.5f, shade);
        disc(d, x - 0.8f, y + 28.6f, 7.4f, white);
        disc(d, x, y + 41.f, 6.5f, white);
        disc(d, x - 2.3f, y + 42.5f, 1.f, dark);
        disc(d, x + 2.3f, y + 42.5f, 1.f, dark);
        polygon(d, {ccp(x, y + 41.5f), ccp(x + 7.f, y + 39.8f), ccp(x, y + 39.f)}, rgba(255, 140, 40));
        line(d, x - 6.f, y + 35.f, x + 6.f, y + 35.f, 2.2f, rgba(230, 60, 70));
        line(d, x - 3.f, y + 35.f, x - 4.f, y + 26.f, 2.f, rgba(80, 200, 110));
        disc(d, x, y + 28.f, 1.f, dark);
        disc(d, x, y + 23.5f, 1.f, dark);
        line(d, x - 8.f, y + 29.f, x - 16.f, y + 35.f, 0.9f, rgba(130, 84, 48));
        line(d, x + 8.f, y + 29.f, x + 16.f, y + 35.f, 0.9f, rgba(130, 84, 48));
        // hat
        bar(d, x - 6.5f, y + 46.f, 13.f, 2.f, dark);
        bar(d, x - 4.f, y + 48.f, 8.f, 7.f, dark);
    }

    void candyCane(CCDrawNode* d, float x, float y, float dir) {
        auto white = rgba(255, 250, 248);
        auto red = rgba(236, 70, 86);
        std::vector<CCPoint> pts = {ccp(x, y - 4.f), ccp(x, y + 3.f), ccp(x, y + 10.f)};
        for (int i = 1; i <= 6; i++) {
            float a = 3.14159265f * i / 6.f;
            pts.push_back(ccp(x + dir * 6.f * (1.f - std::cos(a)), y + 10.f + 6.f * std::sin(a)));
        }
        for (size_t i = 0; i + 1 < pts.size(); i++) {
            d->drawSegment(pts[i], pts[i + 1], 2.4f, i % 2 ? red : white);
        }
    }

    void peppermint(CCDrawNode* d, float x, float y, float r, float angle) {
        disc(d, x, y, r, rgba(255, 248, 246));
        for (int i = 0; i < 4; i++) {
            float a = angle + PI2 * i / 4.f;
            polygon(d, {
                ccp(x, y),
                ccp(x + r * std::cos(a), y + r * std::sin(a)),
                ccp(x + r * std::cos(a + 0.75f), y + r * std::sin(a + 0.75f))
            }, rgba(234, 58, 76));
        }
        disc(d, x, y, r * 0.22f, rgba(255, 248, 246));
    }

}

namespace themes {

    int count() {
        return THEME_COUNT;
    }

    char const* name(int index) {
        return theme(index).name;
    }

    int current() {
        int v = Mod::get()->getSavedValue<int>("ui-theme", 0);
        return v >= 0 && v < THEME_COUNT ? v : 0;
    }

    void save(int index) {
        Mod::get()->setSavedValue<int>("ui-theme", index);
    }

    ccColor3B accent(int index) {
        return theme(index).accent;
    }

    View* View::create(float width, float height) {
        auto ret = new View();
        if (ret->setup(width, height)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    CCNode* View::front() {
        return m_front;
    }

    bool View::setup(float width, float height) {
        if (!CCNode::init()) return false;
        m_w = width;
        m_h = height;
        this->setContentSize(CCSize(width, height));

        auto stencil = drawNode();
        polygon(stencil, windowShape(width, height), ccc4f(1.f, 1.f, 1.f, 1.f));
        auto clip = CCClippingNode::create(stencil);
        this->addChild(clip, 0);

        m_gradA = CCLayerGradient::create(ccc4(0, 0, 0, 255), ccc4(0, 0, 0, 255));
        m_gradA->setContentSize(CCSize(width, height));
        clip->addChild(m_gradA, 0);

        m_gradB = CCLayerGradient::create(ccc4(0, 0, 0, 160), ccc4(0, 0, 0, 160));
        m_gradB->setContentSize(CCSize(width, height));
        clip->addChild(m_gradB, 1);

        m_fx = drawNode();
        clip->addChild(m_fx, 2);

        // glass sheen on the upper half
        m_sheen = CCLayerGradient::create(ccc4(255, 255, 255, 46), ccc4(255, 255, 255, 0));
        m_sheen->setContentSize(CCSize(width, height * 0.5f));
        m_sheen->setPosition(ccp(0.f, height * 0.5f));
        m_sheen->setVector(ccp(0.f, -1.f));
        clip->addChild(m_sheen, 3);

        m_dim = CCLayerColor::create(ccc4(0, 0, 0, 38), width, height);
        clip->addChild(m_dim, 4);

        // thin outline around the window
        auto outline = drawNode();
        frame(outline, width, height, 0.f, 0.4f, rgba(255, 255, 255, 0.5f));
        this->addChild(outline, 1);

        m_front = CCNode::create();
        m_front->setContentSize(CCSize(width, height));
        m_decor = drawNode();
        m_front->addChild(m_decor);
        return true;
    }

    void View::show(int index, ccColor3B custom1, ccColor3B custom2, bool animated) {
        m_theme = index >= 0 && index < THEME_COUNT ? index : 0;
        m_animated = animated;
        m_c1 = m_theme == 0 ? custom1 : theme(m_theme).c1;
        m_c2 = m_theme == 0 ? custom2 : theme(m_theme).c2;
        m_sheen->setOpacity(m_theme == 0 ? 255 : 90);
        m_dim->setOpacity(theme(m_theme).dim);
        this->gradient();
        this->effect();
        this->decorate();
    }

    void View::tick(float dt) {
        if (!m_animated) return;
        m_time += dt;
        this->gradient();

        // 30 redraws a second are enough for the particles
        m_wait += dt;
        if (m_wait < 1.f / 31.f) return;
        m_wait = 0.f;
        this->effect();
        this->decorate();
    }

    void View::gradient() {
        float t = m_animated ? m_time : 0.f;

        if (m_theme != 0) {
            m_gradB->setVisible(false);
            m_gradA->setStartColor(m_c1);
            m_gradA->setEndColor(m_c2);
            float a = -0.9f + 0.35f * std::sin(t * 0.4f);
            m_gradA->setVector(ccp(std::cos(a), std::sin(a)));
            return;
        }

        // Custom: two colors shimmering in different directions
        if (!m_animated) {
            m_gradA->setStartColor(m_c1);
            m_gradA->setEndColor(m_c2);
            m_gradA->setVector(ccp(0.f, -1.f));
            m_gradB->setVisible(false);
            return;
        }

        float s = 0.5f + 0.5f * std::sin(t * 0.9f);
        m_gradA->setStartColor(mix(m_c1, m_c2, s));
        m_gradA->setEndColor(mix(m_c2, m_c1, s));
        m_gradA->setVector(ccp(std::cos(t * 0.45f), std::sin(t * 0.45f)));

        float a = -t * 0.3f + 1.0f;
        GLubyte op = static_cast<GLubyte>(110.f + 60.f * std::sin(t * 1.3f));
        m_gradB->setVisible(true);
        m_gradB->setStartColor(m_c2);
        m_gradB->setEndColor(m_c1);
        m_gradB->setStartOpacity(op);
        m_gradB->setEndOpacity(op);
        m_gradB->setVector(ccp(std::cos(a), std::sin(a)));
    }

    // what moves behind the buttons
    void View::effect() {
        auto d = m_fx;
        d->clear();
        float w = m_w, h = m_h;
        // a still picture should not look empty, so it is taken a few seconds in
        float t = m_animated ? m_time + 3.f : 3.f;

        switch (theme(m_theme).fx) {
            case Fx::Stars: {
                starfield(d, w, h, t, 80);
                float p = wrap(t, 5.f);
                if (p < 1.f) {
                    float x = w * 0.45f + p * 180.f, y = h - 20.f - p * 80.f;
                    line(d, x - 34.f, y + 15.f, x, y, 0.7f, rgba(255, 255, 255, 0.45f * (1.f - p)));
                    disc(d, x, y, 1.8f, rgba(255, 255, 255, 1.f - p));
                }
                break;
            }
            case Fx::Galaxy: {
                for (int i = 0; i < 5; i++) {
                    float x = w * (0.15f + 0.18f * i) + std::sin(t * 0.3f + i) * 14.f;
                    float y = h * (0.3f + 0.4f * rnd(i, 8)) + std::cos(t * 0.25f + i) * 10.f;
                    for (int k = 3; k >= 1; k--) {
                        disc(d, x, y, 17.f * k, i % 2 ? rgba(236, 72, 153, 0.07f) : rgba(99, 102, 241, 0.08f));
                    }
                }
                starfield(d, w, h, t, 70);
                break;
            }
            case Fx::Aurora: {
                static const int C[3][3] = {{52, 211, 153}, {34, 211, 238}, {167, 139, 250}};
                for (int k = 0; k < 3; k++) {
                    auto wave = [&](float x) {
                        return h * (0.72f - 0.24f * k) + std::sin(x * 0.018f + t * 0.7f + k * 2.f) * 26.f;
                    };
                    for (float x = 0.f; x < w; x += 14.f) {
                        float y1 = wave(x), y2 = wave(x + 14.f);
                        for (int layer = 1; layer <= 3; layer++) {
                            float half = 7.f * layer;
                            polygon(d, {
                                ccp(x, y1 - half), ccp(x + 14.f, y2 - half),
                                ccp(x + 14.f, y2 + half), ccp(x, y1 + half)
                            }, rgba(C[k][0], C[k][1], C[k][2], 0.11f));
                        }
                    }
                }
                starfield(d, w, h, t, 25);
                break;
            }
            case Fx::Sunset: {
                float x = w * 0.72f, y = h * 0.42f + std::sin(t * 0.3f) * 6.f;
                disc(d, x, y, 58.f, rgba(253, 224, 71, 0.18f));
                disc(d, x, y, 44.f, rgba(253, 224, 71, 0.85f));
                for (int i = 0; i < 6; i++) {
                    float sy = wrap(i * 14.f - t * 7.f, 84.f);
                    bar(d, 0.f, sy, w, 2.f + (84.f - sy) * 0.04f, rgba(59, 7, 100, 0.6f));
                }
                break;
            }
            case Fx::Sakura: {
                for (int i = 0; i < 34; i++) {
                    float speed = 12.f + 18.f * rnd(i, 3);
                    float x = wrap(rnd(i, 1) * w + t * 9.f + std::sin(t + i) * 9.f, w + 12.f) - 6.f;
                    float y = wrap(rnd(i, 2) * h - t * speed, h + 12.f) - 6.f;
                    float a = t * (0.5f + rnd(i, 4)) + i;
                    oval(d, x, y, 5.f, 2.6f, a, rgba(255, 228, 239, 0.85f), 10);
                }
                break;
            }
            case Fx::Ocean: {
                for (int i = 0; i < 26; i++) {
                    float r = 2.f + 7.f * rnd(i, 4);
                    float x = rnd(i, 1) * w + std::sin(t * 1.1f + i) * 5.f;
                    float y = wrap(rnd(i, 2) * h + t * (10.f + 20.f * rnd(i, 3)), h + 20.f) - 10.f;
                    for (int k = 0; k < 10; k++) {
                        float a = PI2 * k / 10.f, b = PI2 * (k + 1) / 10.f;
                        line(d, x + r * std::cos(a), y + r * std::sin(a), x + r * std::cos(b), y + r * std::sin(b),
                            0.5f, rgba(186, 230, 253, 0.55f));
                    }
                    disc(d, x - r * 0.35f, y + r * 0.35f, r * 0.18f, rgba(255, 255, 255, 0.8f));
                }
                break;
            }
            case Fx::Snow:
                snowfall(d, w, h, t, 80);
                break;
            case Fx::Cyber: {
                float horizon = h * 0.42f;
                for (int i = 0; i < 8; i++) {
                    float p = wrap(i / 8.f + t * 0.12f, 1.f);
                    float y = horizon * (1.f - p * p);
                    line(d, 0.f, y, w, y, 0.6f, rgba(103, 232, 249, 0.25f + 0.6f * p));
                }
                for (int i = -8; i <= 8; i++) {
                    line(d, w / 2.f + i * 12.f, horizon, w / 2.f + i * 60.f, 0.f, 0.6f, rgba(249, 168, 212, 0.6f));
                }
                for (int i = 0; i < 6; i++) {
                    float x = wrap(rnd(i, 1) * w + t * (50.f + 60.f * rnd(i, 3)), w + 60.f) - 30.f;
                    float y = horizon + 10.f + rnd(i, 2) * (h - horizon - 20.f);
                    line(d, x - 26.f, y, x, y, 0.8f, i % 2 ? rgba(103, 232, 249, 0.7f) : rgba(249, 168, 212, 0.7f));
                }
                break;
            }
            case Fx::Matrix: {
                for (int c = 0; c < 30; c++) {
                    float x = 8.f + c * (w - 16.f) / 29.f;
                    float head = h - wrap(t * (25.f + 45.f * rnd(c, 3)) + rnd(c, 2) * 400.f, h + 120.f);
                    for (int k = 0; k < 9; k++) {
                        float y = head + k * 11.f;
                        if (y < -8.f || y > h + 8.f) continue;
                        auto color = rgba(74, 222, 128, (1.f - k / 9.f) * 0.9f);
                        int bit = static_cast<int>(rnd(c * 31 + k, static_cast<int>(t * 3.f) % 7) * 2.f);
                        if (bit) {
                            line(d, x, y - 3.f, x, y + 3.f, 0.7f, color);
                        } else {
                            line(d, x - 2.f, y - 2.f, x - 2.f, y + 2.f, 0.6f, color);
                            line(d, x + 2.f, y - 2.f, x + 2.f, y + 2.f, 0.6f, color);
                            line(d, x - 1.f, y + 3.5f, x + 1.f, y + 3.5f, 0.6f, color);
                            line(d, x - 1.f, y - 3.5f, x + 1.f, y - 3.5f, 0.6f, color);
                        }
                    }
                }
                break;
            }
            case Fx::Lava: {
                // heat from below, stronger towards the bottom
                for (int k = 1; k <= 14; k++) {
                    float top = k * 6.f + std::sin(t * 1.5f + k) * 2.f;
                    bar(d, 0.f, 0.f, w, top, rgba(255, 110, 0, 0.035f));
                }
                for (int i = 0; i < 55; i++) {
                    float y = wrap(rnd(i, 2) * h + t * (14.f + 34.f * rnd(i, 3)), h);
                    float x = rnd(i, 1) * w + std::sin(t * 1.5f + i) * 7.f;
                    disc(d, x, y, 0.7f + 2.f * rnd(i, 4),
                        i % 2 ? rgba(253, 186, 116, 1.f - y / h) : rgba(250, 204, 21, 1.f - y / h));
                }
                break;
            }
            case Fx::Forest: {
                // dark pine silhouettes
                for (int i = 0; i < 11; i++) {
                    float x = i * w / 10.f, s = 50.f + 45.f * rnd(i, 6);
                    for (int k = 0; k < 3; k++) {
                        float base = k * s * 0.26f, half = s * (0.34f - 0.08f * k);
                        polygon(d, {ccp(x - half, base), ccp(x + half, base), ccp(x, base + s * 0.5f)}, rgba(2, 20, 10, 0.75f));
                    }
                }
                for (int i = 0; i < 24; i++) {
                    float x = rnd(i, 1) * w + std::sin(t * 0.6f + i) * 16.f;
                    float y = rnd(i, 2) * h + std::cos(t * 0.8f + i * 2.f) * 11.f;
                    float glow = 0.5f + 0.5f * std::sin(t * 2.f + i * 1.7f);
                    disc(d, x, y, 7.f, rgba(190, 242, 100, 0.2f * glow));
                    disc(d, x, y, 1.8f, rgba(236, 252, 203, 0.35f + 0.65f * glow));
                }
                break;
            }
            case Fx::Rain: {
                for (int i = 0; i < 70; i++) {
                    float speed = 120.f + 110.f * rnd(i, 3);
                    float y = wrap(rnd(i, 2) * h - t * speed, h + 20.f) - 10.f;
                    float x = wrap(rnd(i, 1) * w - t * speed * 0.3f, w);
                    auto color = i % 4 ? rgba(103, 232, 249, 0.55f) : rgba(232, 121, 249, 0.55f);
                    line(d, x, y, x + 4.f, y + 14.f, 0.6f, color);
                }
                break;
            }
            case Fx::Synth: {
                float cx = w * 0.62f, cy = h * 0.55f, r = 52.f;
                disc(d, cx, cy, r + 14.f, rgba(236, 72, 153, 0.14f));
                // the sun is made of slices, yellow on top and pink below
                for (int i = 0; i < 20; i++) {
                    float y1 = -r + i * r / 10.f, y2 = y1 + r / 10.f - (i < 9 ? 1.6f : 0.f);
                    float x1 = std::sqrt(std::max(0.f, r * r - y1 * y1)), x2 = std::sqrt(std::max(0.f, r * r - y2 * y2));
                    float k = i / 19.f;
                    polygon(d, {ccp(cx - x1, cy + y1), ccp(cx + x1, cy + y1), ccp(cx + x2, cy + y2), ccp(cx - x2, cy + y2)},
                        rgba(244 + static_cast<int>(9 * k), 72 + static_cast<int>(150 * k), 153 - static_cast<int>(80 * k)));
                }
                float horizon = h * 0.33f;
                bar(d, 0.f, 0.f, w, horizon, rgba(30, 6, 56, 0.9f));
                for (int i = 0; i < 7; i++) {
                    float p = wrap(i / 7.f + t * 0.14f, 1.f);
                    float y = horizon * (1.f - p * p);
                    line(d, 0.f, y, w, y, 0.6f, rgba(232, 121, 249, 0.8f));
                }
                for (int i = -8; i <= 8; i++) {
                    line(d, w / 2.f + i * 16.f, horizon, w / 2.f + i * 70.f, 0.f, 0.6f, rgba(232, 121, 249, 0.8f));
                }
                break;
            }
            case Fx::Thunder: {
                for (int i = 0; i < 9; i++) {
                    float x = wrap(rnd(i, 1) * w + t * 7.f, w + 120.f) - 60.f;
                    oval(d, x, h - 14.f - 30.f * rnd(i, 2), 52.f, 18.f, 0.f, rgba(148, 163, 184, 0.14f));
                }
                for (int i = 0; i < 40; i++) {
                    float y = wrap(rnd(i, 5) * h - t * 150.f, h);
                    float x = rnd(i, 6) * w;
                    line(d, x, y, x + 2.f, y + 9.f, 0.4f, rgba(186, 230, 253, 0.35f));
                }
                int strike = static_cast<int>(t / 2.6f);
                float p = wrap(t, 2.6f);
                if (p < 0.45f || !m_animated) {
                    float fade = m_animated ? 1.f - p / 0.45f : 1.f;
                    bar(d, 0.f, 0.f, w, h, rgba(224, 242, 254, 0.18f * fade));
                    float x = w * (0.2f + 0.65f * rnd(strike, 7)), y = h;
                    for (int k = 0; k < 7; k++) {
                        float nx = x + (rnd(strike * 11 + k, 9) - 0.55f) * 34.f;
                        float ny = y - h / 9.f;
                        line(d, x, y, nx, ny, 3.5f, rgba(186, 230, 253, 0.25f * fade));
                        line(d, x, y, nx, ny, 1.1f, rgba(255, 255, 255, fade));
                        x = nx;
                        y = ny;
                    }
                }
                break;
            }
            case Fx::Gold: {
                for (int i = 0; i < 38; i++) {
                    float glow = std::max(0.f, std::sin(t * (1.2f + rnd(i, 3)) + i * 2.3f));
                    float x = rnd(i, 1) * w, y = rnd(i, 2) * h;
                    sparkle(d, x, y, 2.f + 7.f * rnd(i, 4) * glow, rgba(253, 230, 138, 0.25f + 0.75f * glow));
                }
                break;
            }
            case Fx::Ice: {
                for (int i = 0; i < 20; i++) {
                    float x = rnd(i, 1) * w + std::sin(t * 0.5f + i) * 8.f;
                    float y = wrap(rnd(i, 2) * h - t * (6.f + 8.f * rnd(i, 3)), h + 20.f) - 10.f;
                    float s = 4.f + 8.f * rnd(i, 4), turn = t * 0.3f + i;
                    for (int k = 0; k < 3; k++) {
                        float a = turn + PI2 * k / 6.f;
                        line(d, x - s * std::cos(a), y - s * std::sin(a), x + s * std::cos(a), y + s * std::sin(a),
                            0.6f, rgba(255, 255, 255, 0.7f));
                    }
                }
                break;
            }
            case Fx::BloodMoon: {
                float x = w * 0.73f, y = h * 0.7f;
                float pulse = 1.f + 0.06f * std::sin(t * 1.4f);
                disc(d, x, y, 58.f * pulse, rgba(239, 68, 68, 0.12f));
                disc(d, x, y, 44.f * pulse, rgba(239, 68, 68, 0.2f));
                disc(d, x, y, 30.f, rgba(248, 113, 113));
                disc(d, x - 8.f, y + 7.f, 6.f, rgba(220, 80, 80));
                disc(d, x + 9.f, y - 9.f, 8.f, rgba(220, 80, 80));
                disc(d, x + 11.f, y + 12.f, 3.5f, rgba(220, 80, 80));
                for (int i = 0; i < 30; i++) {
                    float py = wrap(rnd(i, 2) * h + t * (5.f + 10.f * rnd(i, 3)), h);
                    disc(d, rnd(i, 1) * w, py, 0.6f + rnd(i, 4), rgba(254, 202, 202, 0.55f));
                }
                break;
            }
            case Fx::Candy: {
                static const int C[5][3] = {{253, 224, 71}, {255, 255, 255}, {163, 230, 53}, {192, 132, 252}, {251, 113, 133}};
                for (int i = 0; i < 48; i++) {
                    float x = rnd(i, 1) * w + std::sin(t + i) * 6.f;
                    float y = wrap(rnd(i, 2) * h - t * (14.f + 22.f * rnd(i, 3)), h + 10.f) - 5.f;
                    float a = t * (1.f + 2.f * rnd(i, 4)) + i;
                    auto c = C[i % 5];
                    line(d, x - 3.5f * std::cos(a), y - 3.5f * std::sin(a), x + 3.5f * std::cos(a), y + 3.5f * std::sin(a),
                        1.6f, rgba(c[0], c[1], c[2], 0.9f));
                }
                break;
            }
            case Fx::Rainbow: {
                const int strips = 90;
                for (int i = 0; i < strips; i++) {
                    float hue = wrap(static_cast<float>(i) / strips + t * 0.08f, 1.f) * PI2;
                    int r = static_cast<int>(140 + 115 * std::cos(hue));
                    int g = static_cast<int>(140 + 115 * std::cos(hue - PI2 / 3.f));
                    int b = static_cast<int>(140 + 115 * std::cos(hue - PI2 * 2.f / 3.f));
                    float x = i * w / strips;
                    polygon(d, {
                        ccp(x, 0.f), ccp(x + w / strips, 0.f),
                        ccp(x + w / strips, h), ccp(x, h)
                    }, rgba(r, g, b, 0.85f));
                }
                break;
            }
            case Fx::Christmas:
                snowfall(d, w, h, t, 55);
                break;
            case Fx::Eclipse: {
                starfield(d, w, h, t, 40);
                for (int i = 0; i < 16; i++) {
                    float x = rnd(i, 11) * w;
                    float y = wrap(rnd(i, 12) * h + t * (6.f + 8.f * rnd(i, 13)), h);
                    sparkle(d, x, y, 2.f + 2.5f * rnd(i, 14), rgba(250, 204, 21, 0.6f));
                }
                break;
            }
            case Fx::Gingerbread: {
                // sugar sprinkles
                for (int i = 0; i < 46; i++) {
                    float x = rnd(i, 1) * w;
                    float y = wrap(rnd(i, 2) * h - t * (7.f + 12.f * rnd(i, 3)), h + 8.f) - 4.f;
                    disc(d, x, y, 0.8f + 1.4f * rnd(i, 4), rgba(255, 240, 232, 0.55f));
                }
                break;
            }
            case Fx::Crystal: {
                for (int i = 0; i < 18; i++) {
                    float x = rnd(i, 1) * w + std::sin(t * 0.4f + i) * 9.f;
                    float y = wrap(rnd(i, 2) * h + t * (4.f + 7.f * rnd(i, 3)), h + 40.f) - 20.f;
                    float s = 7.f + 13.f * rnd(i, 4), a = std::sin(t * 0.5f + i) * 0.5f;
                    float ux = -std::sin(a), uy = std::cos(a);
                    CCPoint top = ccp(x + ux * s, y + uy * s), low = ccp(x - ux * s, y - uy * s);
                    CCPoint left = ccp(x - uy * s * 0.42f, y + ux * s * 0.42f);
                    CCPoint right = ccp(x + uy * s * 0.42f, y - ux * s * 0.42f);
                    polygon(d, {left, low, top}, rgba(224, 231, 255, 0.34f));
                    polygon(d, {low, right, top}, rgba(165, 180, 252, 0.3f));
                }
                break;
            }
            default: break;
        }
    }

    // ornaments on the frame of the window, above everything else
    void View::decorate() {
        auto d = m_decor;
        d->clear();
        float w = m_w, h = m_h;
        float t = m_animated ? m_time + 3.f : 3.f;

        switch (theme(m_theme).fx) {
            case Fx::Christmas: {
                auto red = rgba(232, 68, 76), green = rgba(86, 214, 112);
                // striped posts and beams
                int i = 0;
                for (float y = RADIUS; y < h - RADIUS; y += 17.f, i++) {
                    float len = std::min(17.f, h - RADIUS - y);
                    bar(d, -1.f, y, 6.f, len, i % 2 ? red : green);
                    bar(d, w - 5.f, y, 6.f, len, i % 2 ? red : green);
                    line(d, -2.f, y + 4.f, 6.f, y + 11.f, 0.6f, rgba(20, 30, 24, 0.9f));
                    line(d, w - 6.f, y + 11.f, w + 2.f, y + 4.f, 0.6f, rgba(20, 30, 24, 0.9f));
                    disc(d, 6.f, y + 11.f, 1.8f, rgba(255, 235, 90, 0.6f + 0.4f * std::sin(t * 3.f + i)));
                    disc(d, w - 6.f, y + 11.f, 1.8f, rgba(90, 240, 255, 0.6f + 0.4f * std::sin(t * 3.f + i * 2.f)));
                }
                bar(d, RADIUS, h - 3.f, w - RADIUS * 2.f, 4.f, red);
                bar(d, RADIUS, -1.f, w - RADIUS * 2.f, 4.f, red);
                garland(d, 10.f, w - 10.f, h + 2.f, t, 0);
                garland(d, 10.f, w - 10.f, 7.f, t, 2);
                const float stars[3] = {7.f, w * 0.64f, w - 7.f};
                for (int k = 0; k < 3; k++) {
                    float glow = 0.8f + 0.2f * std::sin(t * 2.2f + k * 2.f);
                    disc(d, stars[k], h + 5.f, 16.f, rgba(255, 230, 80, 0.2f * glow));
                    disc(d, stars[k], h + 5.f, 11.f, rgba(255, 235, 100, 0.25f * glow));
                    star(d, stars[k], h + 5.f, 10.f, rgba(255, 226, 70));
                    star(d, stars[k], h + 5.f, 5.f, rgba(255, 250, 200));
                }
                snowman(d, -18.f, 0.f);
                snowman(d, w + 18.f, 0.f);
                break;
            }
            case Fx::Eclipse: {
                auto gold = rgba(250, 196, 60), navy = rgba(36, 28, 78);
                frame(d, w, h, 0.f, 2.2f, navy);
                frame(d, w, h, -1.5f, 0.9f, gold);
                frame(d, w, h, 3.f, 0.5f, rgba(250, 196, 60, 0.75f));
                float pulse = 0.75f + 0.25f * std::sin(t * 2.f);
                for (int k = 0; k < 2; k++) {
                    float x = k ? w + 4.f : -4.f;
                    line(d, x, h * 0.22f, x, h * 0.78f, 5.f, rgba(167, 139, 250, 0.25f * pulse));
                    line(d, x, h * 0.22f, x, h * 0.78f, 2.2f, rgba(196, 181, 253, pulse));
                    line(d, x, h * 0.25f, x, h * 0.75f, 0.9f, rgba(255, 255, 255, pulse));
                    bar(d, x - 4.f, h * 0.17f, 8.f, 8.f, gold);
                    bar(d, x - 4.f, h * 0.79f, 8.f, 8.f, gold);
                    // pillars above the top corners
                    float px = k ? w - 7.f : 7.f;
                    bar(d, px - 3.f, h - 2.f, 6.f, 14.f, navy);
                    bar(d, px - 4.f, h + 3.f, 8.f, 2.f, gold);
                    bar(d, px - 4.f, h + 10.f, 8.f, 2.f, gold);
                    disc(d, px, h + 17.f, 6.f, rgba(167, 139, 250, 0.3f * pulse));
                    line(d, px, h + 14.f, px, h + 20.f, 1.4f, rgba(237, 233, 254, pulse));
                }
                // the sun with its moon and orbit
                float x = w * 0.66f, y = h + 3.f;
                disc(d, x, y, 27.f, rgba(250, 204, 21, 0.16f * pulse));
                for (int i = 0; i < 10; i++) {
                    float a = PI2 * i / 10.f + t * 0.25f;
                    polygon(d, {
                        ccp(x + 13.f * std::cos(a - 0.22f), y + 13.f * std::sin(a - 0.22f)),
                        ccp(x + 22.f * std::cos(a), y + 22.f * std::sin(a)),
                        ccp(x + 13.f * std::cos(a + 0.22f), y + 13.f * std::sin(a + 0.22f))
                    }, gold);
                }
                disc(d, x, y, 15.f, rgba(253, 224, 96));
                disc(d, x, y, 10.f, rgba(255, 244, 180));
                disc(d, x + 1.f, y + 1.f, 7.f, rgba(44, 32, 80));
                disc(d, x + 4.f, y + 3.f, 6.f, rgba(255, 244, 180));
                disc(d, x - 34.f, y + 2.f, 11.f, rgba(52, 40, 84));
                disc(d, x - 37.f, y + 5.f, 3.f, rgba(86, 70, 128));
                disc(d, x - 30.f, y - 3.f, 2.2f, rgba(86, 70, 128));
                // tilted ring
                auto ring = [&](float a) {
                    float px = 34.f * std::cos(a), py = 8.f * std::sin(a);
                    return ccp(x + px * 0.95f - py * 0.3f, y + px * 0.3f + py * 0.95f);
                };
                for (int i = 0; i < 28; i++) {
                    d->drawSegment(ring(PI2 * i / 28.f), ring(PI2 * (i + 1) / 28.f), 0.5f, rgba(237, 233, 254, 0.85f));
                }
                CCPoint planet = ring(t * 0.8f);
                disc(d, planet.x, planet.y, 6.f, rgba(196, 181, 253, 0.35f));
                disc(d, planet.x, planet.y, 3.2f, rgba(255, 255, 255));
                break;
            }
            case Fx::Gingerbread: {
                auto white = rgba(255, 248, 244), red = rgba(236, 70, 86), crust = rgba(196, 110, 50);
                // candy cane posts
                for (int k = 0; k < 2; k++) {
                    float x = k ? w - 4.f : -3.f;
                    bar(d, x, RADIUS - 4.f, 7.f, h - RADIUS * 2.f + 8.f, white);
                    for (float y = RADIUS - 2.f; y < h - RADIUS - 6.f; y += 16.f) {
                        polygon(d, {ccp(x, y), ccp(x + 7.f, y + 4.f), ccp(x + 7.f, y + 11.f), ccp(x, y + 7.f)}, red);
                    }
                }
                // icing on the beams
                for (int k = 0; k < 2; k++) {
                    float y = k ? h - 2.f : 2.f;
                    line(d, RADIUS, y, w - RADIUS, y, 3.f, crust);
                    line(d, RADIUS, y + 3.f, w - RADIUS, y + 3.f, 0.9f, white);
                    line(d, RADIUS, y - 3.f, w - RADIUS, y - 3.f, 0.9f, white);
                }
                static const int C[4][3] = {{120, 220, 255}, {255, 232, 100}, {130, 240, 140}, {255, 120, 220}};
                int i = 0;
                for (float x = 26.f; x < w - 24.f; x += 17.f, i++) {
                    auto c = C[i % 4];
                    float glow = 0.6f + 0.4f * std::sin(t * 2.4f + i * 1.3f);
                    disc(d, x, h + 3.f, 7.f, rgba(c[0], c[1], c[2], 0.22f * glow));
                    oval(d, x, h + 2.f, 4.6f, 4.f, 0.f, rgba(c[0], c[1], c[2]), 12);
                    disc(d, x - 1.4f, h + 3.4f, 1.1f, rgba(255, 255, 255, glow));
                }
                candyCane(d, 8.f, h + 3.f, -1.f);
                candyCane(d, w * 0.64f, h + 6.f, 1.f);
                candyCane(d, w - 8.f, h + 3.f, 1.f);
                peppermint(d, 3.f, h - 7.f, 8.f, t * 0.6f);
                peppermint(d, w - 3.f, h - 7.f, 8.f, -t * 0.6f);
                peppermint(d, 3.f, 7.f, 8.f, -t * 0.6f);
                peppermint(d, w - 3.f, 7.f, 8.f, t * 0.6f);
                break;
            }
            case Fx::Crystal: {
                frame(d, w, h, -1.f, 4.f, rgba(165, 160, 255, 0.28f));
                frame(d, w, h, -1.f, 1.3f, rgba(221, 220, 255, 0.95f));
                for (int k = 0; k < 2; k++) {
                    float y = k ? h - 3.f : 3.f;
                    line(d, RADIUS, y, w - RADIUS, y, 0.8f, rgba(255, 255, 255, 0.8f));
                    int i = 0;
                    for (float x = 24.f; x < w - 22.f; x += 15.f, i++) {
                        // a light running along the beam
                        float glow = 0.5f + 0.5f * std::sin(t * 3.f - i * 0.55f + k * 3.f);
                        disc(d, x, y, 5.f, rgba(255, 255, 255, 0.25f * glow));
                        disc(d, x, y, 2.f, rgba(255, 255, 255, 0.45f + 0.55f * glow));
                    }
                }
                // crystals growing from the top corners
                for (int k = 0; k < 2; k++) {
                    float x = k ? w - 7.f : 7.f, side = k ? 1.f : -1.f;
                    polygon(d, {ccp(x - 5.f, h - 2.f), ccp(x + 5.f, h - 2.f), ccp(x + side * 2.f, h + 20.f)}, rgba(224, 231, 255, 0.95f));
                    polygon(d, {ccp(x - 2.f, h - 6.f), ccp(x + side * 8.f, h - 4.f), ccp(x + side * 15.f, h + 9.f)}, rgba(165, 180, 252, 0.95f));
                }
                const float sx[5] = {-6.f, w + 6.f, w * 0.64f, w + 3.f, -3.f};
                const float sy[5] = {h * 0.7f, h * 0.36f, h + 4.f, h * 0.88f, h * 0.18f};
                for (int i = 0; i < 5; i++) {
                    float glow = 0.55f + 0.45f * std::sin(t * 2.f + i * 1.8f);
                    sparkle(d, sx[i], sy[i], 4.f + 6.f * glow, rgba(255, 255, 255, glow));
                }
                break;
            }
            default: break;
        }
    }

}
