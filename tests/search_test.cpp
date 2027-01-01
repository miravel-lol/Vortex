// g++ -std=c++20 tests/search_test.cpp -o t && ./t
#include <cassert>
#include <cstdio>
#include <vector>
#include "../.src/search.hpp"

// A toy cube: a jump lasts 100 steps; holding the button jumps again on landing.
static int run(std::vector<pathfinder::Press> const& presses, std::vector<int> const& spikes,
	std::vector<int> const& ceilings, int end) {
	size_t p = 0;
	int air = 0;
	for (int step = 0; step < end; step++) {
		while (p < presses.size() && step > presses[p].at + presses[p].hold) p++;
		bool held = p < presses.size() && step >= presses[p].at;
		if (air == 0 && held) air = 100;
		bool up = air > 15 && air < 85;
		for (int s : spikes) if (s == step && !up) return step;
		for (int c : ceilings) if (c == step && air > 0) return step;
		if (air > 0) air--;
	}
	return end;
}

static bool solve(std::vector<int> spikes, std::vector<int> ceilings, int end, int& attempts) {
	pathfinder::Search search;
	for (attempts = 1; attempts < 200000; attempts++) {
		int died = run(search.presses(), spikes, ceilings, end);
		if (died == end) return true;
		if (!search.died(died)) return false;
	}
	return false;
}

int main() {
	int n = 0;
	assert(solve({}, {}, 500, n) && n == 1);
	assert(solve({200, 500, 800, 1100}, {}, 1400, n));
	printf("four spikes: %d attempts\n", n);
	// the first working jump is too late for the second spike: needs going back
	assert(solve({200, 290}, {}, 600, n));
	printf("close spikes: %d attempts\n", n);
	assert(solve({200, 600}, {450}, 900, n));
	printf("with ceiling: %d attempts\n", n);
	assert(!solve({200}, {200}, 600, n));
	printf("impossible level: gave up after %d attempts\n", n);
	puts("OK");
}
