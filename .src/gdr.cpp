#include "gdr.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {
	using gdr_import::Input;
	using gdr_import::Replay;

	constexpr uint64_t MAX_FRAME = 1'000'000'000;
	constexpr int MAX_DEPTH = 32;

	// bytes left to read; any mistake makes "ok" false for good
	struct Cursor {
		uint8_t const* pos;
		uint8_t const* end;
		bool ok = true;

		size_t left() const { return static_cast<size_t>(end - pos); }

		uint8_t byte() {
			if (!ok || pos >= end) {
				ok = false;
				return 0;
			}
			return *pos++;
		}

		// big-endian number of n bytes
		uint64_t big(int n) {
			uint64_t value = 0;
			for (int i = 0; i < n; i++) value = (value << 8) | this->byte();
			return value;
		}

		double real(int n) {
			uint64_t bits = this->big(n);
			if (n == 4) {
				uint32_t narrow = static_cast<uint32_t>(bits);
				float f;
				std::memcpy(&f, &narrow, 4);
				return f;
			}
			double d;
			std::memcpy(&d, &bits, 8);
			return d;
		}

		uint64_t var() {
			uint64_t value = 0;
			for (int shift = 0; shift < 70; shift += 7) {
				uint8_t b = this->byte();
				if (shift < 64) value |= static_cast<uint64_t>(b & 0x7F) << shift;
				if (!(b & 0x80)) return value;
			}
			ok = false;
			return 0;
		}

		std::string bytes(uint64_t size) {
			if (!ok || size > this->left()) {
				ok = false;
				return "";
			}
			std::string text(reinterpret_cast<char const*>(pos), static_cast<size_t>(size));
			pos += size;
			return text;
		}

		std::string string() { return this->bytes(this->var()); }
		void skip(uint64_t size) {
			if (!ok || size > this->left()) ok = false;
			else pos += size;
		}
	};

	// ----- .gdr2 -----

	bool parseBinary(Cursor c, Replay& out) {
		c.skip(3);  // "GDR"
		c.var();    // format version
		bool inputExtension = !c.string().empty();
		c.string();  // author
		c.string();  // description
		c.skip(4);   // duration
		c.var();     // game version
		out.framerate = c.real(8);
		c.var();  // seed
		c.var();  // coins
		c.var();  // low detail mode
		bool platformer = c.var() != 0;
		c.string();  // bot name
		c.var();     // bot version
		out.levelID = static_cast<int>(c.var());
		out.levelName = c.string();
		c.skip(c.var());  // replay extension

		uint64_t deaths = c.var();
		for (uint64_t i = 0; i < deaths && c.ok; i++) c.var();

		uint64_t total = c.var();
		uint64_t first = c.var();  // inputs of player 1 come first
		if (!c.ok || total > c.left() || first > total) return false;

		uint64_t frame = 0;
		for (uint64_t i = 0; i < total && c.ok; i++) {
			if (i == first) frame = 0;
			uint64_t packed = c.var();
			uint64_t delta = platformer ? packed >> 3 : packed >> 1;
			int button = platformer ? static_cast<int>((packed >> 1) & 3) : 1;
			if (inputExtension) c.skip(c.var());
			if (delta > MAX_FRAME) return false;
			frame += delta;
			if (frame > MAX_FRAME) return false;
			out.inputs.push_back({frame, button, i >= first, (packed & 1) != 0});
		}
		return c.ok;
	}

	// ----- a small tree for MessagePack and JSON -----

	struct Value {
		enum class Kind { Null, Bool, Number, Text, List, Map };
		Kind kind = Kind::Null;
		double number = 0;  // also 0 / 1 for Bool
		std::string text;
		std::vector<std::string> keys;  // only for Map
		std::vector<Value> items;

		Value const* find(char const* key) const {
			for (size_t i = 0; i < keys.size() && i < items.size(); i++) {
				if (keys[i] == key) return &items[i];
			}
			return nullptr;
		}
	};

	void setNumber(Value& v, double number) {
		v.kind = Value::Kind::Number;
		v.number = number;
	}

	bool readPack(Cursor& c, Value& v, int depth);

	bool readPackItems(Cursor& c, Value& v, uint64_t count, bool map, int depth) {
		v.kind = map ? Value::Kind::Map : Value::Kind::List;
		// every item takes at least one byte
		if (count > c.left()) return false;
		for (uint64_t i = 0; i < count; i++) {
			if (map) {
				Value key;
				if (!readPack(c, key, depth + 1)) return false;
				v.keys.push_back(std::move(key.text));
			}
			v.items.emplace_back();
			if (!readPack(c, v.items.back(), depth + 1)) return false;
		}
		return true;
	}

	bool readPackText(Cursor& c, Value& v, uint64_t size) {
		v.kind = Value::Kind::Text;
		v.text = c.bytes(size);
		return c.ok;
	}

	bool readPack(Cursor& c, Value& v, int depth) {
		if (depth > MAX_DEPTH) return false;
		uint8_t t = c.byte();
		if (!c.ok) return false;

		if (t <= 0x7F) setNumber(v, t);
		else if (t >= 0xE0) setNumber(v, static_cast<int8_t>(t));
		else if (t <= 0x8F) return readPackItems(c, v, t & 0x0F, true, depth);
		else if (t <= 0x9F) return readPackItems(c, v, t & 0x0F, false, depth);
		else if (t <= 0xBF) return readPackText(c, v, t & 0x1F);
		else switch (t) {
			case 0xC0: break;
			case 0xC2: case 0xC3:
				v.kind = Value::Kind::Bool;
				v.number = t == 0xC3;
				break;
			// raw data and extensions are not used by GDR, just step over them
			case 0xC4: c.skip(c.big(1)); break;
			case 0xC5: c.skip(c.big(2)); break;
			case 0xC6: c.skip(c.big(4)); break;
			case 0xC7: c.skip(c.big(1) + 1); break;
			case 0xC8: c.skip(c.big(2) + 1); break;
			case 0xC9: c.skip(c.big(4) + 1); break;
			case 0xCA: setNumber(v, c.real(4)); break;
			case 0xCB: setNumber(v, c.real(8)); break;
			case 0xCC: setNumber(v, static_cast<double>(c.big(1))); break;
			case 0xCD: setNumber(v, static_cast<double>(c.big(2))); break;
			case 0xCE: setNumber(v, static_cast<double>(c.big(4))); break;
			case 0xCF: setNumber(v, static_cast<double>(c.big(8))); break;
			case 0xD0: setNumber(v, static_cast<int8_t>(c.big(1))); break;
			case 0xD1: setNumber(v, static_cast<int16_t>(c.big(2))); break;
			case 0xD2: setNumber(v, static_cast<int32_t>(c.big(4))); break;
			case 0xD3: setNumber(v, static_cast<double>(static_cast<int64_t>(c.big(8)))); break;
			case 0xD4: c.skip(2); break;
			case 0xD5: c.skip(3); break;
			case 0xD6: c.skip(5); break;
			case 0xD7: c.skip(9); break;
			case 0xD8: c.skip(17); break;
			case 0xD9: return readPackText(c, v, c.big(1));
			case 0xDA: return readPackText(c, v, c.big(2));
			case 0xDB: return readPackText(c, v, c.big(4));
			case 0xDC: return readPackItems(c, v, c.big(2), false, depth);
			case 0xDD: return readPackItems(c, v, c.big(4), false, depth);
			case 0xDE: return readPackItems(c, v, c.big(2), true, depth);
			case 0xDF: return readPackItems(c, v, c.big(4), true, depth);
			default: return false;
		}
		return c.ok;
	}

	void space(Cursor& c) {
		while (c.pos < c.end && (*c.pos == ' ' || *c.pos == '\t' || *c.pos == '\n' || *c.pos == '\r')) c.pos++;
	}

	bool take(Cursor& c, char expected) {
		space(c);
		if (c.pos < c.end && *c.pos == static_cast<uint8_t>(expected)) {
			c.pos++;
			return true;
		}
		return false;
	}

	bool word(Cursor& c, char const* text) {
		size_t size = std::strlen(text);
		if (c.left() < size || std::memcmp(c.pos, text, size) != 0) return false;
		c.pos += size;
		return true;
	}

	// the opening quote is already taken
	bool readQuoted(Cursor& c, std::string& out) {
		while (c.ok) {
			uint8_t ch = c.byte();
			if (!c.ok) break;
			if (ch == '"') return true;
			if (ch != '\\') {
				out.push_back(static_cast<char>(ch));
				continue;
			}
			uint8_t next = c.byte();
			if (next == 'u') {
				// only used for names, which are cleaned before they become a file name
				c.skip(4);
				out.push_back('?');
			} else if (next == 'n' || next == 'r' || next == 't' || next == 'b' || next == 'f') {
				out.push_back(' ');
			} else {
				out.push_back(static_cast<char>(next));
			}
		}
		return false;
	}

	bool readJson(Cursor& c, Value& v, int depth) {
		if (depth > MAX_DEPTH) return false;
		space(c);
		if (c.pos >= c.end) return false;

		if (take(c, '{')) {
			v.kind = Value::Kind::Map;
			if (take(c, '}')) return true;
			do {
				std::string key;
				if (!take(c, '"') || !readQuoted(c, key) || !take(c, ':')) return false;
				v.keys.push_back(std::move(key));
				v.items.emplace_back();
				if (!readJson(c, v.items.back(), depth + 1)) return false;
			} while (take(c, ','));
			return take(c, '}');
		}
		if (take(c, '[')) {
			v.kind = Value::Kind::List;
			if (take(c, ']')) return true;
			do {
				v.items.emplace_back();
				if (!readJson(c, v.items.back(), depth + 1)) return false;
			} while (take(c, ','));
			return take(c, ']');
		}
		if (take(c, '"')) {
			v.kind = Value::Kind::Text;
			return readQuoted(c, v.text);
		}
		if (word(c, "true") || word(c, "false")) {
			v.kind = Value::Kind::Bool;
			v.number = c.pos[-2] == 'u';  // "true" ends with "ue"
			return true;
		}
		if (word(c, "null")) return true;

		std::string digits;
		while (c.pos < c.end && std::strchr("+-.eE0123456789", *c.pos) && *c.pos != 0) {
			digits.push_back(static_cast<char>(*c.pos++));
		}
		if (digits.empty()) return false;
		char* stop = nullptr;
		setNumber(v, std::strtod(digits.c_str(), &stop));
		return stop == digits.c_str() + digits.size();
	}

	double numberOf(Value const* v, double fallback) {
		if (!v) return fallback;
		if (v->kind != Value::Kind::Number && v->kind != Value::Kind::Bool) return fallback;
		return std::isfinite(v->number) ? v->number : fallback;
	}

	// ----- .gdr and .gdr.json have the same fields -----

	bool fromTree(Value const& root, Replay& out) {
		if (root.kind != Value::Kind::Map) return false;
		Value const* inputs = root.find("inputs");
		if (!inputs || inputs->kind != Value::Kind::List) return false;

		out.framerate = numberOf(root.find("framerate"), 240.0);
		if (auto level = root.find("level")) {
			double id = numberOf(level->find("id"), 0);
			out.levelID = id > 0 && id < 2e9 ? static_cast<int>(id) : 0;
			if (auto name = level->find("name")) out.levelName = name->text;
		}

		for (auto const& item : inputs->items) {
			double frame = numberOf(item.find("frame"), -1);
			if (frame < 0 || frame > MAX_FRAME) return false;
			out.inputs.push_back({
				static_cast<uint64_t>(frame),
				static_cast<int>(numberOf(item.find("btn"), 1)),
				numberOf(item.find("2p"), 0) != 0,
				numberOf(item.find("down"), 0) != 0
			});
		}
		return true;
	}
}

namespace gdr_import {
	bool parse(std::vector<uint8_t> const& data, Replay& out) {
		out = Replay();
		if (data.size() < 4) return false;
		Cursor c{data.data(), data.data() + data.size()};

		if (data[0] == 'G' && data[1] == 'D' && data[2] == 'R') {
			if (!parseBinary(c, out)) return false;
		} else {
			// a text file may start with a byte order mark
			if (data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) c.pos += 3;
			space(c);
			Value root;
			bool json = c.pos < c.end && *c.pos == '{';
			if (json ? !readJson(c, root, 0) : !readPack(c, root, 0)) return false;
			if (!fromTree(root, out)) return false;
		}

		if (!(out.framerate >= 1.0 && out.framerate <= 100000.0)) return false;

		// drop anything that is not a jump, left or right
		std::erase_if(out.inputs, [](Input const& in) { return in.button < 1 || in.button > 3; });
		std::stable_sort(out.inputs.begin(), out.inputs.end(), [](Input const& a, Input const& b) {
			return a.frame < b.frame;
		});
		return !out.inputs.empty();
	}
}
