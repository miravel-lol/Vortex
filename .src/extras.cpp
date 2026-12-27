// Rainbow icon and switches that remove extra effects.
#include <Geode/Geode.hpp>
#include <Geode/modify/CCCircleWave.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <chrono>
#include <cmath>

using namespace geode::prelude;

namespace {
	// an option of the menu, only while a level is open
	bool inLevel(char const* key) {
		return PlayLayer::get() && Mod::get()->getSavedValue<bool>(key, false);
	}

	// bright color for a hue from 0 to 1
	ccColor3B hueColor(float hue) {
		hue -= std::floor(hue);
		auto channel = [hue](float shift) {
			float h = hue + shift;
			h -= std::floor(h);
			float v = std::abs(h * 6.f - 3.f) - 1.f;
			v = v < 0.f ? 0.f : (v > 1.f ? 1.f : v);
			return static_cast<GLubyte>(v * 255.f);
		};
		return ccColor3B{channel(0.f), channel(2.f / 3.f), channel(1.f / 3.f)};
	}
}

class $modify(VortexParticles, CCParticleSystemQuad) {
	void draw() {
		if (inLevel("opt-no-particles")) return;
		CCParticleSystemQuad::draw();
	}
};

class $modify(VortexCircles, CCCircleWave) {
	void draw() {
		if (inLevel("opt-no-effects")) return;
		CCCircleWave::draw();
	}
};

class $modify(VortexScreen, GJBaseGameLayer) {
	void shakeCamera(float duration, float strength, float interval) {
		if (inLevel("opt-no-shake")) return;
		GJBaseGameLayer::shakeCamera(duration, strength, interval);
	}

	void lightningFlash(CCPoint from, CCPoint to, ccColor3B color, float lineWidth, float duration, int displacement, bool flash, float opacity) {
		if (inLevel("opt-no-effects")) return;
		GJBaseGameLayer::lightningFlash(from, to, color, lineWidth, duration, displacement, flash, opacity);
	}
};

// Objects that pulse with the music keep their normal size.
class $modify(VortexPulse, GameObject) {
	void setRScale(float scale) {
		if (m_usesAudioScale && inLevel("opt-no-pulse")) scale = 1.f;
		GameObject::setRScale(scale);
	}
};

class $modify(VortexPlayerFx, PlayerObject) {
	void playDeathEffect() {
		if (inLevel("opt-no-death")) return;
		PlayerObject::playDeathEffect();
	}

	void spawnPortalCircle(ccColor3B color, float startRadius) {
		if (inLevel("opt-no-effects")) return;
		PlayerObject::spawnPortalCircle(color, startRadius);
	}
};

class $modify(VortexRainbow, PlayLayer) {
	struct Fields {
		bool painted = false;
		// colors the players had before the rainbow
		ccColor3B first[2];
		ccColor3B second[2];
		ccColor3B wave[2];
		ccColor3B trail[2];
	};

	void postUpdate(float dt) {
		PlayLayer::postUpdate(dt);

		bool on = Mod::get()->getSavedValue<bool>("opt-rainbow", false);
		if (!on && !m_fields->painted) return;

		PlayerObject* players[2] = {m_player1, m_player2};

		if (on) {
			if (!m_fields->painted) {
				for (int i = 0; i < 2; i++) {
					auto p = players[i];
					if (!p) continue;
					m_fields->first[i] = p->m_playerColor1;
					m_fields->second[i] = p->m_playerColor2;
					if (p->m_waveTrail) m_fields->wave[i] = p->m_waveTrail->getColor();
					if (p->m_regularTrail) m_fields->trail[i] = p->m_regularTrail->getColor();
				}
				m_fields->painted = true;
			}

			// real time, so speedhack does not change the speed of the colors
			double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
			float hue = static_cast<float>(std::fmod(now * 0.25, 1.0));

			for (int i = 0; i < 2; i++) {
				auto p = players[i];
				if (!p) continue;
				float h = hue + 0.5f * static_cast<float>(i);
				this->paint(p, hueColor(h), hueColor(h + 0.33f), hueColor(h), hueColor(h));
			}
		} else {
			m_fields->painted = false;
			for (int i = 0; i < 2; i++) {
				auto p = players[i];
				if (!p) continue;
				this->paint(p, m_fields->first[i], m_fields->second[i], m_fields->wave[i], m_fields->trail[i]);
			}
		}
	}

	void paint(PlayerObject* p, ccColor3B first, ccColor3B second, ccColor3B wave, ccColor3B trail) {
		p->setColor(first);
		p->setSecondColor(second);
		p->updateGlowColor();
		if (p->m_waveTrail) p->m_waveTrail->setColor(wave);
		if (p->m_regularTrail) p->m_regularTrail->setColor(trail);
	}
};
