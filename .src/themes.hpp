#pragma once

#include <Geode/Geode.hpp>

// Menu themes: the animated background of the window and the decorations on its frame.
namespace themes {

    // theme 0 is "Custom": the two colors chosen in Settings
    int count();
    char const* name(int index);
    // the saved theme
    int current();
    void save(int index);
    // color of the tile frames
    cocos2d::ccColor3B accent(int index);

    // draws the floating button in the style of a theme, around the point (0, 0)
    void badge(cocos2d::CCDrawNode* draw, int index, float radius, float time);

    // The node itself is the background, clipped to the window shape.
    // front() holds the decorations and has to be added above the buttons.
    class View : public cocos2d::CCNode {
    public:
        static View* create(float width, float height);

        cocos2d::CCNode* front();
        void show(int index, cocos2d::ccColor3B custom1, cocos2d::ccColor3B custom2, bool animated);
        // dt must not be affected by the speedhack
        void tick(float dt);
        // plays the opening effect of the shown theme once
        void open();

    private:
        float m_w = 0.f;
        float m_h = 0.f;
        float m_time = 0.f;
        float m_wait = 0.f;
        float m_opened = -1.f;  // seconds since open(), -1 when nothing plays
        cocos2d::CCDrawNode* m_burst = nullptr;
        int m_theme = 0;
        bool m_animated = true;
        cocos2d::ccColor3B m_c1 = {0, 0, 0};
        cocos2d::ccColor3B m_c2 = {0, 0, 0};

        cocos2d::CCLayerGradient* m_gradA = nullptr;
        cocos2d::CCLayerGradient* m_gradB = nullptr;
        cocos2d::CCLayerGradient* m_sheen = nullptr;
        cocos2d::CCLayerColor* m_dim = nullptr;
        cocos2d::CCDrawNode* m_fx = nullptr;
        geode::Ref<cocos2d::CCNode> m_front;
        cocos2d::CCDrawNode* m_decor = nullptr;

        bool setup(float width, float height);
        void gradient();
        void effect();
        void decorate();
        void burst(float progress);
        void burstShapes(float p);
    };

}
