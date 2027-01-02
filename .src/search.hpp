#pragma once

#include <algorithm>
#include <climits>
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
		int slide = 0;       // wave: a D block to slide along is above (1) or below (-1)
	};

	enum class Action { Up, Down, GiveUp };

	class Search {
	public:
		static constexpr int WINDOW = 240;  // presses are tried this long before a death
		static constexpr int MARGIN = 4;    // smaller gains are not progress
		static constexpr int TAP = 2;
		static constexpr int LEVELS = 3;    // flight is searched coarsely first, then finer
		static constexpr int STUCK = 400;   // attempts without progress before looking closer
		static constexpr int CLOSER = 360;  // steps before the hard place that are searched finer

		// A new attempt starts at step 0, or at a checkpoint no later than changed(), with the
		// button up. From step 0 it is compared with what was seen before.
		void begin(int from = 0) {
			from = std::clamp(from, 0, static_cast<int>(m_trace.size()));
			m_expected.clear();
			if (from == 0) {
				int same = std::min<int>(m_changed, static_cast<int>(m_trace.size()));
				m_expected.assign(m_trace.begin(), m_trace.begin() + std::max(same, 0));
			}
			m_trace.resize(from);
			while (!m_played.empty() && m_played.back().at >= from) m_played.pop_back();
			if (!m_played.empty()) m_played.back().hold = std::min(m_played.back().hold, from - m_played.back().at);
			if (from == 0) m_played.clear();
			m_down = false;
			m_cursor = 0;
			m_diverged = -1;
		}

		// the first step where the next attempt presses something else than the last one
		int changed() const { return m_changed; }

		// the step where this attempt, played from 0, left the way seen from checkpoints
		int diverged() const { return m_diverged; }

		// what was learned from this step on was wrong: checkpoints did not restore the game exactly
		void forget(int step) {
			while (!m_nodes.empty()) {
				auto const& node = m_nodes.back();
				int at = node.flight ? node.at : node.list[node.next].at;
				if (at < step) break;
				m_nodes.pop_back();
			}
			m_known.clear();
			m_dead.clear();
			m_best.clear();
			m_bestStep = 0;
			m_stall = 0;
			m_changed = 0;
		}

		// what the button does during this step
		Action step(int step, Sample const& sample) {
			if (step < 0) return Action::Up;
			// a skipped step looks like the one before it
			while (static_cast<int>(m_trace.size()) < step) {
				m_trace.push_back(m_trace.empty() ? sample : m_trace.back());
			}
			if (static_cast<int>(m_trace.size()) == step) m_trace.push_back(sample);
			if (m_diverged < 0 && step < static_cast<int>(m_expected.size())) {
				auto const& before = m_expected[step];
				if (std::abs(before.x - sample.x) > 1.f || std::abs(before.y - sample.y) > 1.f) m_diverged = step;
			}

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
			m_changed = INT_MAX;
			// slots that were never reached
			while (!m_nodes.empty() && m_nodes.back().flight && m_nodes.back().at > step) m_nodes.pop_back();

			bool flying = !m_trace.empty() &&
				m_trace[std::clamp(step, 0, static_cast<int>(m_trace.size()) - 1)].mode != Mode::Ground;
			if (!flying && (m_nodes.empty() || m_nodes.back().flight || step > m_nodes.back().death + MARGIN)) {
				Node node;
				node.list = this->candidates(step);
				node.death = step;
				m_nodes.push_back(std::move(node));
				if (this->settle(m_nodes.back())) {
					this->touch(m_nodes.back());
					return true;
				}
				m_nodes.pop_back();
				return this->advance(EXHAUSTED) || this->refine();
			}
			bool more = this->advance(step) || this->refine();
			if (more && flying) this->lookCloser();
			return more;
		}

		// the attempt reached a state that is known to lead nowhere
		bool gaveUp() {
			this->keep(static_cast<int>(m_trace.size()));
			m_changed = INT_MAX;
			bool more = this->advance(EXHAUSTED) || this->refine();
			if (more) this->lookCloser();
			return more;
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

		void touch(Node const& node) {
			if (node.flight) m_changed = std::min(m_changed, node.at);
			else if (node.next < node.list.size()) m_changed = std::min(m_changed, node.list[node.next].at);
		}

		void keep(int step) {
			if (step <= m_bestStep) {
				m_stall++;
				return;
			}
			m_bestStep = step;
			m_best = m_played;
			m_stall = 0;
			// past the hard place: the next one starts coarse again
			if (step > m_closeTo) m_close = 0;
		}

		// Stuck in flight: goes back a little and searches that stretch again, more closely each
		// time. First a wave may click to keep its height, then the slots get shorter.
		void lookCloser() {
			// where holding steady has failed before, it is given less time
			int patience = m_close == 0 && m_tight >= 2 ? STUCK / 4 : STUCK;
			if (m_stall < patience || m_close >= LEVELS) return;
			if (m_close == 0) m_tight++;
			m_stall = 0;
			bool wave = !m_trace.empty() && m_trace.back().mode == Mode::Wave;
			m_close = m_close == 0 && !wave ? 2 : m_close + 1;
			m_closeFrom = std::max(0, m_bestStep - CLOSER * m_close);
			m_closeTo = m_bestStep + CLOSER;
			while (!m_nodes.empty()) {
				auto const& node = m_nodes.back();
				int at = node.flight ? node.at : node.list[node.next].at;
				if (at < m_closeFrom) break;
				m_nodes.pop_back();
			}
			m_known.clear();
			m_dead.clear();
			m_changed = std::min(m_changed, m_closeFrom);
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
			// finer where the search got stuck, if anywhere
			bool close = m_close > 0 && step >= m_closeFrom && step < m_closeTo;
			int level = close ? std::min(LEVELS - 1, m_level + m_close - 1) : m_level;
			bool wave = s.mode == Mode::Wave;
			int length = wave ? 10 : s.mode == Mode::Ship ? 20 : 24;
			node.length = std::max(length >> level, 2);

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
			// a D block is taken over keeping the height: sliding needs no clicks
			bool wantUp = wave && s.slide != 0 ? s.slide > 0 : s.y + moved * 60.f < node.target;
			if (s.mode == Mode::Swing) node.choice = upside != wantUp;
			else node.choice = upside ? !wantUp : wantUp;

			// A wave first goes on as it is, held or released, and turns only when it would die.
			// Keeping the height takes many clicks: that is for where it got stuck.
			if (wave && !close && s.slide == 0) {
				for (auto it = m_nodes.rbegin(); it != m_nodes.rend(); ++it) {
					if (!it->flight) continue;
					if (it->mode == Mode::Wave && it->at + it->length >= step - 1) node.choice = it->choice;
					break;
				}
			}

			// where a wave goes next depends on the button only, not on how it moved before
			float height = (wave ? 3.f : 6.f) / (1 << level);
			float motion = 0.2f / (1 << level);
			node.key = mix({
				step, std::llround(s.x / 4.f), std::llround(s.y / height), wave ? 0 : std::llround(moved / motion),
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
				this->touch(node);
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
					if (this->settle(node)) {
						this->touch(node);
						return true;
					}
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
			m_changed = 0;
			m_close = 0;
			m_stall = 0;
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
		std::vector<Sample> m_expected;
		int m_changed = 0;
		int m_diverged = -1;
		std::vector<Press> m_best;
		int m_bestStep = 0;
		bool m_down = false;
		std::size_t m_cursor = 0;
		std::unordered_map<std::uint64_t, int> m_known;  // presses on the ground
		std::unordered_set<std::uint64_t> m_dead;        // states in flight
		int m_level = 0;
		int m_stall = 0;  // attempts since the best one
		int m_close = 0;  // how closely the stretch between the two steps below is searched
		int m_tight = 0;  // how many places needed that
		int m_closeFrom = 0;
		int m_closeTo = 0;
		bool m_usedFlight = false;
	};

	// Where attempts may start from, and when one has to be played from 0 to check them.
	// The game states themselves are kept by the caller, in the same order.
	class Checkpoints {
	public:
		static constexpr int SPACING = 120;  // steps between two checkpoints
		static constexpr int SETTLE = 24;    // an attempt starts this long before what changes
		static constexpr int AROUND = 480;   // no checkpoints this close to a bad one
		static constexpr int STALL = 300;    // attempts without progress before a check
		static constexpr int MOST = 24;      // kept at once
		static constexpr float CHECK = 10.f; // percent of new ground between two checks

		bool wants(int step) const {
			if (this->off()) return false;
			if (step < (m_steps.empty() ? SPACING * 2 : m_steps.back() + SPACING)) return false;
			for (int bad : m_bad) {
				if (std::abs(step - bad) < AROUND) return false;
			}
			return true;
		}

		// true when the oldest one has to go
		bool add(int step) {
			m_steps.push_back(step);
			if (static_cast<int>(m_steps.size()) <= MOST) return false;
			m_steps.erase(m_steps.begin());
			return true;
		}

		// how many of the latest ones are too late for an attempt that differs from this step
		int discard(int changed) {
			int count = 0;
			while (!m_steps.empty() && m_steps.back() > changed - SETTLE) {
				m_steps.pop_back();
				count++;
			}
			return count;
		}

		int last() const { return m_steps.empty() ? 0 : m_steps.back(); }
		int size() const { return static_cast<int>(m_steps.size()); }
		void clear() { m_steps.clear(); }

		// the next attempt has to start at step 0
		bool full() const { return m_full || this->off(); }
		void askFull() { m_full = true; }

		void finished(bool wasFull, float percent) {
			if (wasFull) {
				m_checked = std::max(m_checked, percent);
				m_full = false;
			}
			if (percent > m_best) {
				m_best = percent;
				m_stall = 0;
			} else if (++m_stall >= STALL) {
				m_stall = 0;
				m_full = true;
			}
			if (percent > m_checked + CHECK) m_full = true;
		}

		// an attempt from 0 went another way from this step on
		void ban(int step) {
			m_bad.push_back(step);
			m_steps.clear();
			m_full = true;
		}

		// a level with many such places is searched from 0 only
		bool off() const { return m_off || m_bad.size() >= 5; }
		void turnOff() {
			m_off = true;
			m_steps.clear();
		}

	private:
		std::vector<int> m_steps;
		std::vector<int> m_bad;
		bool m_full = true;
		bool m_off = false;
		float m_best = 0.f;
		float m_checked = 0.f;
		int m_stall = 0;
	};
}
