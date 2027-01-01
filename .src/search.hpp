#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

// The Pathfinder's search, free of game code. It adds one press at a time: a press is kept
// when the attempt gets further than before, otherwise the next one is tried. When all
// presses before a death fail, it goes back and changes the previous one.
//
// Two things keep the number of attempts small:
//  - presses are only tried where they can change something (on the ground or on an orb),
//    which is known from the attempt that died;
//  - a press made from a state that already led nowhere is never tried again.
namespace pathfinder {
	struct Press {
		int at;    // physics step, 240 per second
		int hold;  // steps the button stays down
	};

	// the player right before a physics step
	struct Sample {
		float x = 0.f;
		float y = 0.f;
		float velocity = 0.f;  // vertical
		float speed = 0.f;
		std::uint16_t flags = 0;  // gravity, size and game mode
		bool free = false;   // a press here changes something
		bool holds = false;  // and how long the button stays down matters too
	};

	using Trace = std::vector<Sample>;  // indexed by physics step

	class Search {
	public:
		static constexpr int WINDOW = 240;  // presses are tried this long before a death
		static constexpr int MARGIN = 4;    // smaller gains are not progress
		static constexpr int TAP = 2;

		std::vector<Press> const& presses() const { return m_presses; }

		// the last attempt died at this step; false when there is nothing left to try
		bool died(int step, Trace const& trace) {
			if (m_nodes.empty() || step > m_nodes.back().death + MARGIN) {
				m_nodes.push_back({step, 0, this->candidates(step, trace)});
				m_presses.push_back({0, 0});
			} else {
				this->remember(m_nodes.back(), step);
				m_nodes.back().next++;
			}

			while (!m_nodes.empty()) {
				auto& node = m_nodes.back();
				for (; node.next < node.list.size(); node.next++) {
					auto const& candidate = node.list[node.next];
					auto known = m_known.find(candidate.key);
					if (known != m_known.end() && known->second <= node.death + MARGIN) continue;
					m_presses.back() = {candidate.at, candidate.hold};
					return true;
				}
				m_nodes.pop_back();
				m_presses.pop_back();
				if (!m_nodes.empty()) {
					// everything after this press has been tried
					this->remember(m_nodes.back(), EXHAUSTED);
					m_nodes.back().next++;
				}
			}
			return false;
		}

	private:
		static constexpr int EXHAUSTED = -1;

		struct Candidate {
			int at;
			int hold;
			std::uint64_t key;  // the state the press is made from, and its length
		};

		struct Node {
			int death;  // the press of this node has to get past this step
			std::size_t next;
			std::vector<Candidate> list;
		};

		// how far a press got; EXHAUSTED is never overwritten
		void remember(Node const& node, int reach) {
			auto [it, added] = m_known.try_emplace(node.list[node.next].key, reach);
			if (added || it->second == EXHAUSTED) return;
			it->second = reach == EXHAUSTED ? EXHAUSTED : std::max(it->second, reach);
		}

		static std::uint64_t key(Sample const& s, int at, int hold) {
			std::uint64_t hash = 1469598103934665603ull;
			for (long long value : {
				static_cast<long long>(at), static_cast<long long>(hold),
				std::llround(s.x * 10.f), std::llround(s.y * 10.f),
				std::llround(s.velocity * 100.f), std::llround(s.speed * 100.f),
				static_cast<long long>(s.flags)
			}) {
				hash ^= static_cast<std::uint64_t>(value);
				hash *= 1099511628211ull;
			}
			return hash;
		}

		// what to try before this death, the most likely presses first
		std::vector<Candidate> candidates(int death, Trace const& trace) const {
			int earliest = 0;
			if (!m_presses.empty()) {
				auto const& before = m_presses.back();
				earliest = before.at + before.hold + 1;
			}
			earliest = std::max(earliest, death - WINDOW);

			std::vector<Candidate> list;
			auto add = [&](int offset, std::initializer_list<int> holds, bool needsHold) {
				for (int at = death - offset; at >= earliest; at -= 2) {
					bool free = false;
					bool matters = false;
					// one step to each side: the game may accept the press a step apart
					for (int i = std::max(at - 1, 0); i <= at + 1 && i < static_cast<int>(trace.size()); i++) {
						free = free || trace[i].free;
						matters = matters || trace[i].holds;
					}
					if (!free || (needsHold && !matters)) continue;
					Sample state = at < static_cast<int>(trace.size()) ? trace[at] : Sample{};
					for (int hold : holds) {
						if (hold != TAP && !matters) continue;
						list.push_back({at, hold, key(state, at, hold)});
					}
				}
			};
			add(1, {TAP, 48}, false);
			add(1, {12, 24, 120}, true);
			add(2, {TAP, 48}, false);  // the steps in between, for frame perfect presses
			return list;
		}

		std::vector<Node> m_nodes;
		std::vector<Press> m_presses;
		std::unordered_map<std::uint64_t, int> m_known;
	};
}
