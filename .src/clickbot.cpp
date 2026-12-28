#include "clickbot.hpp"
#include "click_sounds.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/fmod/fmod.hpp>

#include <algorithm>
#include <cstdlib>

using namespace geode::prelude;

namespace {
    // which buttons are held, so a sound plays only when something changes
    bool s_held[4] = {};

    // The sounds go straight to FMOD from memory, apart from the game's own effects
    FMOD::System* s_system = nullptr;
    FMOD::Sound* s_sounds[clicksounds::COUNT][4] = {};

    void play(bool down) {
        auto engine = FMODAudioEngine::sharedEngine();
        if (!engine || !engine->m_system) return;
        // if the game restarted its audio, the loaded sounds are gone with it
        if (s_system != engine->m_system) {
            s_system = engine->m_system;
            for (auto& pack : s_sounds) {
                for (auto& sound : pack) sound = nullptr;
            }
        }

        int pack = clickbot::pack();
        int slot = down ? std::rand() % 3 : 3;
        auto& sound = s_sounds[pack][slot];
        if (!sound) {
            auto const& p = clicksounds::PACKS[pack];
            auto const& source = slot < 3 ? p.press[slot] : p.release;
            FMOD_CREATESOUNDEXINFO info = {};
            info.cbsize = sizeof(info);
            info.length = source.size;
            auto result = s_system->createSound(
                reinterpret_cast<char const*>(source.data),
                FMOD_OPENMEMORY | FMOD_CREATESAMPLE | FMOD_2D | FMOD_LOOP_OFF,
                &info, &sound
            );
            if (result != FMOD_OK) {
                sound = nullptr;
                log::error("Vortex: cannot load a click sound, FMOD error {}", static_cast<int>(result));
                return;
            }
        }

        // started paused, so the volume is set before the first sample is heard
        FMOD::Channel* channel = nullptr;
        if (s_system->playSound(sound, nullptr, true, &channel) != FMOD_OK || !channel) return;
        channel->setVolume(static_cast<float>(clickbot::volume()) * 0.15f);
        channel->setPaused(false);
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
