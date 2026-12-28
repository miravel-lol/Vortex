#include "themes.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;

namespace {

    constexpr float PI2 = 6.28318531f;
    constexpr float RADIUS = 16.f;  // corners of the window
    constexpr float INTRO_TIME = 2.f;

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

    // lowered while the older positions of a trail are drawn
    float s_fade = 1.f;

    // draw nodes want colors already multiplied by their alpha
    ccColor4F rgba(int r, int g, int b, float a = 1.f) {
        a = std::clamp(a, 0.f, 1.f) * s_fade;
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

    // a striped candy stick along a path: red rim, white body, slanted stripes and a gloss
    void candyStick(CCDrawNode* d, std::vector<CCPoint> const& path, float r) {
        auto rim = rgba(150, 24, 42);
        auto white = rgba(255, 250, 247);
        auto red = rgba(228, 42, 64);
        std::vector<float> len = {0.f};
        for (size_t i = 1; i < path.size(); i++) {
            len.push_back(len.back() + std::hypot(path[i].x - path[i - 1].x, path[i].y - path[i - 1].y));
        }
        // a point of the stick: "along" the path and "side" away from its middle
        auto at = [&](float along, float side) {
            size_t i = 1;
            while (i + 1 < path.size() && len[i] < along) i++;
            CCPoint a = path[i - 1], b = path[i];
            float l = std::max(0.001f, len[i] - len[i - 1]);
            float k = (along - len[i - 1]) / l;
            float tx = (b.x - a.x) / l, ty = (b.y - a.y) / l;
            return ccp(a.x + (b.x - a.x) * k - ty * side, a.y + (b.y - a.y) * k + tx * side);
        };
        for (size_t i = 1; i < path.size(); i++) d->drawSegment(path[i - 1], path[i], r + 0.9f, rim);
        for (size_t i = 1; i < path.size(); i++) d->drawSegment(path[i - 1], path[i], r, white);
        float skew = r * 0.8f, wide = r * 1.15f;
        for (float a = skew; a + wide + skew <= len.back(); a += r * 2.7f) {
            // in two pieces, so a stripe follows the bend of the hook
            float m = a + wide * 0.5f;
            polygon(d, {at(a - skew, -r), at(m - skew, -r), at(m + skew, r), at(a + skew, r)}, red);
            polygon(d, {at(m - skew, -r), at(a + wide - skew, -r), at(a + wide + skew, r), at(m + skew, r)}, red);
        }
        for (size_t i = 1; i < path.size(); i++) {
            float a = len[i - 1], b = len[i];
            d->drawSegment(at(a + 0.01f, r * 0.45f), at(b, r * 0.45f), r * 0.16f, rgba(255, 255, 255, 0.75f));
        }
    }

    void candyCane(CCDrawNode* d, float x, float y, float dir, float k = 1.f) {
        std::vector<CCPoint> pts = {ccp(x, y - 5.f * k), ccp(x, y + 3.f * k), ccp(x, y + 11.f * k)};
        for (int i = 1; i <= 10; i++) {
            float a = 3.14159265f * i / 10.f;
            pts.push_back(ccp(x + dir * 7.f * k * (1.f - std::cos(a)), y + (11.f + 7.f * std::sin(a)) * k));
        }
        pts.push_back(ccp(x + dir * 14.f * k, y + 6.f * k));
        candyStick(d, pts, 3.f * k);
    }

    // two canes forming a heart, tied with a bow
    void candyHeart(CCDrawNode* d, float x, float y, float k) {
        for (float side : {-1.f, 1.f}) {
            std::vector<CCPoint> pts;
            for (int i = 0; i <= 26; i++) {
                float a = 3.14159265f * (1.f - i / 26.f);
                float sn = std::sin(a);
                float hx = 16.f * sn * sn * sn;
                float hy = 13.f * std::cos(a) - 5.f * std::cos(2.f * a) - 2.f * std::cos(3.f * a) - std::cos(4.f * a);
                pts.push_back(ccp(x + side * hx * k, y + hy * k));
            }
            candyStick(d, pts, 3.2f * k);
        }
        float bx = x, by = y - 15.f * k;
        auto bow = rgba(48, 168, 86), dark = rgba(24, 104, 52), light = rgba(128, 224, 150);
        for (float side : {-1.f, 1.f}) {
            polygon(d, {ccp(bx, by), ccp(bx + side * 8.f * k, by - 11.f * k), ccp(bx + side * 3.f * k, by - 12.f * k)}, dark);
            polygon(d, {ccp(bx, by), ccp(bx + side * 12.f * k, by + 6.f * k), ccp(bx + side * 13.f * k, by - 4.f * k)}, bow);
            polygon(d, {ccp(bx + side * 2.f * k, by + 0.5f * k), ccp(bx + side * 10.f * k, by + 3.5f * k), ccp(bx + side * 10.5f * k, by + 1.f * k)}, light);
        }
        disc(d, bx, by, 3.4f * k, dark);
        disc(d, bx - 0.5f * k, by + 0.6f * k, 2.4f * k, bow);
    }

    // a round swirled candy
    void peppermint(CCDrawNode* d, float x, float y, float r, float angle) {
        disc(d, x, y, r + 0.9f, rgba(150, 24, 42));
        disc(d, x, y, r, rgba(255, 250, 247));
        auto red = rgba(228, 42, 64);
        for (int i = 0; i < 6; i++) {
            float base = angle + PI2 * i / 6.f;
            auto at = [&](float part, float turn) {
                float a = base + turn + 1.1f * part * part;
                return ccp(x + r * part * std::cos(a), y + r * part * std::sin(a));
            };
            for (int k = 0; k < 5; k++) {
                float a = k / 5.f, b = (k + 1) / 5.f;
                polygon(d, {at(a, 0.f), at(b, 0.f), at(b, PI2 / 12.f), at(a, PI2 / 12.f)}, red);
            }
        }
        disc(d, x, y, r * 0.18f, rgba(255, 250, 247));
        oval(d, x - r * 0.36f, y + r * 0.42f, r * 0.38f, r * 0.2f, 0.7f, rgba(255, 255, 255, 0.7f));
    }

    // tongues of fire around the icon, all of them reaching upwards
    void flames(CCDrawNode* d, float k, float t) {
        struct Layer {
            float size;
            ccColor3B color;
            float alpha;
        };
        const Layer layers[3] = {{1.f, {220, 38, 38}, 0.9f}, {0.74f, {249, 115, 22}, 1.f}, {0.46f, {253, 224, 71}, 1.f}};

        for (int l = 0; l < 3; l++) {
            auto const& layer = layers[l];
            for (int i = 0; i < 11; i++) {
                // from the lower left over the top to the lower right
                float an = -0.55f + (PI2 / 2.f + 1.1f) * i / 10.f;
                float up = std::max(0.f, std::sin(an));
                // two waves of different speed, so the flicker does not repeat at once
                float flick = 0.75f + 0.18f * std::sin(t * 7.f + i * 2.3f) + 0.12f * std::sin(t * 12.7f + i * 5.1f);
                float len = (6.f + 11.f * up) * flick * layer.size;
                float sway = std::sin(t * 4.5f + i * 1.7f) * 2.6f;

                float bx = 16.5f * std::cos(an), by = 16.5f * std::sin(an);
                float sx = -std::sin(an) * 4.6f * layer.size, sy = std::cos(an) * 4.6f * layer.size;
                // the middle leans outwards, the tip bends up and sways
                float mx = bx + std::cos(an) * len * 0.55f + sway * 0.4f;
                float my = by + std::sin(an) * len * 0.55f + len * 0.35f;
                float tx = bx + std::cos(an) * len * 0.6f + sway;
                float ty = by + std::sin(an) * len * 0.6f + len;

                auto color = rgba(layer.color.r, layer.color.g, layer.color.b, layer.alpha);
                polygon(d, {
                    ccp((bx - sx) * k, (by - sy) * k), ccp((bx + sx) * k, (by + sy) * k),
                    ccp((mx + sx * 0.6f) * k, (my + sy * 0.6f) * k), ccp((mx - sx * 0.6f) * k, (my - sy * 0.6f) * k)
                }, color);
                polygon(d, {
                    ccp((mx - sx * 0.6f) * k, (my - sy * 0.6f) * k), ccp((mx + sx * 0.6f) * k, (my + sy * 0.6f) * k),
                    ccp(tx * k, ty * k)
                }, color);
            }
        }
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
        m_burst = drawNode();
        // the opening effect stays inside the window
        auto mask = drawNode();
        polygon(mask, windowShape(width, height), ccc4f(1.f, 1.f, 1.f, 1.f));
        auto burstClip = CCClippingNode::create(mask);
        burstClip->addChild(m_burst);
        m_front->addChild(burstClip, 1);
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

    void View::open() {
        m_opened = m_animated ? 0.f : -1.f;
        m_burst->clear();
    }

    void View::tick(float dt) {
        if (m_opened >= 0.f) {
            m_opened += dt;
            float p = m_opened / INTRO_TIME;
            if (p >= 1.f) {
                m_opened = -1.f;
                m_burst->clear();
            } else {
                this->burst(p);
            }
        }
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
                float x = w * 0.5f, y = h * 0.42f + std::sin(t * 0.3f) * 6.f;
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
                float cx = w * 0.5f, cy = h * 0.55f, r = 52.f;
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
                float x = w * 0.5f, y = h * 0.6f;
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
                const float stars[3] = {7.f, w * 0.5f, w - 7.f};
                for (int k = 0; k < 3; k++) {
                    float glow = 0.8f + 0.2f * std::sin(t * 2.2f + k * 2.f);
                    float big = k == 1 ? 1.6f : 1.f, y = k == 1 ? h + 8.f : h + 5.f;
                    disc(d, stars[k], y, 16.f * big, rgba(255, 230, 80, 0.2f * glow));
                    disc(d, stars[k], y, 11.f * big, rgba(255, 235, 100, 0.25f * glow));
                    star(d, stars[k], y, 10.f * big, rgba(255, 226, 70));
                    star(d, stars[k], y, 5.f * big, rgba(255, 250, 200));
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
                float x = w * 0.5f, y = h + 3.f;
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
                for (float side : {-1.f, 1.f}) {
                    float mx = x + side * 46.f;
                    disc(d, mx, y + 2.f, 9.f, rgba(96, 78, 150));
                    disc(d, mx - side * 1.f, y + 2.5f, 7.8f, rgba(52, 40, 84));
                    disc(d, mx - 2.5f, y + 4.5f, 2.2f, rgba(86, 70, 128));
                    disc(d, mx + 2.5f, y - 0.5f, 1.6f, rgba(86, 70, 128));
                    sparkle(d, x + side * 66.f, y + 8.f, 3.f + 2.f * pulse, rgba(255, 236, 160, pulse));
                }
                // tilted ring
                auto ring = [&](float a) {
                    float px = 34.f * std::cos(a), py = 8.f * std::sin(a);
                    return ccp(x + px, y + py);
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
                auto white = rgba(255, 248, 244), crust = rgba(196, 110, 50);
                // candy stick posts
                for (float x : {0.f, w}) {
                    candyStick(d, {ccp(x, RADIUS - 2.f), ccp(x, h - RADIUS + 2.f)}, 4.2f);
                }
                // icing on the beams
                for (int k = 0; k < 2; k++) {
                    float y = k ? h - 2.f : 2.f;
                    line(d, RADIUS, y, w - RADIUS, y, 3.f, crust);
                    line(d, RADIUS, y + 3.f, w - RADIUS, y + 3.f, 0.9f, white);
                    line(d, RADIUS, y - 3.f, w - RADIUS, y - 3.f, 0.9f, white);
                    int n = 0;
                    for (float x = RADIUS + 6.f; x < w - RADIUS - 4.f; x += 11.f, n++) {
                        disc(d, x, y + (k ? -3.6f : 3.6f), n % 3 ? 1.5f : 2.3f, white);
                    }
                }
                static const int C[4][3] = {{120, 220, 255}, {255, 232, 100}, {130, 240, 140}, {255, 120, 220}};
                // gumdrops, the same number on both sides of the heart
                int i = 0;
                for (float off = 36.f; off < w / 2.f - 26.f; off += 17.f, i++) {
                    auto c = C[i % 4];
                    float glow = 0.6f + 0.4f * std::sin(t * 2.4f + i * 1.3f);
                    for (float side : {-1.f, 1.f}) {
                        float x = w / 2.f + side * off;
                        disc(d, x, h + 3.f, 7.f, rgba(c[0], c[1], c[2], 0.22f * glow));
                        oval(d, x, h + 2.f, 4.6f, 4.f, 0.f, rgba(c[0], c[1], c[2]), 12);
                        disc(d, x - 1.4f, h + 3.4f, 1.1f, rgba(255, 255, 255, glow));
                    }
                }
                candyCane(d, 9.f, h + 3.f, -1.f);
                candyCane(d, w - 9.f, h + 3.f, 1.f);
                candyHeart(d, w / 2.f, h + 9.f, 1.15f);
                peppermint(d, 2.f, h - 8.f, 9.f, t * 0.6f);
                peppermint(d, w - 2.f, h - 8.f, 9.f, -t * 0.6f);
                peppermint(d, 2.f, 8.f, 9.f, -t * 0.6f);
                peppermint(d, w - 2.f, 8.f, 9.f, t * 0.6f);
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
                // the main cluster in the middle
                auto shard = [&](float bx, float tipX, float tipY, float half) {
                    polygon(d, {ccp(bx - half, h - 3.f), ccp(bx, h - 5.f), ccp(tipX, tipY)}, rgba(236, 240, 255, 0.97f));
                    polygon(d, {ccp(bx, h - 5.f), ccp(bx + half, h - 3.f), ccp(tipX, tipY)}, rgba(150, 160, 245, 0.97f));
                };
                float mid = w / 2.f;
                disc(d, mid, h + 6.f, 26.f, rgba(200, 200, 255, 0.16f));
                shard(mid - 14.f, mid - 27.f, h + 13.f, 5.f);
                shard(mid + 14.f, mid + 27.f, h + 13.f, 5.f);
                shard(mid - 7.f, mid - 13.f, h + 22.f, 6.f);
                shard(mid + 7.f, mid + 13.f, h + 22.f, 6.f);
                shard(mid, mid, h + 31.f, 8.f);
                const float sx[5] = {-6.f, w + 6.f, mid, w + 3.f, -3.f};
                const float sy[5] = {h * 0.7f, h * 0.36f, h + 30.f, h * 0.88f, h * 0.18f};
                for (int i = 0; i < 5; i++) {
                    float glow = 0.55f + 0.45f * std::sin(t * 2.f + i * 1.8f);
                    sparkle(d, sx[i], sy[i], 4.f + 6.f * glow, rgba(255, 255, 255, glow));
                }
                break;
            }
            default: break;
        }
    }

    // the floating button: a ring, a dark disc, the three V letters and an ornament
    void badge(CCDrawNode* d, int index, float R, float t) {
        auto const& th = theme(index);
        float k = R / 19.f;
        ccColor3B a = th.accent;
        if (th.fx == Fx::Void) a = {190, 190, 205};
        ccColor3B deep = mix(th.c2, ccColor3B{8, 8, 14}, 0.6f);
        ccColor3B body = mix(th.c1, a, 0.35f);
        auto P = [&](float ang, float r) { return ccp(r * k * std::cos(ang), r * k * std::sin(ang)); };

        disc(d, 0.f, 0.f, 23.f * k, rgba(a.r, a.g, a.b, 0.13f));
        disc(d, 0.f, 0.f, 21.f * k, rgba(a.r, a.g, a.b, 0.18f));
        if (th.fx == Fx::Lava) flames(d, k, t);

        if (th.fx == Fx::Rainbow) {
            for (int i = 0; i < 36; i++) {
                float h = PI2 * i / 36.f + t;
                auto c = rgba(static_cast<int>(140 + 115 * std::cos(h)), static_cast<int>(140 + 115 * std::cos(h - PI2 / 3.f)),
                    static_cast<int>(140 + 115 * std::cos(h - PI2 * 2.f / 3.f)));
                float a0 = PI2 * i / 36.f, a1 = PI2 * (i + 1) / 36.f;
                polygon(d, {ccp(0.f, 0.f), P(a0, 19.f), P(a1, 19.f)}, c);
            }
        } else {
            disc(d, 0.f, 0.f, 19.f * k, rgba(body.r, body.g, body.b));
            disc(d, 0.f, 0.f, 18.f * k, rgba(a.r, a.g, a.b));
        }
        disc(d, 0.f, 0.f, 16.4f * k, rgba(deep.r, deep.g, deep.b));

        auto chevron = [&](float half, float top, float low, ccColor4F c) {
            line(d, -half * k, top * k, 0.f, low * k, 0.75f * k, c);
            line(d, half * k, top * k, 0.f, low * k, 0.75f * k, c);
        };
        ccColor3B second = mix(a, th.c1, 0.35f);
        chevron(9.5f, 7.f, -9.f, rgba(245, 245, 250));
        chevron(6.8f, 7.f, -4.5f, rgba(a.r, a.g, a.b));
        chevron(4.2f, 7.f, 0.f, rgba(second.r, second.g, second.b));

        switch (th.fx) {
            case Fx::Stars:
                for (int i = 0; i < 4; i++) {
                    CCPoint p = P(0.6f + 1.7f * i, 20.f);
                    sparkle(d, p.x, p.y, (2.5f + 2.f * std::abs(std::sin(t * 2.f + i))) * k, rgba(255, 255, 255));
                }
                break;
            case Fx::Galaxy: {
                auto ring = [&](float an) {
                    float x = 25.f * std::cos(an), y = 8.f * std::sin(an);
                    return ccp((x * 0.9f - y * 0.44f) * k, (x * 0.44f + y * 0.9f) * k);
                };
                auto outside = [&](CCPoint p) { return std::sqrt(p.x * p.x + p.y * p.y) > 20.f * k; };
                for (int i = 0; i < 48; i++) {
                    CCPoint p = ring(PI2 * i / 48.f), q = ring(PI2 * (i + 1) / 48.f);
                    // the first half of the orbit is the far one
                    if (i < 24 && (!outside(p) || !outside(q))) continue;
                    d->drawSegment(p, q, 0.7f * k, rgba(240, 171, 252, i < 24 ? 0.6f : 1.f));
                }
                float an = wrap(t * 1.5f, PI2);
                bool behind = an < PI2 / 2.f;
                CCPoint p = ring(an);
                if (!behind || std::sqrt(p.x * p.x + p.y * p.y) > 21.f * k) {
                    disc(d, p.x, p.y, (behind ? 2.1f : 3.f) * k, rgba(255, 255, 255));
                }
                break;
            }
            case Fx::Aurora:
                for (int i = 0; i < 20; i++) {
                    float an = PI2 * i / 20.f + t * 0.5f;
                    CCPoint p = P(an, 21.f + 2.f * std::sin(i * 1.3f + t * 3.f)), q = P(an + PI2 / 20.f, 21.f + 2.f * std::sin((i + 1) * 1.3f + t * 3.f));
                    d->drawSegment(p, q, 1.2f * k, i % 3 == 0 ? rgba(52, 211, 153, 0.8f) : i % 3 == 1 ? rgba(34, 211, 238, 0.8f) : rgba(167, 139, 250, 0.8f));
                }
                break;
            case Fx::Sunset:
                disc(d, 13.f * k, 13.f * k, 6.f * k, rgba(253, 224, 71));
                for (int i = 0; i < 3; i++) bar(d, 6.f * k, (9.f + i * 3.f) * k, 14.f * k, 1.f * k, rgba(124, 58, 237));
                break;
            case Fx::Sakura:
                for (int i = 0; i < 5; i++) {
                    float an = PI2 * i / 5.f + 0.3f;
                    oval(d, (13.f + 4.f * std::cos(an)) * k, (13.f + 4.f * std::sin(an)) * k, 4.f * k, 2.6f * k, an, rgba(255, 205, 228));
                }
                disc(d, 13.f * k, 13.f * k, 2.f * k, rgba(253, 224, 71));
                break;
            case Fx::Ocean:
                for (int i = 0; i < 4; i++) {
                    CCPoint p = P(0.5f + 0.55f * i, 20.f + i);
                    float r = (4.5f - i * 0.7f) * k;
                    disc(d, p.x, p.y, r, rgba(186, 230, 253, 0.6f));
                    disc(d, p.x - r * 0.3f, p.y + r * 0.3f, r * 0.3f, rgba(255, 255, 255));
                }
                break;
            case Fx::Snow:
                for (int i = 0; i <= 10; i++) {
                    float an = 0.55f + 2.04f * i / 10.f;
                    CCPoint p = P(an, 18.f);
                    disc(d, p.x, p.y, (2.6f + 1.4f * std::sin(i * 2.1f)) * k, rgba(255, 255, 255));
                }
                break;
            case Fx::Cyber:
                for (int i = 0; i < 4; i++) {
                    float an = PI2 / 8.f + PI2 / 4.f * i;
                    auto c = i % 2 ? rgba(249, 168, 212) : rgba(103, 232, 249);
                    d->drawSegment(P(an - 0.3f, 23.f), P(an, 25.f), 0.9f * k, c);
                    d->drawSegment(P(an, 25.f), P(an + 0.3f, 23.f), 0.9f * k, c);
                }
                break;
            case Fx::Matrix:
                for (int i = 0; i < 18; i++) {
                    float an = PI2 * i / 18.f;
                    float g = wrap(i / 18.f - t * 0.5f, 1.f);
                    d->drawSegment(P(an, 20.5f), P(an, 24.f), 0.8f * k, rgba(74, 222, 128, g));
                }
                break;
            case Fx::Lava:
                // sparks flying up (the flames are drawn before the disc)
                for (int i = 0; i < 7; i++) {
                    float life = wrap(t * (0.55f + 0.3f * rnd(i, 1)) + rnd(i, 2), 1.f);
                    float x = (rnd(i, 3) - 0.5f) * 34.f + std::sin(t * 3.f + i) * 3.f;
                    disc(d, x * k, (8.f + 30.f * life) * k, 1.5f * (1.f - life) * k, rgba(255, 220, 90, 1.f - life));
                }
                break;
            case Fx::Forest:
                for (int i = 0; i < 2; i++) {
                    float x = (i ? 15.f : -15.f) * k, y = -16.f * k;
                    for (int j = 0; j < 3; j++) {
                        float half = (6.f - j * 1.4f) * k, base = y + j * 4.f * k;
                        polygon(d, {ccp(x - half, base), ccp(x + half, base), ccp(x, base + 7.f * k)}, rgba(34, 120, 60));
                    }
                }
                for (int i = 0; i < 3; i++) {
                    CCPoint p = P(0.7f + i * 1.2f + std::sin(t + i) * 0.2f, 22.f);
                    disc(d, p.x, p.y, 3.5f * k, rgba(190, 242, 100, 0.35f));
                    disc(d, p.x, p.y, 1.4f * k, rgba(236, 252, 203));
                }
                break;
            case Fx::Rain:
                for (int i = 0; i < 3; i++) {
                    float x = (8.f + i * 6.f) * k, y = (-12.f - wrap(t * 12.f + i * 4.f, 9.f)) * k;
                    disc(d, x, y, 2.f * k, rgba(103, 232, 249));
                    polygon(d, {ccp(x - 2.f * k, y), ccp(x + 2.f * k, y), ccp(x, y + 4.5f * k)}, rgba(103, 232, 249));
                }
                break;
            case Fx::Synth:
                for (int i = 0; i < 3; i++) {
                    float y = (-13.f - i * 3.5f) * k, half = (19.f - i * 2.f) * k;
                    line(d, -half, y, half, y, 0.8f * k, rgba(232, 121, 249));
                }
                break;
            case Fx::Thunder:
                polygon(d, {ccp(14.f * k, 22.f * k), ccp(8.f * k, 10.f * k), ccp(14.f * k, 12.f * k)}, rgba(253, 224, 71));
                polygon(d, {ccp(14.f * k, 12.f * k), ccp(18.f * k, 12.f * k), ccp(11.f * k, 1.f * k)}, rgba(253, 224, 71));
                break;
            case Fx::Gold:
                bar(d, -9.f * k, 17.f * k, 18.f * k, 4.f * k, rgba(253, 204, 50));
                for (int i = 0; i < 3; i++) {
                    float x = (-9.f + 9.f * i) * k;
                    float l = i == 0 ? 0.f : -3.5f * k, r = i == 2 ? 0.f : 3.5f * k;
                    polygon(d, {ccp(x + l, 21.f * k), ccp(x + r, 21.f * k), ccp(x, (i == 1 ? 29.f : 27.f) * k)}, rgba(253, 204, 50));
                }
                break;
            case Fx::Ice:
                for (int i = 0; i < 6; i++) {
                    float an = PI2 * i / 6.f + PI2 / 4.f;
                    d->drawSegment(P(an, 19.f), P(an, 26.f), 0.8f * k, rgba(235, 253, 255));
                    d->drawSegment(P(an, 22.5f), P(an + 0.14f, 25.f), 0.6f * k, rgba(235, 253, 255));
                    d->drawSegment(P(an, 22.5f), P(an - 0.14f, 25.f), 0.6f * k, rgba(235, 253, 255));
                }
                break;
            case Fx::BloodMoon:
                disc(d, 13.f * k, 13.f * k, 8.f * k, rgba(239, 68, 68, 0.4f));
                disc(d, 13.f * k, 13.f * k, 6.f * k, rgba(248, 113, 113));
                disc(d, 15.f * k, 11.f * k, 1.8f * k, rgba(205, 70, 70));
                disc(d, 11.f * k, 15.f * k, 1.2f * k, rgba(205, 70, 70));
                break;
            case Fx::Candy: {
                static const int C[4][3] = {{253, 224, 71}, {255, 255, 255}, {163, 230, 53}, {192, 132, 252}};
                for (int i = 0; i < 10; i++) {
                    float an = PI2 * i / 10.f + t * 0.6f;
                    auto c = C[i % 4];
                    d->drawSegment(P(an, 21.f), P(an + 0.16f, 23.f), 1.4f * k, rgba(c[0], c[1], c[2]));
                }
                break;
            }
            case Fx::Christmas: {
                // Santa hat
                auto red = rgba(226, 50, 62);
                polygon(d, {ccp(-13.f * k, 14.f * k), ccp(10.f * k, 14.f * k), ccp(5.f * k, 27.f * k), ccp(-5.f * k, 28.f * k)}, red);
                polygon(d, {ccp(-5.f * k, 28.f * k), ccp(5.f * k, 27.f * k), ccp(17.f * k, 19.f * k)}, red);
                line(d, -13.f * k, 14.f * k, 10.f * k, 14.f * k, 3.f * k, rgba(255, 255, 255));
                disc(d, 17.f * k, 18.f * k, 4.f * k, rgba(255, 255, 255));
                static const int C[4][3] = {{255, 120, 220}, {90, 240, 255}, {255, 235, 90}, {120, 255, 140}};
                for (int i = 0; i < 9; i++) {
                    CCPoint p = P(3.5f + 2.45f * i / 8.f, 20.f);
                    auto c = C[i % 4];
                    disc(d, p.x, p.y, 1.9f * k, rgba(c[0], c[1], c[2], 0.6f + 0.4f * std::sin(t * 4.f + i * 2.f)));
                }
                break;
            }
            case Fx::Eclipse:
                for (int i = 0; i < 12; i++) {
                    float an = PI2 * i / 12.f + t * 0.3f;
                    polygon(d, {P(an - 0.16f, 19.f), P(an, 26.f), P(an + 0.16f, 19.f)}, rgba(250, 196, 60));
                }
                disc(d, -15.f * k, 14.f * k, 6.f * k, rgba(72, 56, 116));
                disc(d, -16.5f * k, 15.5f * k, 2.f * k, rgba(112, 94, 160));
                break;
            case Fx::Gingerbread:
                for (int i = 0; i < 16; i++) {
                    float a0 = PI2 * i / 16.f + t * 0.5f, a1 = a0 + PI2 / 16.f;
                    d->drawSegment(P(a0, 19.f), P(a1, 19.f), 2.f * k, i % 2 ? rgba(236, 70, 86) : rgba(255, 250, 248));
                }
                candyCane(d, 13.f * k, 10.f * k, 1.f, 0.85f * k);
                break;
            case Fx::Crystal:
                for (int i = 0; i < 3; i++) {
                    float an = 0.45f + i * 0.45f;
                    float len = i == 1 ? 30.f : 26.f;
                    polygon(d, {P(an - 0.17f, 18.f), P(an, len), P(an + 0.17f, 18.f)}, i == 1 ? rgba(235, 238, 255) : rgba(165, 180, 252));
                }
                sparkle(d, -15.f * k, -13.f * k, (4.f + 2.f * std::sin(t * 3.f)) * k, rgba(255, 255, 255));
                break;
            default: break;
        }
    }

    // the opening effect, progress goes from 0 to 1
    void View::burst(float progress) {
        auto d = m_burst;
        d->clear();

        // flash at the very start
        ccColor3B tone = theme(m_theme).accent;
        if (progress < 0.18f) {
            bar(d, 0.f, 0.f, m_w, m_h, rgba(tone.r, tone.g, tone.b, 0.5f * (1.f - progress / 0.18f)));
        }

        // two older positions first: they make a trail behind everything that moves
        for (int i = 2; i >= 0; i--) {
            float p = progress - 0.028f * i;
            if (p < 0.f) continue;
            s_fade = i == 0 ? 1.f : i == 1 ? 0.45f : 0.2f;
            this->burstShapes(p);
        }
        s_fade = 1.f;
    }

    void View::burstShapes(float p) {
        auto d = m_burst;
        float w = m_w, h = m_h, cx = w / 2.f, cy = h / 2.f;
        float q = 1.f - (1.f - p) * (1.f - p);              // fast, then slow
        float f = p < 0.6f ? 1.f : (1.f - p) / 0.4f;        // fades at the end

        // a circle made of segments
        auto ring = [&](float x, float y, float r, float half, ccColor4F c) {
            if (r < 1.f) return;
            for (int i = 0; i < 40; i++) {
                float a0 = PI2 * i / 40.f, a1 = PI2 * (i + 1) / 40.f;
                line(d, x + r * std::cos(a0), y + r * std::sin(a0), x + r * std::cos(a1), y + r * std::sin(a1), half, c);
            }
        };

        switch (theme(m_theme).fx) {
            case Fx::None:
                for (int k = 0; k < 6; k++) {
                    float lp = p * 2.2f - k * 0.22f;
                    if (lp <= 0.f || lp >= 1.f) continue;
                    ccColor3B c = k % 3 == 0 ? m_c1 : k % 3 == 1 ? ccColor3B{255, 255, 255} : m_c2;
                    ring(cx, cy, lp * 270.f, 7.f * (1.f - lp), rgba(c.r, c.g, c.b, 1.f - lp * 0.6f));
                }
                for (int i = 0; i < 48; i++) {
                    float an = PI2 * i / 48.f + p * 3.f, r = q * (90.f + 150.f * rnd(i, 2));
                    disc(d, cx + r * std::cos(an), cy + r * std::sin(an), 4.f * f, i % 2 ? rgba(255, 255, 255, f) : rgba(m_c1.r, m_c1.g, m_c1.b, f));
                }
                break;
            case Fx::Stars:
                for (int i = 0; i < 56; i++) {
                    float lp = std::clamp(p * 1.5f - rnd(i, 4) * 0.5f, 0.f, 1.f);
                    if (lp <= 0.f) continue;
                    float go = 1.f - (1.f - lp) * (1.f - lp);
                    float an = PI2 * i / 56.f + rnd(i, 1) + go * 1.8f, r = go * (50.f + 210.f * rnd(i, 2));
                    float x = cx + r * std::cos(an), y = cy + r * std::sin(an);
                    float blink = 0.7f + 0.5f * std::sin(p * 30.f + i);
                    star(d, x, y, (3.f + 7.f * rnd(i, 3)) * blink, rgba(255, i % 3 ? 255 : 225, i % 3 ? 255 : 120, f));
                }
                // two shooting stars
                for (int k = 0; k < 2; k++) {
                    float x = -60.f + p * (w + 200.f) - k * 120.f, y = h - 20.f - p * 190.f - k * 40.f;
                    line(d, x - 60.f, y + 24.f, x, y, 1.6f, rgba(196, 181, 253, 0.7f * f));
                    star(d, x, y, 9.f, rgba(255, 255, 255, f));
                }
                break;
            case Fx::Galaxy:
                for (int i = 0; i < 120; i++) {
                    float r = (8.f + i * 2.1f) * std::sin(std::min(1.f, p * 1.15f) * 2.6f);
                    float an = i % 3 * PI2 / 3.f + i * 0.065f + p * 9.f;
                    disc(d, cx + r * std::cos(an), cy + r * 0.65f * std::sin(an), 1.5f + 3.f * rnd(i, 1) * f,
                        i % 2 ? rgba(240, 171, 252, f) : rgba(165, 180, 252, f));
                }
                break;
            case Fx::Aurora: {
                static const int C[3][3] = {{52, 211, 153}, {34, 211, 238}, {167, 139, 250}};
                for (int k = 0; k < 3; k++) {
                    float x0 = -120.f + wrap(p * 1.5f + k * 0.13f, 1.f) * (w + 240.f);
                    for (int i = 0; i < 18; i++) {
                        float y = i * h / 18.f;
                        float x = x0 + std::sin(i * 0.5f + k + p * 16.f) * 34.f;
                        line(d, x, y, x + 10.f, y + h / 18.f, 12.f, rgba(C[k][0], C[k][1], C[k][2], 0.28f * f));
                    }
                }
                break;
            }
            case Fx::Sunset: {
                float y = -50.f + q * (cy + 50.f);
                for (int i = 0; i < 16; i++) {
                    float an = PI2 * i / 16.f + p * 1.5f;
                    polygon(d, {ccp(cx, y), ccp(cx + 280.f * std::cos(an - 0.07f), y + 280.f * std::sin(an - 0.07f)),
                        ccp(cx + 280.f * std::cos(an + 0.07f), y + 280.f * std::sin(an + 0.07f))}, rgba(253, 224, 71, 0.22f * f));
                }
                disc(d, cx, y, 48.f, rgba(253, 224, 71, 0.8f * f));
                break;
            }
            case Fx::Sakura:
                for (int i = 0; i < 80; i++) {
                    float x = -40.f - 260.f * rnd(i, 1) + p * 760.f;
                    float y = rnd(i, 2) * h + std::sin(p * 7.f + i) * 22.f;
                    oval(d, x, y, 8.f, 4.f, p * 9.f + i, rgba(255, 210, 232, f), 10);
                }
                break;
            case Fx::Ocean: {
                float level = std::sin(p * 3.14159265f) * h * 0.85f;
                for (float x = 0.f; x < w; x += 12.f) {
                    float y1 = level + std::sin(x * 0.04f + p * 12.f) * 10.f, y2 = level + std::sin((x + 12.f) * 0.04f + p * 12.f) * 10.f;
                    polygon(d, {ccp(x, 0.f), ccp(x + 12.f, 0.f), ccp(x + 12.f, std::max(1.f, y2)), ccp(x, std::max(1.f, y1))}, rgba(14, 165, 233, 0.5f * f));
                    line(d, x, y1, x + 12.f, y2, 2.f, rgba(224, 242, 254, f));
                }
                for (int i = 0; i < 25; i++) disc(d, rnd(i, 1) * w, level * (0.4f + rnd(i, 2)), 3.f + 4.f * rnd(i, 3), rgba(186, 230, 253, 0.7f * f));
                break;
            }
            case Fx::Snow:
                for (int i = 0; i < 160; i++) {
                    float x = w + 300.f * rnd(i, 1) - p * (600.f + 500.f * rnd(i, 4));
                    float y = rnd(i, 2) * h - p * 60.f + std::sin(p * 13.f + i * 0.7f) * 26.f;
                    disc(d, x, y, 1.5f + 3.f * rnd(i, 3), rgba(255, 255, 255, f));
                }
                break;
            case Fx::Cyber:
                for (int i = 0; i < 22; i++) {
                    int step = static_cast<int>(p * 22.f);
                    float y = rnd(i, step) * h, len = 60.f + 220.f * rnd(i, step + 1);
                    float x = rnd(i, step + 2) * (w - len);
                    bar(d, x, y, len, 2.f + 9.f * rnd(i, step + 3), i % 2 ? rgba(103, 232, 249, 0.75f * f) : rgba(244, 63, 150, 0.75f * f));
                }
                break;
            case Fx::Matrix:
                for (int c = 0; c < 42; c++) {
                    float x = 6.f + c * (w - 12.f) / 41.f;
                    float head = h + 160.f - wrap(p * (500.f + 500.f * rnd(c, 1)) + rnd(c, 2) * 160.f, h + 320.f);
                    for (int k = 0; k < 14; k++) {
                        float y = head + k * 11.f;
                        if (y < 0.f || y > h) continue;
                        line(d, x, y - 3.5f, x, y + 3.5f, 1.3f, k == 0 ? rgba(220, 255, 230, f) : rgba(74, 222, 128, (1.f - k / 14.f) * f));
                    }
                }
                break;
            case Fx::Lava:
                for (int i = 0; i < 135; i++) {
                    // three eruptions one after another
                    float lp = p * 1.6f - (i % 3) * 0.3f;
                    if (lp <= 0.f || lp >= 1.f) continue;
                    float vx = (rnd(i, 1) - 0.5f) * 520.f, vy = 260.f + 420.f * rnd(i, 2);
                    float x = cx + vx * lp, y = vy * lp - 420.f * lp * lp;
                    disc(d, x, y, 2.f + 4.f * rnd(i, 3), i % 2 ? rgba(255, 140, 30, f) : rgba(255, 220, 60, f));
                }
                break;
            case Fx::Forest:
                for (int i = 0; i < 46; i++) {
                    float sx = rnd(i, 1) * w, sy = rnd(i, 2) * h;
                    float tx = cx + (rnd(i, 3) - 0.5f) * 90.f, ty = cy + (rnd(i, 4) - 0.5f) * 60.f;
                    float m = std::sin(p * 3.14159265f);
                    float swirl = p * 11.f + i;
                    float x = sx + (tx - sx) * m + std::cos(swirl) * 24.f, y = sy + (ty - sy) * m + std::sin(swirl) * 24.f;
                    disc(d, x, y, 9.f, rgba(190, 242, 100, 0.3f * f));
                    disc(d, x, y, 2.6f, rgba(236, 252, 203, f));
                }
                break;
            case Fx::Rain:
                for (int i = 0; i < 130; i++) {
                    float x = rnd(i, 1) * w + 30.f - p * 60.f;
                    float y = wrap(h * rnd(i, 2) - p * (700.f + 400.f * rnd(i, 3)), h + 30.f) - 15.f;
                    line(d, x, y, x + 7.f, y + 30.f, 1.1f, i % 3 ? rgba(103, 232, 249, f) : rgba(232, 121, 249, f));
                }
                break;
            case Fx::Synth: {
                float y = wrap(p * 2.f, 1.f) * h;
                bar(d, 0.f, std::max(0.f, y - 26.f), w, 26.f, rgba(232, 121, 249, 0.25f * f));
                line(d, 4.f, y, w - 4.f, y, 2.2f, rgba(255, 255, 255, f));
                for (int i = 0; i <= 14; i++) line(d, i * w / 14.f, 0.f, i * w / 14.f, y, 0.7f, rgba(232, 121, 249, f));
                for (int i = 0; i * 24.f < y; i++) line(d, 0.f, i * 24.f, w, i * 24.f, 0.7f, rgba(232, 121, 249, f));
                break;
            }
            case Fx::Thunder: {
                float flash = std::max(0.f, 1.f - p * 2.5f) + (p > 0.45f && p < 0.7f ? (0.7f - p) * 2.f : 0.f);
                if (flash > 0.f) bar(d, 0.f, 0.f, w, h, rgba(224, 242, 254, 0.55f * flash));
                for (int b = 0; b < 3; b++) {
                    float x = w * (0.22f + 0.28f * b), y = h;
                    for (int k = 0; k < 8; k++) {
                        // a new shape many times a second
                        float nx = x + (rnd(b * 13 + k, 5 + static_cast<int>(p * 24.f)) - 0.5f) * 56.f, ny = y - h / 8.f;
                        line(d, x, y, nx, ny, 5.f, rgba(186, 230, 253, 0.3f * f));
                        line(d, x, y, nx, ny, 1.6f, rgba(255, 255, 255, f));
                        x = nx;
                        y = ny;
                    }
                }
                break;
            }
            case Fx::Gold:
                for (int i = 0; i < 110; i++) {
                    float x = rnd(i, 1) * w + std::sin(p * 8.f + i) * 14.f;
                    float y = h + 20.f + 220.f * rnd(i, 4) - p * (380.f + 260.f * rnd(i, 2));
                    float turn = std::abs(std::cos(p * 14.f + i));
                    if (i % 3) {
                        oval(d, x, y, 1.f + 5.f * turn, 6.f, 0.f, rgba(253, 204, 50, f));
                    } else {
                        sparkle(d, x, y, 9.f, rgba(255, 244, 180, f));
                    }
                }
                break;
            case Fx::Ice: {
                float grow = std::min(1.f, p * 4.f);
                for (int i = 0; i < 30; i++) {
                    float blink = std::max(0.f, std::sin(p * 22.f + i * 2.f));
                    sparkle(d, rnd(i, 5) * w, rnd(i, 6) * h, 11.f * blink, rgba(255, 255, 255, f));
                }
                for (int i = 0; i < 44; i++) {
                    bool top = i % 2;
                    float x = (i / 2) * w / 21.f, len = grow * (30.f + 75.f * rnd(i, 1));
                    float y = top ? h : 0.f, dir = top ? -1.f : 1.f;
                    // the spikes break off and fall
                    if (p > 0.6f) y -= (p - 0.6f) * (p - 0.6f) * (900.f + 900.f * rnd(i, 3));
                    polygon(d, {ccp(x - 11.f, y), ccp(x + 11.f, y), ccp(x + (rnd(i, 2) - 0.5f) * 20.f, y + dir * (len + 1.f))}, rgba(224, 250, 254, 0.7f * f));
                }
                break;
            }
            case Fx::BloodMoon:
                for (int k = 0; k < 6; k++) {
                    float r = (p * 2.4f - k * 0.27f) * 250.f;
                    ring(cx, cy, r, 8.f, rgba(239, 68, 68, 0.45f * f));
                }
                // the moon beats like a heart
                disc(d, cx, cy, 30.f + 18.f * std::abs(std::sin(p * 12.f)), rgba(248, 113, 113, 0.75f * f));
                break;
            case Fx::Candy: {
                static const int C[5][3] = {{253, 224, 71}, {255, 255, 255}, {163, 230, 53}, {192, 132, 252}, {251, 113, 133}};
                for (int i = 0; i < 110; i++) {
                    float side = i % 2 ? 1.f : -1.f;
                    float vx = -side * (60.f + 300.f * rnd(i, 1)), vy = 180.f + 380.f * rnd(i, 2);
                    float x = (i % 2 ? w : 0.f) + vx * p, y = vy * p - 300.f * p * p;
                    float an = p * 15.f + i;
                    auto c = C[i % 5];
                    line(d, x - 4.f * std::cos(an), y - 4.f * std::sin(an), x + 4.f * std::cos(an), y + 4.f * std::sin(an), 2.2f, rgba(c[0], c[1], c[2], f));
                }
                break;
            }
            case Fx::Void:
                for (int k = 0; k < 7; k++) {
                    float lp = p * 2.f - k * 0.15f;
                    if (lp > 0.f && lp < 1.f) ring(cx, cy, (1.f - lp) * 280.f, 1.4f, rgba(255, 255, 255, lp));
                }
                if (p > 0.55f) line(d, cx - (p - 0.55f) * 460.f, cy, cx + (p - 0.55f) * 460.f, cy, 0.8f, rgba(255, 255, 255, f));
                break;
            case Fx::Rainbow:
                for (int k = 0; k < 7; k++) {
                    static const int C[7][3] = {{239, 68, 68}, {249, 115, 22}, {250, 204, 21}, {34, 197, 94}, {34, 211, 238}, {59, 130, 246}, {168, 85, 247}};
                    auto color = rgba(C[6 - k][0], C[6 - k][1], C[6 - k][2], 0.75f * f);
                    ring(0.f, 0.f, p * 620.f - k * 16.f, 8.f, color);
                    ring(w, h, (p - 0.25f) * 620.f - k * 16.f, 8.f, color);
                }
                break;
            case Fx::Christmas: {
                static const int C[4][3] = {{255, 90, 90}, {120, 255, 140}, {255, 235, 90}, {90, 220, 255}};
                for (int k = 0; k < 7; k++) {
                    float lp = (p - k * 0.09f) / 0.42f;
                    if (lp <= 0.f || lp >= 1.f) continue;
                    auto c = C[k % 4];
                    float bx = w * (0.12f + 0.76f * rnd(k, 1)), by = h * (0.35f + 0.5f * rnd(k, 2));
                    if (lp < 0.3f) {
                        // the rocket flies up first
                        float y = by * lp / 0.3f;
                        line(d, bx, y - 26.f, bx, y, 1.4f, rgba(255, 230, 150, 0.8f));
                        disc(d, bx, y, 3.f, rgba(255, 255, 255));
                        continue;
                    }
                    float e = (lp - 0.3f) / 0.7f;
                    float r = 85.f * (1.f - (1.f - e) * (1.f - e));
                    for (int i = 0; i < 24; i++) {
                        float an = PI2 * i / 24.f + k, drop = 40.f * e * e;
                        float x = bx + r * std::cos(an), y = by + r * std::sin(an) - drop;
                        line(d, bx + r * 0.6f * std::cos(an), by + r * 0.6f * std::sin(an) - drop, x, y, 1.1f, rgba(c[0], c[1], c[2], 1.f - e));
                        disc(d, x, y, 3.f, rgba(c[0], c[1], c[2], 1.f - e * 0.7f));
                    }
                }
                break;
            }
            case Fx::Eclipse: {
                float glow = std::sin(p * 3.14159265f);
                disc(d, cx, cy, 100.f, rgba(250, 196, 60, 0.18f * glow));
                for (int i = 0; i < 24; i++) {
                    float an = PI2 * i / 24.f + p * 4.f, len = 70.f + 110.f * rnd(i, 1) * glow * (0.7f + 0.3f * std::sin(p * 26.f + i));
                    polygon(d, {ccp(cx + 52.f * std::cos(an - 0.09f), cy + 52.f * std::sin(an - 0.09f)),
                        ccp(cx + len * std::cos(an), cy + len * std::sin(an)),
                        ccp(cx + 52.f * std::cos(an + 0.09f), cy + 52.f * std::sin(an + 0.09f))}, rgba(255, 210, 90, 0.8f * glow));
                }
                disc(d, cx, cy, 56.f, rgba(255, 236, 160, glow));
                disc(d, cx - 190.f + p * 380.f, cy, 53.f, rgba(26, 18, 56, std::min(1.f, glow * 1.6f)));
                break;
            }
            case Fx::Gingerbread:
                for (int i = 0; i < 16; i++) {
                    float x = (i + 0.5f) * w / 16.f;
                    float lp = std::max(0.f, p * 1.5f - rnd(i, 1) * 0.5f);
                    // falls and bounces once
                    float y = lp < 0.6f ? h - (h - 16.f) * (lp / 0.6f) * (lp / 0.6f)
                                        : 16.f + std::abs(std::sin((lp - 0.6f) * 6.f)) * 60.f * std::max(0.f, 1.2f - lp);
                    peppermint(d, x, y, 9.f + 6.f * rnd(i, 2), lp * 9.f + i);
                }
                if (f < 1.f) {
                    // melt into sugar at the end
                    for (int i = 0; i < 40; i++) disc(d, rnd(i, 3) * w, rnd(i, 4) * 60.f, 2.f, rgba(255, 255, 255, f));
                }
                break;
            case Fx::Crystal:
                for (int i = 0; i < 46; i++) {
                    float an = PI2 * rnd(i, 1) + q * 2.2f, r = q * (50.f + 210.f * rnd(i, 2));
                    float x = cx + r * std::cos(an), y = cy + r * std::sin(an);
                    float s = (7.f + 14.f * rnd(i, 3)) * f, turn = an + p * 16.f;
                    polygon(d, {ccp(x + s * std::cos(turn), y + s * std::sin(turn)),
                        ccp(x + s * 0.45f * std::cos(turn + 2.1f), y + s * 0.45f * std::sin(turn + 2.1f)),
                        ccp(x + s * 0.45f * std::cos(turn - 2.1f), y + s * 0.45f * std::sin(turn - 2.1f))},
                        i % 2 ? rgba(235, 238, 255, 0.9f * f) : rgba(165, 180, 252, 0.9f * f));
                }
                break;
            default: break;
        }
    }

}
