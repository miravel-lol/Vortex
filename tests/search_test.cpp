// g++ -std=c++20 tests/search_test.cpp -o t && ./t
#include <cassert>
#include <cstdio>
#include <vector>
#include "../.src/search.hpp"

// A toy cube: a jump lasts 100 steps; holding the button jumps again on landing.
// An orb gives one more jump to a press made while touching it.
struct Level {
	std::vector<int> spikes, ceilings, orbs;  // an orb covers 20 steps
	int end = 500;
};

static int run(std::vector<pathfinder::Press> const& presses, Level const& level, pathfinder::Trace& trace) {
	size_t p = 0;
	int air = 0;
	size_t usedPress = size_t(-1);
	trace.clear();
	for (int step = 0; step < level.end; step++) {
		while (p < presses.size() && step > presses[p].at + presses[p].hold) p++;
		bool held = p < presses.size() && step >= presses[p].at;
		bool orb = false;
		for (int o : level.orbs) orb = orb || (step >= o && step < o + 20);

		pathfinder::Sample s;
		s.x = static_cast<float>(step);
		s.y = static_cast<float>(air ? 100 - (air - 50) * (air - 50) / 25 : 0);
		s.velocity = static_cast<float>(air ? air - 50 : 0);
		s.free = air == 0 || orb;
		s.holds = orb;
		trace.push_back(s);

		if (held && air == 0) {
			air = 100;
			usedPress = p;
		} else if (held && orb && usedPress != p) {
			air = 100;
			usedPress = p;
		}
		bool up = air > 15 && air < 85;
		for (int sp : level.spikes) if (sp == step && !up) return step;
		for (int c : level.ceilings) if (c == step && air > 0) return step;
		if (air > 0) air--;
	}
	return level.end;
}

static bool solve(Level const& level, int& attempts) {
	pathfinder::Search search;
	pathfinder::Trace trace;
	for (attempts = 1; attempts < 300000; attempts++) {
		int died = run(search.presses(), level, trace);
		if (died == level.end) return true;
		if (!search.died(died, trace)) return false;
	}
	return false;
}

int main() {
	int n = 0;
	assert(solve({{}, {}, {}, 500}, n) && n == 1);

	assert(solve({{200, 500, 800, 1100}, {}, {}, 1400}, n));
	printf("four spikes: %d attempts\n", n);

	// the first working jump is too late for the second spike: needs going back
	assert(solve({{200, 290}, {}, {}, 600}, n));
	printf("close spikes: %d attempts\n", n);

	assert(solve({{200, 600}, {450}, {}, 900}, n));
	printf("with ceiling: %d attempts\n", n);

	// too wide for one jump: needs a second press on the orb
	assert(solve({{250, 300, 350}, {}, {260}, 600}, n));
	printf("orb: %d attempts\n", n);

	// only a single press step gets over both
	assert(solve({{200, 268}, {}, {}, 600}, n));
	printf("frame perfect: %d attempts\n", n);

	Level longLevel;
	for (int i = 0; i < 60; i++) longLevel.spikes.push_back(200 + i * 230 + (i % 3) * 20);
	longLevel.end = 200 + 60 * 230 + 200;
	assert(solve(longLevel, n));
	printf("60 spikes: %d attempts\n", n);

	assert(!solve({{200}, {200}, {}, 600}, n));
	printf("impossible level: gave up after %d attempts\n", n);
	puts("OK");
}
