#pragma once

#include <vector>

// The Pathfinder's search, free of game code. It adds one press at a time: a press is kept
// when the attempt gets further than before, otherwise the next one is tried. When all
// presses before a death fail, it goes back and changes the previous one.
namespace pathfinder {
	struct Press {
		int at;    // physics step, 240 per second
		int hold;  // steps the button stays down
	};

	class Search {
	public:
		static constexpr int BACK = 60;    // press times tried before a death
		static constexpr int STRIDE = 2;   // steps between them
		static constexpr int MARGIN = 4;   // smaller gains are not progress
		static constexpr int TAP = 2;
		static constexpr int LONG_HOLD = 48;

		std::vector<Press> const& presses() const { return m_presses; }

		// the last attempt died at this step; false when there is nothing left to try
		bool died(int step) {
			if (m_nodes.empty() || step > m_nodes.back().death + MARGIN) {
				m_nodes.push_back({step, 0});
				m_presses.push_back({0, 0});
			} else {
				m_nodes.back().next++;
			}

			while (!m_nodes.empty()) {
				auto& node = m_nodes.back();
				int earliest = 0;
				if (m_presses.size() > 1) {
					auto const& before = m_presses[m_presses.size() - 2];
					earliest = before.at + before.hold + 1;
				}
				for (; node.next < BACK * 2; node.next++) {
					int at = node.death - 1 - (node.next / 2) * STRIDE;
					if (at < earliest) continue;
					m_presses.back() = {at, node.next % 2 ? LONG_HOLD : TAP};
					return true;
				}
				m_nodes.pop_back();
				m_presses.pop_back();
				if (!m_nodes.empty()) m_nodes.back().next++;
			}
			return false;
		}

	private:
		struct Node {
			int death;  // the press of this node has to get past this step
			int next;   // number of the press being tried
		};
		std::vector<Node> m_nodes;
		std::vector<Press> m_presses;
	};
}
