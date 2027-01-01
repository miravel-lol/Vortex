#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// The Pathfinder's search, free of game code. Attempts are played from the start; before
// every physics step the search says whether the button is down.
//
// On the ground (cube, ball, robot, spider) it adds one press at a time: a press is kept
// when the attempt gets further than before, otherwise the next one is tried. Presses are
// only tried where they can change something, and never again from a state that led nowhere.
//
// In flight (ship, wave, UFO, swing) time is cut into short slots. Each slot is "press" or
// "don't"; a first guess keeps the height the section was entered at. After a death the
// last slot that still has its other choice is changed. States whose both choices failed
// are remembered, and an attempt that reaches one is given up at once.
//
// When all choices of a slot or a press fail, the search goes back to the one before it.
namespace pathfinder {
	struct Press {
		int at;    // physics step, 240 per second
		int hold;  // steps the button stays down
	};

	enum class Mode { Ground, Ship, Wave, Ufo, Swing };

	// the player right before a physics step
	struct Sample {
		float x = 0.f;
		float y = 0.f;
		float velocity = 0.f;  // vertical
		float speed = 0.f;
		std::uint16_t flags = 0;  // bit 0: gravity is upside down; the rest: size and game mode
		Mode mode = Mode::Ground;
		bool free = false;   // on the ground: a press here changes something
		bool holds = false;  // and how long the button stays down matters too
	};

	enum class Action { Up, Down, GiveUp };

	class Search {
	public:
		static constexpr int WINDOW = 240;  // presses are tried this long before a death
		static constexpr int MARGIN = 4;    // smaller gains are not progress
		static constexpr int TAP = 2;
		static constexpr int LEVELS = 3;    // flight is searched coarsely first, then finer

		// a new attempt starts at step 0
		void begin() {
			m_trace.clear();
			m_played.clear();
			m_down = false;
			m_cursor = 0;
		}

		// what the button does during this step
		Action step(int step, Sample const& sample) {
			if (step < 0) return Action::Up;
			// a skipped step looks like the one before it
			while (static_cast<int>(m_trace.size()) < step) {
				m_trace.push_back(m_trace.empty() ? sample : m_trace.back());
			}
			if (static_cast<int>(m_trace.size()) == step) m_trace.push_back(sample);

			bool down = false;
			for (auto const& node : m_nodes) {
				if (node.flight || node.list.empty() || node.next >= node.list.size()) continue;
				auto const& press = node.list[node.next];
				down = down || (step >= press.at && step < press.at + press.hold);
			}

			if (sample.mode != Mode::Ground) {
				Node const* slot = this->slotAt(step);
				if (!slot) {
					Node next = this->newSlot(step, sample);
					if (m_dead.count(next.key)) return Action::GiveUp;
					m_nodes.push_back(next);
					m_usedFlight = true;
					slot = &m_nodes.back();
				}
				bool clicks = slot->mode == Mode::Ufo || slot->mode == Mode::Swing;
				down = slot->choice && (!clicks || step < slot->at + TAP);
			}

			if (down && !m_down) {
				m_played.push_back({step, 1});
			} else if (down) {
				m_played.back().hold = step - m_played.back().at + 1;
			}
			m_down = down;
			return down ? Action::Down : Action::Up;
		}

		// what the current attempt has pressed so far
		std::vector<Press> const& presses() const { return m_played; }

		// the presses of the attempt that got furthest, the current one included
		std::vector<Press> const& best() const {
			return static_cast<int>(m_trace.size()) > m_bestStep ? m_played : m_best;
		}

		// the attempt died at this step; false when there is nothing left to try
		bool died(int step) {
			this->keep(step);
			// slots that were never reached
			while (!m_nodes.empty() && m_nodes.back().flight && m_nodes.back().at > step) m_nodes.pop_back();

			bool flying = !m_trace.empty() &&
				m_trace[std::clamp(step, 0, static_cast<int>(m_trace.size()) - 1)].mode != Mode::Ground;
			if (!flying && (m_nodes.empty() || m_nodes.back().flight || step > m_nodes.back().death + MARGIN)) {
				Node node;
				node.list = this->candidates(step);
				node.death = step;
				m_nodes.push_back(std::move(node));
				if (this->settle(m_nodes.back())) return true;
				m_nodes.pop_back();
				return this->advance(EXHAUSTED) || this->refine();
			}
			return this->advance(step) || this->refine();
		}

		// the attempt reached a state that is known to lead nowhere
		bool gaveUp() {
			this->keep(static_cast<int>(m_trace.size()));
			return this->advance(EXHAUSTED) || this->refine();
		}

	private:
		static constexpr int EXHAUSTED = -1;

		struct Candidate {
			int at;
			int hold;
			std::uint64_t key;  // the state the press is made from, and its length
		};

		struct Node {
			bool flight = false;
			// a press on the ground
			int death = 0;  // the press of this node has to get past this step
			std::size_t next = 0;
			std::vector<Candidate> list;
			// a slot of flight
			int at = 0;
			int length = 0;
			Mode mode = Mode::Ground;
			bool choice = false;
			bool flipped = false;  // the other choice has been taken already
			float target = 0.f;    // the height the first guess keeps
			std::uint64_t key = 0;
		};

		static std::uint64_t mix(std::initializer_list<long long> values) {
			std::uint64_t hash = 1469598103934665603ull;
			for (long long value : values) {
				hash ^= static_cast<std::uint64_t>(value);
				hash *= 1099511628211ull;
			}
			return hash;
		}

		void keep(int step) {
			if (step <= m_bestStep) return;
			m_bestStep = step;
			m_best = m_played;
		}

		// slots are in the order of time, so the one in use only moves forward
		Node const* slotAt(int step) {
			for (; m_cursor < m_nodes.size(); m_cursor++) {
				auto const& node = m_nodes[m_cursor];
				if (node.flight && step < node.at + node.length) return step >= node.at ? &node : nullptr;
			}
			return nullptr;
		}

		Node newSlot(int step, Sample const& s) const {
			Node node;
			node.flight = true;
			node.at = step;
			node.mode = s.mode;
			int length = s.mode == Mode::Wave ? 10 : s.mode == Mode::Ship ? 20 : 24;
			node.length = std::max(length >> m_level, 3);

			float before = step > 0 ? m_trace[step - 1].y : s.y;
			float moved = s.y - before;

			node.target = s.y;
			for (auto it = m_nodes.rbegin(); it != m_nodes.rend(); ++it) {
				if (!it->flight) continue;
				// the same section goes on, unless there was a gap or another mode
				if (it->mode == s.mode && it->at + it->length >= step - 1) node.target = it->target;
				break;
			}

			bool upside = s.flags & 1;
			bool wantUp = s.y + moved * 60.f < node.target;
			if (s.mode == Mode::Swing) node.choice = upside != wantUp;
			else node.choice = upside ? !wantUp : wantUp;

			float height = 6.f / (1 << m_level);
			float motion = 0.2f / (1 << m_level);
			node.key = mix({
				step, std::llround(s.x / 4.f), std::llround(s.y / height), std::llround(moved / motion),
				static_cast<long long>(s.flags), static_cast<long long>(s.mode)
			});
			return node;
		}

		// skips presses that cannot help; false when none is left
		bool settle(Node& node) const {
			for (; node.next < node.list.size(); node.next++) {
				auto known = m_known.find(node.list[node.next].key);
				if (known == m_known.end() || known->second > node.death + MARGIN) return true;
			}
			return false;
		}

		// how far a press got; EXHAUSTED is never overwritten
		void remember(Node const& node, int reach) {
			if (node.next >= node.list.size()) return;
			auto [it, added] = m_known.try_emplace(node.list[node.next].key, reach);
			if (added || it->second == EXHAUSTED) return;
			it->second = reach == EXHAUSTED ? EXHAUSTED : std::max(it->second, reach);
		}

		// the latest choice failed: takes the next one, going back as far as needed
		bool advance(int reach) {
			while (!m_nodes.empty()) {
				auto& node = m_nodes.back();
				if (node.flight) {
					if (!node.flipped) {
						node.flipped = true;
						node.choice = !node.choice;
						return true;
					}
					m_dead.insert(node.key);
				} else {
					this->remember(node, reach);
					node.next++;
					if (this->settle(node)) return true;
				}
				m_nodes.pop_back();
				// everything after the choice before has been tried
				reach = EXHAUSTED;
			}
			return false;
		}

		// flight that found no way is searched again with shorter slots
		bool refine() {
			if (!m_usedFlight || m_level + 1 >= LEVELS) return false;
			m_level++;
			m_nodes.clear();
			m_known.clear();
			m_dead.clear();
			return true;
		}

		// what to try before this death, the most likely presses first
		std::vector<Candidate> candidates(int death) const {
			int earliest = std::max(0, death - WINDOW);
			for (auto const& node : m_nodes) {
				if (node.flight) {
					earliest = std::max(earliest, node.at + node.length);
				} else if (node.next < node.list.size()) {
					earliest = std::max(earliest, node.list[node.next].at + node.list[node.next].hold + 1);
				}
			}
			auto const& trace = m_trace;
			int size = static_cast<int>(trace.size());

			std::vector<Candidate> list;
			auto add = [&](int offset, std::initializer_list<int> holds, bool needsHold) {
				for (int at = death - offset; at >= earliest; at -= 2) {
					bool free = false;
					bool matters = false;
					// one step to each side: the game may accept the press a step apart
					for (int i = std::max(at - 1, 0); i <= at + 1 && i < size; i++) {
						free = free || trace[i].free;
						matters = matters || trace[i].holds;
					}
					if (!free || (needsHold && !matters)) continue;
					Sample state = at < size ? trace[at] : Sample{};
					for (int hold : holds) {
						if (hold != TAP && !matters) continue;
						list.push_back({at, hold, mix({
							at, hold, std::llround(state.x * 10.f), std::llround(state.y * 10.f),
							std::llround(state.velocity * 100.f), std::llround(state.speed * 100.f),
							static_cast<long long>(state.flags)
						})});
					}
				}
			};
			add(1, {TAP, 48}, false);
			add(1, {12, 24, 120}, true);
			add(2, {TAP, 48}, false);  // the steps in between, for frame perfect presses
			return list;
		}

		std::vector<Node> m_nodes;
		std::vector<Sample> m_trace;  // of this attempt, indexed by physics step
		std::vector<Press> m_played;
		std::vector<Press> m_best;
		int m_bestStep = 0;
		bool m_down = false;
		std::size_t m_cursor = 0;
		std::unordered_map<std::uint64_t, int> m_known;  // presses on the ground
		std::unordered_set<std::uint64_t> m_dead;        // states in flight
		int m_level = 0;
		bool m_usedFlight = false;
	};
}
