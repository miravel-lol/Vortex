// g++ -std=c++20 tests/picture_test.cpp -o t && ./t
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "../.src/picture.hpp"

static void solid(int r, int g, int b, int scale, int y, int u, int v) {
	int w = 16, h = 8;
	std::vector<std::uint8_t> in(w * scale * h * scale * 4);
	for (size_t i = 0; i < in.size(); i += 4) {
		in[i] = r;
		in[i + 1] = g;
		in[i + 2] = b;
	}
	std::vector<std::uint8_t> out(w * h * 3 / 2);
	picture::toNV12(in.data(), w, h, scale, out.data());
	for (int i = 0; i < w * h; i++) assert(std::abs(out[i] - y) <= 1);
	for (size_t i = w * h; i < out.size(); i += 2) {
		assert(std::abs(out[i] - u) <= 1);
		assert(std::abs(out[i + 1] - v) <= 1);
	}
}

int main() {
	for (int scale : {1, 2}) {
		solid(255, 255, 255, scale, 235, 128, 128);
		solid(0, 0, 0, scale, 16, 128, 128);
		solid(255, 0, 0, scale, 63, 102, 240);
		solid(0, 0, 255, scale, 32, 240, 118);
	}

	// the bottom row of the source is the bottom row of the video; 2x2 pixels are averaged
	for (int scale : {1, 2}) {
		int w = 4, h = 4;
		std::vector<std::uint8_t> in(w * scale * h * scale * 4, 0);
		for (int y = 0; y < scale; y++) {
			for (int x = 0; x < w * scale; x++) {
				std::uint8_t* p = &in[(y * w * scale + x) * 4];
				p[0] = p[1] = p[2] = (scale == 2 && (x + y) % 2) ? 0 : 255;
			}
		}
		std::vector<std::uint8_t> out(w * h * 3 / 2);
		picture::toNV12(in.data(), w, h, scale, out.data());
		assert(out[0] == 16 && out[2 * w] == 16);
		int expected = scale == 1 ? 235 : 126;
		assert(std::abs(out[3 * w] - expected) <= 1);
	}
	puts("OK");
}
