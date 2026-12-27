#pragma once

// Clickbot: plays a keyboard sound on every press and release in a level.
namespace clickbot {
    int packCount();
    char const* packName(int index);
    int pack();
    void setPack(int index);
    // 1 to 10
    int volume();
    void setVolume(int value);
    // one press and release, to hear the chosen keyboard
    void test(bool down);
}
