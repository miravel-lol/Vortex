#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Reader for GDR macros: .gdr2 (binary), .gdr (MessagePack) and .gdr.json.
// Plain C++ without any game code.
namespace gdr_import {
	struct Input {
		uint64_t frame;  // as written in the file
		int button;      // 1 jump, 2 left, 3 right
		bool player2;
		bool down;
	};

	struct Replay {
		double framerate = 240.0;
		int levelID = 0;
		std::string levelName;
		std::vector<Input> inputs;
	};

	// The kind of file is detected from its contents, not from its name.
	// Returns false when the data is not a readable GDR macro.
	bool parse(std::vector<uint8_t> const& data, Replay& out);
}
