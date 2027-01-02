// g++ -std=c++20 -O2 tests/search_test.cpp -o t && ./t
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include "../.src/search.hpp"

using pathfinder::Action;
using pathfinder::Mode;

// A toy game. Cube: a jump lasts 100 steps, holding jumps again on landing, and an orb gives
// one more jump to a new press. Ship, wave and UFO fly between floor 0 and ceiling 300.
// the gap a flying player must be in; along a D block the wave slides instead of dying
struct Wall { int from, to; float low, high; bool dBlock = false; };
struct Level {
	std::vector<int> spikes, ceilings, orbs;  // an orb covers 20 steps
	int end = 500;
	int flyFrom = -1, flyTo = -1;
	Mode mode = Mode::Ship;
	std::vector<Wall> walls;
};

// returns the step of death, level.end on success, or -1 - step when given up
// the game's state, what a checkpoint keeps
struct Game {
	int air = 0;
	float y = 150.f, vy = 0.f;
	bool wasHeld = false, used = false, sliding = false;
};

// plays from step `from`; `saved` is called before every step
template <class Save>
static int play(pathfinder::Search& search, Level const& level, Game game, int from, Save saved, int& steps) {
	auto& [air, y, vy, wasHeld, used, sliding] = game;
	search.begin(from);
	for (int step = from; step < level.end; step++) {
		saved(step, game);
		steps++;
		bool flying = step >= level.flyFrom && step < level.flyTo;
		bool orb = false;
		for (int o : level.orbs) orb = orb || (step >= o && step < o + 20);

		pathfinder::Sample s;
		s.x = static_cast<float>(step);
		if (flying) {
			s.mode = level.mode;
			s.y = y;
			s.velocity = vy;
			if (sliding) s.flags |= 1 << 9;
			// a D block coming up: its surface is the edge of the gap
			for (auto const& w : level.walls) {
				if (w.dBlock && step >= w.from - 100 && step < w.to) s.slide = 1;
			}
		} else {
			s.y = static_cast<float>(air ? 100 - (air - 50) * (air - 50) / 25 : 0);
			s.velocity = static_cast<float>(air ? air - 50 : 0);
			s.free = air == 0 || orb;
			s.holds = orb;
		}
		auto action = search.step(step, s);
		if (action == Action::GiveUp) return -1 - step;
		bool held = action == Action::Down;
		bool click = held && !wasHeld;
		wasHeld = held;

		if (flying) {
			if (level.mode == Mode::Ship) {
				vy = std::clamp(vy + (held ? 0.018f : -0.016f), -1.4f, 1.6f);
			} else if (level.mode == Mode::Wave) {
				vy = held ? 1.3f : -1.3f;
			} else {
				vy = click ? 1.8f : std::max(vy - 0.022f, -1.6f);
			}
			y += vy;
			if (y < 0.f) { y = 0.f; vy = 0.f; }
			if (y > 300.f) { y = 300.f; vy = 0.f; }
			sliding = false;
			for (auto const& w : level.walls) {
				if (step < w.from || step >= w.to || (y >= w.low && y <= w.high)) continue;
				if (!w.dBlock) return step;
				y = std::clamp(y, w.low, w.high);
				sliding = true;
			}
			continue;
		}
		if (click) used = false;
		if (held && air == 0) { air = 100; used = true; }
		else if (held && orb && !used) { air = 100; used = true; }
		bool up = air > 15 && air < 85;
		for (int sp : level.spikes) if (sp == step && !up) return step;
		for (int c : level.ceilings) if (c == step && air > 0) return step;
		if (air > 0) air--;
	}
	return level.end;
}



static int run(pathfinder::Search& search, Level const& level) {
	int steps = 0;
	return play(search, level, Game{}, 0, [](int, Game const&) {}, steps);
}

static bool solve(Level const& level, int& attempts) {
	pathfinder::Search search;
	for (attempts = 1; attempts < 100000; attempts++) {
		int result = run(search, level);
		if (result == level.end) return true;
		if (!(result < 0 ? search.gaveUp() : search.died(result))) return false;
	}
	return false;
}

// the same with checkpoints, as the mod does it; `error` spoils every restore
static bool solveFast(Level const& level, int error, int& attempts, int& steps) {
	pathfinder::Search search;
	pathfinder::Checkpoints marks;
	std::vector<Game> games;
	steps = 0;
	for (attempts = 1; attempts < 100000; attempts++) {
		Game game;
		int from = 0;
		if (!marks.full()) {
			for (int n = marks.discard(search.changed()); n > 0; n--) games.pop_back();
			from = marks.last();
		}
		if (from == 0) {
			marks.clear();
			games.clear();
		} else {
			game = games.back();
			if (game.air > 0) game.air = std::max(1, game.air - error);
			game.y += static_cast<float>(error);
		}
		bool wasHeld = false;
		int result = play(search, level, game, from, [&](int step, Game const& g) {
			if (!wasHeld && !g.wasHeld && marks.wants(step)) {
				if (marks.add(step)) games.erase(games.begin());
				games.push_back(g);
			}
			wasHeld = g.wasHeld;
		}, steps);

		int reached = result < 0 ? -1 - result : result;
		if (search.diverged() >= 0 && result != level.end) {
			marks.ban(search.diverged());
			games.clear();
			search.forget(search.diverged());
			continue;
		}
		if (result == level.end) {
			if (from == 0) return true;
			marks.askFull();
			continue;
		}
		bool more = result < 0 ? search.gaveUp() : search.died(result);
		marks.finished(from == 0, 100.f * reached / level.end);
		if (!more) {
			if (marks.off()) return false;
			marks.turnOff();
			games.clear();
			search = pathfinder::Search();
		}
	}
	return false;
}

static Level flight(Mode mode, std::vector<Wall> walls, int end) {
	Level level;
	level.end = end;
	level.flyFrom = 100;
	level.flyTo = end - 100;
	level.mode = mode;
	level.walls = walls;
	return level;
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

	// a stopped search still has its furthest path
	pathfinder::Search stopped;
	Level two{{200, 500}, {}, {}, 800};
	int furthest = 0;
	for (int i = 0; i < 12; i++) {
		int result = run(stopped, two);
		furthest = std::max(furthest, result);
		if (result == two.end) break;
		stopped.died(result);
	}
	auto kept = stopped.best();
	assert(furthest > 200 && !kept.empty());

	assert(!solve({{200}, {200}, {}, 600}, n));
	printf("impossible level: gave up after %d attempts\n", n);

	// a winding corridor, gaps 70 high
	std::vector<Wall> walls;
	float middle[] = {150, 210, 230, 140, 70, 90, 200, 160, 60, 150};
	for (int i = 0; i < 10; i++) walls.push_back({300 + i * 250, 340 + i * 250, middle[i] - 35, middle[i] + 35});
	for (auto [mode, name] : {std::pair{Mode::Ship, "ship"}, {Mode::Wave, "wave"}, {Mode::Ufo, "ufo"}}) {
		assert(solve(flight(mode, walls, 2900), n));
		printf("%s corridor: %d attempts\n", name, n);
	}

	// gaps 12 high: the wave has to look closer where it gets stuck
	std::vector<Wall> narrow;
	for (int i = 0; i < 10; i++) narrow.push_back({300 + i * 250, 360 + i * 250, middle[i] - 6, middle[i] + 6});
	assert(solve(flight(Mode::Wave, narrow, 2900), n));
	printf("narrow wave: %d attempts\n", n);

	// D blocks: the wave holds and slides along them instead of clicking
	std::vector<Wall> slides;
	for (int i = 0; i < 8; i++) slides.push_back({300 + i * 200, 480 + i * 200, 40, 220, true});
	pathfinder::Search slider;
	int steps = 0;
	Level dLevel = flight(Mode::Wave, slides, 2100);
	assert(play(slider, dLevel, Game{}, 0, [](int, Game const&) {}, steps) == dLevel.end);
	// the D blocks last from step 300 to 1880: one long press over all of them
	int longest = 0;
	for (auto const& p : slider.presses()) longest = std::max(longest, p.hold);
	printf("D blocks: longest press %d steps\n", longest);
	assert(longest > 1500);

	// cube, ship, cube
	Level mixed = flight(Mode::Ship, {{600, 640, 180, 250}, {900, 940, 50, 120}}, 1800);
	mixed.flyFrom = 400;
	mixed.flyTo = 1200;
	mixed.spikes = {200, 1500};
	assert(solve(mixed, n));
	printf("cube and ship: %d attempts\n", n);

	// checkpoints: the same answers with far fewer steps played, and with restores that are off
	Level cube = longLevel;
	Level ship = flight(Mode::Ship, walls, 2900);
	for (auto [level, name] : {std::pair{cube, "60 spikes"}, {ship, "ship"}, {mixed, "cube and ship"}}) {
		pathfinder::Search plain;
		int whole = 0, tries = 1;
		for (; tries < 100000; tries++) {
			int result = play(plain, level, Game{}, 0, [](int, Game const&) {}, whole);
			if (result == level.end) break;
			result < 0 ? plain.gaveUp() : plain.died(result);
		}
		for (int error : {0, 7}) {
			int steps = 0;
			assert(solveFast(level, error, n, steps));
			printf("%s, restore off by %d: %d attempts, %d steps (without checkpoints %d)\n", name, error, n, steps, whole);
		}
	}

	// a wall with no gap in flight
	assert(!solve(flight(Mode::Ship, {{400, 420, 200, 100}}, 800), n));
	printf("impossible flight: not solved in %d attempts\n", n);
	puts("OK");
}
