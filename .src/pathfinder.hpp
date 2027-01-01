#pragma once

#include <string>

// Pathfinder (experimental): looks for a way through a level by trying presses, playing
// every attempt with the macro bot. Nothing it completes is saved as a completion.
namespace pathfinder {
	bool isRunning();
	// both return a message to show to the player
	std::string start();
	std::string stop();
	// short text for the menu
	std::string status();
	// the level was passed: saves the macro and ends the search
	void onLevelComplete();
}
