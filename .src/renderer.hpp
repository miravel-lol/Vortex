#pragma once

#include <string>

// Turns a macro replay into an .mp4 video (Android).
namespace renderer {
	// false on platforms without an encoder yet
	bool available();
	bool isRendering();

	int height();
	void cycleHeight();
	int fps();
	void cycleFps();
	bool sound();
	void toggleSound();

	// the render starts when the level continues; returns an error or ""
	std::string request();
	// called once per frame by the speedhack hook: the time step to use, 0 when idle
	float beforeFrame();
	void afterFrame();
	// true while the render still needs the finished level on screen
	bool holdCompletion();

	// the newest video as a path (UTF-8), "" when there is none
	std::string lastVideo();
}
