// Test tool for finding a crash: the mod setting "test-off" removes a group of
// Vortex's hooks while the game starts.

#include <Geode/Geode.hpp>

#include <string>
#include <string_view>
#include <vector>

using namespace geode::prelude;

$on_mod(Loaded) {
	auto choice = Mod::get()->getSettingValue<std::string>("test-off");
	if (choice == "nothing") return;

	std::vector<std::string_view> classes;
	if (choice == "menu") classes = {"CCDirector::", "CCScheduler::", "PauseLayer::"};
	if (choice == "level") classes = {"PlayLayer::"};
	if (choice == "gamelayer") classes = {"GJBaseGameLayer::"};
	if (choice == "objects") {
		classes = {
			"GameObject::", "PlayerObject::", "CheckpointObject::", "HardStreak::",
			"CCParticleSystemQuad::", "CCCircleWave::"
		};
	}

	int off = 0;
	for (auto hook : Mod::get()->getHooks()) {
		std::string name(hook->getDisplayName());
		bool wanted = choice == "everything";
		for (auto part : classes) {
			if (name.find(part) != std::string::npos) wanted = true;
		}
		if (!wanted) continue;
		if (hook->disable().isOk()) {
			off++;
			log::info("Test: switched off {}", name);
		}
	}
	log::info("Test \"{}\": {} hooks switched off", choice, off);
}
