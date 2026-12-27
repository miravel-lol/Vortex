#pragma once

#include <string>
#include <vector>

// Vortex macro bot: records the clicks of an attempt and plays them back.
namespace macro {
	bool isRecording();
	bool isPlaying();
	// true when the bot has clicked during the current attempt
	bool usedThisAttempt();

	void setRecording(bool on);
	// returns false when there is nothing to play
	bool setPlaying(bool on);

	// short text for the menu
	std::string status();

	// both return a message to show to the player
	std::string save();
	std::string load(std::string const& name);

	// turns a GDR file (.gdr, .gdr.json, .gdr2) into a .vrtx macro and loads it;
	// "path" is UTF-8; returns a message to show to the player
	std::string importGdr(std::string const& path);

	// both work on a saved file and return a message to show to the player;
	// rename keeps only Latin letters, digits, spaces, "-" and "_"
	std::string rename(std::string const& from, std::string const& to);
	std::string remove(std::string const& name);

	// names of saved macros, sorted
	std::vector<std::string> list();

	void onLevelComplete();
}
