#pragma once

// Frame stepper: freezes the level and moves it one physics step at a time.
namespace stepper {
	// the level is standing still right now
	bool isFrozen();
	// true when the level was frozen at least once during the current attempt
	bool usedThisAttempt();
}
