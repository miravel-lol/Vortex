#pragma once

#include <string>

// Hitbox trail, best-attempt ghost, smart StartPos, auto checkpoints,
// click display, level statistics and TPS bypass.
namespace features {
	// physics steps per second; 240 is the normal game
	int tps();
	void cycleTps();
	// true when more than 240 steps were used during the current attempt
	bool usedTpsThisAttempt();

	// seconds between auto checkpoints in practice, 0 is off
	float autoCheckpointDelay();
	void cycleAutoCheckpoint();

	struct Stats {
		int deaths = 0;
		int completes = 0;
		double seconds = 0.0;
		float best = 0.f;     // percent, only full attempts in normal mode
		int bins[20] = {};    // deaths by 5 percent
	};

	// statistics of the level that was played last
	Stats const& stats();
	// its name, empty before any level was opened
	std::string statsName();
	void resetStats();
}
