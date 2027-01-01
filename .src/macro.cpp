#include <Geode/Geode.hpp>
#include <Geode/modify/CheckpointObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>

#include "gdr.hpp"
#include "macro.hpp"
#include "state.hpp"

using namespace geode::prelude;

namespace {
	// ---------------------------------------------------------------
	// State
	// ---------------------------------------------------------------

	struct Input {
		int frame;     // physics step, 240 per second
		int button;    // 1 jump, 2 left, 3 right
		bool player1;
		bool down;
	};

	enum class Mode { Idle, Recording, Playing };

	constexpr int TPS = 240;
	constexpr int GAME_VERSION = 22091;

	Mode s_mode = Mode::Idle;
	std::vector<Input> s_inputs;
	std::string s_levelName = "macro";
	int s_levelID = 0;

	bool s_live = false;          // the current attempt started from the beginning
	bool s_clearPending = false;  // old recording is dropped at the first new click
	bool s_injecting = false;     // the bot itself is pressing a button
	bool s_used = false;
	bool s_resetting = false;     // inside the game's level restart
	bool s_inStep = false;
	int s_stepFrame = 0;
	size_t s_next = 0;            // next input to play

	int currentFrame(GJBaseGameLayer* layer) {
		return static_cast<int>(std::llround(layer->m_gameState.m_levelTime * TPS));
	}

	bool isPlayLayer(GJBaseGameLayer* layer) {
		auto play = PlayLayer::get();
		return play && static_cast<GJBaseGameLayer*>(play) == layer;
	}

	size_t firstAtOrAfter(int frame) {
		size_t i = 0;
		while (i < s_inputs.size() && s_inputs[i].frame < frame) i++;
		return i;
	}

	void releaseAll(GJBaseGameLayer* layer) {
		s_injecting = true;
		for (int button = 1; button <= 3; button++) {
			layer->handleButton(false, button, true);
			layer->handleButton(false, button, false);
		}
		s_injecting = false;
	}

	// is this button held according to the recorded inputs?
	bool heldInMacro(int button, bool player1, size_t end) {
		for (size_t i = end; i > 0; i--) {
			auto const& in = s_inputs[i - 1];
			if (in.button == button && in.player1 == player1) return in.down;
		}
		return false;
	}

	// ---------------------------------------------------------------
	// The .vrtx format
	//
	//   "VRTX", u8 version, u8 flags
	//   varint game version, varint steps per second
	//   string author, varint level id, string level name
	//   varint count, then per input one varint:
	//       (steps since previous input << 4) | (button << 2) | (player2 << 1) | down
	//   u32 CRC32 of everything above
	// ---------------------------------------------------------------

	using Bytes = std::vector<uint8_t>;

	uint32_t crc32(uint8_t const* data, size_t size) {
		uint32_t crc = 0xFFFFFFFFu;
		for (size_t i = 0; i < size; i++) {
			crc ^= data[i];
			for (int k = 0; k < 8; k++) {
				crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
			}
		}
		return ~crc;
	}

	void writeVar(Bytes& out, uint64_t value) {
		while (value >= 0x80) {
			out.push_back(static_cast<uint8_t>(value | 0x80));
			value >>= 7;
		}
		out.push_back(static_cast<uint8_t>(value));
	}

	void writeString(Bytes& out, std::string const& text) {
		writeVar(out, text.size());
		out.insert(out.end(), text.begin(), text.end());
	}

	struct Reader {
		Bytes const& data;
		size_t pos;
		size_t end;
		bool ok = true;

		uint8_t byte() {
			if (pos >= end) {
				ok = false;
				return 0;
			}
			return data[pos++];
		}

		uint64_t var() {
			uint64_t value = 0;
			for (int shift = 0; shift < 64; shift += 7) {
				uint8_t b = this->byte();
				value |= static_cast<uint64_t>(b & 0x7F) << shift;
				if (!(b & 0x80)) return value;
			}
			ok = false;
			return 0;
		}

		std::string string() {
			uint64_t size = this->var();
			if (!ok || size > end - pos) {
				ok = false;
				return "";
			}
			std::string text(data.begin() + pos, data.begin() + pos + size);
			pos += size;
			return text;
		}
	};

	Bytes encode() {
		Bytes out = {'V', 'R', 'T', 'X', 1, 0};
		writeVar(out, GAME_VERSION);
		writeVar(out, TPS);
		writeString(out, "Vortex");
		writeVar(out, static_cast<uint64_t>(std::max(s_levelID, 0)));
		writeString(out, s_levelName);
		writeVar(out, s_inputs.size());

		int previous = 0;
		for (auto const& in : s_inputs) {
			uint64_t value = static_cast<uint64_t>(std::max(in.frame - previous, 0)) << 4;
			value |= static_cast<uint64_t>(in.button & 3) << 2;
			value |= (in.player1 ? 0u : 1u) << 1;
			value |= in.down ? 1u : 0u;
			writeVar(out, value);
			previous = in.frame;
		}

		uint32_t crc = crc32(out.data(), out.size());
		for (int i = 0; i < 4; i++) out.push_back(static_cast<uint8_t>(crc >> (i * 8)));
		return out;
	}

	bool decode(Bytes const& data) {
		if (data.size() < 10) return false;
		if (!(data[0] == 'V' && data[1] == 'R' && data[2] == 'T' && data[3] == 'X')) return false;
		if (data[4] != 1) return false;

		size_t body = data.size() - 4;
		uint32_t stored = 0;
		for (int i = 0; i < 4; i++) stored |= static_cast<uint32_t>(data[body + i]) << (i * 8);
		if (stored != crc32(data.data(), body)) return false;

		Reader r{data, 6, body};
		r.var();  // game version
		r.var();  // steps per second
		r.string();  // author
		int levelID = static_cast<int>(r.var());
		std::string levelName = r.string();
		uint64_t count = r.var();
		if (!r.ok || count > body) return false;

		std::vector<Input> inputs;
		int frame = 0;
		for (uint64_t i = 0; i < count; i++) {
			uint64_t value = r.var();
			if (!r.ok) return false;
			frame += static_cast<int>(value >> 4);
			inputs.push_back({
				frame,
				static_cast<int>((value >> 2) & 3),
				((value >> 1) & 1) == 0,
				(value & 1) != 0
			});
		}

		s_inputs = std::move(inputs);
		s_levelID = levelID;
		s_levelName = levelName;
		return true;
	}

	std::filesystem::path folder() {
		// Geode has its own path type: go through a UTF-8 string
		std::string dir = Mod::get()->getSaveDir().string();
		return std::filesystem::path(std::u8string(dir.begin(), dir.end())) / "replays";
	}

	std::string safeName(std::string const& name) {
		std::string out;
		for (char c : name) {
			bool keep = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
				(c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_';
			if (keep) out.push_back(c);
		}
		return out.empty() ? "macro" : out;
	}
}

// ---------------------------------------------------------------
// Public functions
// ---------------------------------------------------------------

namespace macro {
	bool isRecording() {
		return s_mode == Mode::Recording;
	}

	bool isPlaying() {
		return s_mode == Mode::Playing;
	}

	bool usedThisAttempt() {
		return s_used;
	}

	void setRecording(bool on) {
		if (!on) {
			if (s_mode == Mode::Recording) s_mode = Mode::Idle;
			return;
		}
		s_mode = Mode::Recording;
		s_live = false;
		s_clearPending = true;
	}

	bool setPlaying(bool on) {
		if (!on) {
			if (s_mode == Mode::Playing) {
				s_mode = Mode::Idle;
				if (auto play = PlayLayer::get()) releaseAll(play);
			}
			return true;
		}
		if (s_inputs.empty()) return false;
		s_mode = Mode::Playing;
		s_live = false;
		return true;
	}

	std::string status() {
		size_t count = s_inputs.size();
		if (s_mode == Mode::Recording) {
			if (!s_live) return "Restart the level to begin";
			return fmt::format("Recording: {} inputs", s_clearPending ? size_t(0) : count);
		}
		if (s_mode == Mode::Playing) {
			if (!s_live) return "Restart the level to begin";
			return fmt::format("Playing: {} / {}", s_next, count);
		}
		if (count == 0) return "No macro yet";
		return fmt::format("Ready: {} inputs", count);
	}

	// writes the current macro under this name, returns false on failure
	static bool writeAs(std::string const& name) {
		std::error_code ec;
		auto dir = folder();
		std::filesystem::create_directories(dir, ec);

		std::ofstream file(dir / (name + ".vrtx"), std::ios::binary);
		auto data = encode();
		file.write(reinterpret_cast<char const*>(data.data()), static_cast<std::streamsize>(data.size()));
		file.close();
		return static_cast<bool>(file);
	}

	// writes the current macro to a new file, returns its name (empty on failure)
	static std::string writeFile() {
		std::error_code ec;
		auto dir = folder();
		std::filesystem::create_directories(dir, ec);

		std::string base = safeName(s_levelName);
		std::string name = base;
		for (int i = 2; std::filesystem::exists(dir / (name + ".vrtx"), ec); i++) {
			name = fmt::format("{}_{}", base, i);
		}

		return writeAs(name) ? name : "";
	}

	std::string savePath() {
		if (s_inputs.empty()) return "Nothing to save";
		std::string name = safeName(s_levelName) + " path";
		if (!writeAs(name)) return "Could not save the macro";
		return fmt::format("Saved: {}.vrtx", name);
	}

	std::string save() {
		if (s_inputs.empty()) return "Nothing to save";
		std::string name = writeFile();
		if (name.empty()) return "Could not save the macro";
		return fmt::format("Saved: {}.vrtx", name);
	}

	bool hasInputs() {
		return !s_inputs.empty();
	}

	std::string exportName() {
		return safeName(s_levelName) + ".gdr";
	}

	std::string exportGdr(std::string const& path) {
		if (s_inputs.empty()) return "Nothing to export";

		// GDR is a MessagePack map
		Bytes out;
		auto big = [&out](uint64_t value, int bytes) {
			for (int i = bytes - 1; i >= 0; i--) out.push_back(static_cast<uint8_t>(value >> (i * 8)));
		};
		auto map = [&](size_t n) { out.push_back(static_cast<uint8_t>(0x80 | n)); };
		auto text = [&](std::string const& value) {
			size_t n = std::min<size_t>(value.size(), 0xFFFF);
			out.push_back(0xda);
			big(n, 2);
			out.insert(out.end(), value.begin(), value.begin() + n);
		};
		auto number = [&](uint32_t value) {
			out.push_back(0xce);
			big(value, 4);
		};
		auto real = [&](double value) {
			out.push_back(0xcb);
			big(std::bit_cast<uint64_t>(value), 8);
		};
		auto flag = [&](bool value) { out.push_back(value ? 0xc3 : 0xc2); };

		map(11);
		text("author"); text("Vortex");
		text("bot"); map(2);
		text("name"); text("Vortex");
		text("version"); text("1.0.0");
		text("coins"); number(0);
		text("description"); text("");
		text("duration"); real(static_cast<double>(s_inputs.back().frame) / TPS);
		text("framerate"); real(TPS);
		text("gameVersion"); real(2.2091);
		text("inputs");
		out.push_back(0xdd);
		big(s_inputs.size(), 4);
		for (auto const& in : s_inputs) {
			map(4);
			text("2p"); flag(!in.player1);
			text("btn"); number(static_cast<uint32_t>(in.button));
			text("down"); flag(in.down);
			// GDR counts steps from 1
			text("frame"); number(static_cast<uint32_t>(std::max(in.frame, 0)) + 1);
		}
		text("ldm"); flag(false);
		text("level"); map(2);
		text("id"); number(static_cast<uint32_t>(std::max(s_levelID, 0)));
		text("name"); text(s_levelName);
		text("seed"); number(0);

		auto target = std::filesystem::path(std::u8string(path.begin(), path.end()));
		std::ofstream file(target, std::ios::binary);
		file.write(reinterpret_cast<char const*>(out.data()), static_cast<std::streamsize>(out.size()));
		file.close();
		if (!file) return "Could not save the file";
		return fmt::format("Exported {} inputs to GDR", s_inputs.size());
	}

	std::string importGdr(std::string const& path) {
		auto source = std::filesystem::path(std::u8string(path.begin(), path.end()));
		std::ifstream file(source, std::ios::binary | std::ios::ate);
		if (!file) return "Could not open the file";

		auto size = static_cast<std::streamoff>(file.tellg());
		if (size <= 0 || size > 16 * 1024 * 1024) return "This is not a GDR macro";
		Bytes data(static_cast<size_t>(size));
		file.seekg(0);
		file.read(reinterpret_cast<char*>(data.data()), size);
		if (!file) return "Could not read the file";

		gdr_import::Replay replay;
		if (!gdr_import::parse(data, replay)) return "This is not a GDR macro";

		std::vector<Input> inputs;
		inputs.reserve(replay.inputs.size());
		for (auto const& in : replay.inputs) {
			// GDR bots count steps from 1, Vortex counts from 0
			double step = in.frame > 0 ? static_cast<double>(in.frame - 1) : 0.0;
			long long frame = std::llround(step * TPS / replay.framerate);
			if (frame > 1'000'000'000) return "The macro is too long";
			inputs.push_back({static_cast<int>(frame), in.button, !in.player2, in.down});
		}

		if (s_mode == Mode::Playing) {
			if (auto play = PlayLayer::get()) releaseAll(play);
		}
		s_mode = Mode::Idle;
		s_live = false;
		s_clearPending = false;
		s_inputs = std::move(inputs);
		s_levelID = replay.levelID;
		s_levelName = replay.levelName.empty() ? "imported" : replay.levelName;

		std::string name = writeFile();
		if (name.empty()) return "Could not save the macro";
		std::string message = fmt::format("Converted: {}.vrtx ({} inputs)", name, s_inputs.size());
		if (std::abs(replay.framerate - 240.0) > 0.5) {
			message += fmt::format(". Made at {:.0f} TPS, may be inaccurate", replay.framerate);
		}
		return message;
	}

	std::string load(std::string const& name) {
		std::ifstream file(folder() / (name + ".vrtx"), std::ios::binary);
		if (!file) return "Could not open the macro";

		Bytes data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		s_mode = Mode::Idle;
		if (!decode(data)) return "The file is damaged";
		s_clearPending = false;
		return fmt::format("Loaded: {} inputs", s_inputs.size());
	}

	std::string rename(std::string const& from, std::string const& to) {
		if (to.find_first_not_of(' ') == std::string::npos) return "Type a name first";
		std::string name = safeName(to);
		if (name == from) return "The name is the same";

		std::error_code ec;
		auto dir = folder();
		auto target = dir / (name + ".vrtx");
		if (std::filesystem::exists(target, ec)) return "This name is already taken";
		std::filesystem::rename(dir / (from + ".vrtx"), target, ec);
		if (ec) return "Could not rename the macro";
		return fmt::format("Renamed to {}.vrtx", name);
	}

	std::string remove(std::string const& name) {
		std::error_code ec;
		bool removed = std::filesystem::remove(folder() / (name + ".vrtx"), ec);
		if (ec || !removed) return "Could not delete the macro";
		return fmt::format("Deleted: {}.vrtx", name);
	}

	std::vector<std::string> list() {
		std::vector<std::string> names;
		std::error_code ec;
		std::filesystem::directory_iterator it(folder(), ec), end;
		while (!ec && it != end) {
			if (it->path().extension() == ".vrtx") {
				names.push_back(it->path().stem().string());
			}
			it.increment(ec);
		}
		std::sort(names.begin(), names.end());
		return names;
	}

	void loadPresses(std::vector<std::pair<int, int>> const& presses) {
		s_inputs.clear();
		for (auto const& [at, hold] : presses) {
			s_inputs.push_back({at, 1, true, true});
			s_inputs.push_back({at + hold, 1, true, false});
		}
		if (auto play = PlayLayer::get(); play && play->m_level) {
			std::string name = play->m_level->m_levelName;
			s_levelName = name;
			s_levelID = play->m_level->m_levelID.value();
		}
		s_mode = Mode::Playing;
		s_live = false;
		s_clearPending = false;
	}

	void onLevelComplete() {
		if (s_mode == Mode::Recording && s_live) {
			s_mode = Mode::Idle;
			Notification::create("Macro recorded. Save it in the menu", NotificationIcon::Success)->show();
		}
		s_live = false;
	}
}

// ---------------------------------------------------------------
// Game hooks
// ---------------------------------------------------------------

class $modify(MacroBaseLayer, GJBaseGameLayer) {
	void handleButton(bool down, int button, bool isPlayer1) {
		if (s_live && isPlayLayer(this)) {
			// the player's own clicks are ignored while the bot plays
			if (s_mode == Mode::Playing && !s_injecting) return;

			// the bot's own releases and the game's clicks during a restart are not recorded
			if (s_mode == Mode::Recording && !s_injecting && !s_resetting) {
				if (s_clearPending) {
					s_inputs.clear();
					s_clearPending = false;
				}
				int frame = s_inStep ? s_stepFrame : currentFrame(this);
				s_inputs.push_back({frame, button, isPlayer1, down});
			}
		}
		GJBaseGameLayer::handleButton(down, button, isPlayer1);
	}

	void processCommands(float dt, bool isHalfTick, bool isLastTick) {
		if (!isPlayLayer(this)) {
			GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
			return;
		}

		// record and playback use the same step number
		s_stepFrame = currentFrame(this);

		if (s_live && s_mode == Mode::Playing) {
			while (s_next < s_inputs.size() && s_inputs[s_next].frame <= s_stepFrame) {
				Input in = s_inputs[s_next++];
				s_injecting = true;
				this->handleButton(in.down, in.button, in.player1);
				s_injecting = false;
				s_used = true;
			}
		}

		s_inStep = true;
		GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
		s_inStep = false;
	}
};

// What the game's own practice checkpoints forget about the players.
class $modify(MacroCheckpoint, CheckpointObject) {
	struct Fields {
		std::unique_ptr<vortex::PlayerState> player1;
		std::unique_ptr<vortex::PlayerState> player2;
	};
};

class $modify(MacroPlayLayer, PlayLayer) {
	bool init(GJGameLevel* level, bool dontCreateObjects) {
		s_live = false;
		s_used = false;
		s_inStep = false;
		s_resetting = false;
		return PlayLayer::init(level, dontCreateObjects);
	}

	CheckpointObject* createCheckpoint() {
		auto checkpoint = PlayLayer::createCheckpoint();
		if (checkpoint && s_mode != Mode::Idle && m_player1 && m_player2) {
			auto fields = static_cast<MacroCheckpoint*>(checkpoint)->m_fields.self();
			fields->player1 = std::make_unique<vortex::PlayerState>();
			fields->player2 = std::make_unique<vortex::PlayerState>();
			vortex::saveState(*fields->player1, m_player1);
			vortex::saveState(*fields->player2, m_player2);
		}
		return checkpoint;
	}

	void loadFromCheckpoint(CheckpointObject* checkpoint) {
		PlayLayer::loadFromCheckpoint(checkpoint);
		if (!checkpoint || s_mode == Mode::Idle || !m_player1 || !m_player2) return;
		auto fields = static_cast<MacroCheckpoint*>(checkpoint)->m_fields.self();
		if (fields->player1) vortex::loadState(m_player1, *fields->player1);
		if (fields->player2) vortex::loadState(m_player2, *fields->player2);
	}

	void resetLevel() {
		s_resetting = true;
		PlayLayer::resetLevel();
		s_resetting = false;

		s_used = false;
		if (s_mode == Mode::Idle) return;

		// clicks that were still waiting belong to the old attempt
		m_queuedButtons.clear();

		int frame = currentFrame(this);
		if (frame <= 1) {
			// a fresh attempt
			s_live = true;
			releaseAll(this);
			if (s_mode == Mode::Recording) {
				s_clearPending = true;
				if (m_level) {
					std::string name = m_level->m_levelName;
					s_levelName = name;
					s_levelID = m_level->m_levelID.value();
				}
			} else {
				s_next = 0;
			}
		} else if (s_live) {
			// back to a practice checkpoint: forget what happened after it
			if (s_mode == Mode::Recording) {
				if (!s_clearPending) {
					s_inputs.resize(firstAtOrAfter(frame));
					// every button starts released at a checkpoint, so write that down
					for (int button = 1; button <= 3; button++) {
						for (bool player1 : {true, false}) {
							if (heldInMacro(button, player1, s_inputs.size())) {
								s_inputs.push_back({frame, button, player1, false});
							}
						}
					}
				}
				releaseAll(this);
			} else {
				releaseAll(this);
				s_next = firstAtOrAfter(frame);
				s_injecting = true;
				for (int button = 1; button <= 3; button++) {
					for (bool player1 : {true, false}) {
						if (heldInMacro(button, player1, s_next)) this->handleButton(true, button, player1);
					}
				}
				s_injecting = false;
			}
		}
	}
};
