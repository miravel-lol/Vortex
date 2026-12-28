#include "clickbot.hpp"
#include "click_sounds.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <cstdlib>
#include <span>
#include <string>

using namespace geode::prelude;

namespace {
    // which buttons are held, so a sound plays only when something changes
    bool s_held[4] = {};

    // The game plays sounds from files, so the chosen one is written out first.
    std::string soundFile(int pack, int slot) {
        // written once per game launch, so an old file can never stay behind
        static bool written[clicksounds::COUNT][4] = {};

        auto const& p = clicksounds::PACKS[pack];
        auto const& sound = slot < 3 ? p.press[slot] : p.release;

        auto path = Mod::get()->getSaveDir() / fmt::format("click-{}-{}.mp3", p.file, slot);
        if (!written[pack][slot]) {
            auto result = file::writeBinary(path, std::span<uint8_t const>(sound.data, sound.size));
            if (result.isErr()) {
                log::error("Vortex: cannot write a click sound");
                return "";
            }
            written[pack][slot] = true;
        }
        return path.string();
    }

    void play(bool down) {
        int slot = down ? std::rand() % 3 : 3;
        std::string path = soundFile(clickbot::pack(), slot);
        if (path.empty()) return;
        float volume = static_cast<float>(clickbot::volume()) / 10.f;
        FMODAudioEngine::sharedEngine()->playEffect(path, 1.f, 0.f, volume);
    }
}

namespace clickbot {
    int packCount() {
        return clicksounds::COUNT;
    }

    char const* packName(int index) {
        return clicksounds::PACKS[std::clamp(index, 0, clicksounds::COUNT - 1)].name;
    }

    int pack() {
        return std::clamp(Mod::get()->getSavedValue<int>("click-pack", 8), 0, clicksounds::COUNT - 1);
    }

    void setPack(int index) {
        Mod::get()->setSavedValue<int>("click-pack", (index % clicksounds::COUNT + clicksounds::COUNT) % clicksounds::COUNT);
    }

    int volume() {
        return std::clamp(Mod::get()->getSavedValue<int>("click-volume", 10), 1, 10);
    }

    void setVolume(int value) {
        Mod::get()->setSavedValue<int>("click-volume", std::clamp(value, 1, 10));
    }

    void test(bool down) {
        play(down);
    }
}

class $modify(ClickbotLayer, GJBaseGameLayer) {
    static void onModify(auto& self) {
        // after the macro bot, which drops the player's own clicks while it plays
        (void)self.setHookPriority("GJBaseGameLayer::handleButton", Priority::Late);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);

        auto play_ = PlayLayer::get();
        if (!isPlayer1 || button < 1 || button > 3) return;
        if (!play_ || static_cast<GJBaseGameLayer*>(play_) != this) return;
        if (s_held[button] == down) return;
        s_held[button] = down;

        if (Mod::get()->getSavedValue<bool>("opt-clickbot", false)) play(down);
    }
};

class $modify(ClickbotPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        for (bool& held : s_held) held = false;
        return PlayLayer::init(level, dontCreateObjects);
    }
};
