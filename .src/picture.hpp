#pragma once

#include <cstddef>
#include <cstdint>

// Turns the drawn picture into what the video encoder takes, free of game code.
namespace picture {
	// source: RGBA, bottom row first, (width * scale) x (height * scale), scale 1 or 2.
	// out: NV12 of width x height (both even), width * height * 3 / 2 bytes.
	// Colors follow BT.709 with the limited range, what players expect from HD video.
	inline void toNV12(std::uint8_t const* source, int width, int height, int scale, std::uint8_t* out) {
		std::size_t stride = static_cast<std::size_t>(width) * scale * 4;
		std::uint8_t* chroma = out + static_cast<std::size_t>(width) * height;

		for (int y = 0; y < height; y += 2) {
			std::uint8_t* luma = out + static_cast<std::size_t>(y) * width;
			std::uint8_t* uv = chroma + static_cast<std::size_t>(y / 2) * width;
			for (int x = 0; x < width; x += 2) {
				int sum[3] = {};
				for (int dy = 0; dy < 2; dy++) {
					std::uint8_t const* row = source + static_cast<std::size_t>(height * scale - 1 - (y + dy) * scale) * stride;
					for (int dx = 0; dx < 2; dx++) {
						std::uint8_t const* p = row + static_cast<std::size_t>(x + dx) * scale * 4;
						int r = p[0], g = p[1], b = p[2];
						if (scale == 2) {
							// the average of four drawn pixels smooths the edges
							std::uint8_t const* q = p - stride;
							r = (r + p[4] + q[0] + q[4] + 2) >> 2;
							g = (g + p[5] + q[1] + q[5] + 2) >> 2;
							b = (b + p[6] + q[2] + q[6] + 2) >> 2;
						}
						luma[dy * width + x + dx] = static_cast<std::uint8_t>(((47 * r + 157 * g + 16 * b + 128) >> 8) + 16);
						sum[0] += r;
						sum[1] += g;
						sum[2] += b;
					}
				}
				// one color for the block of four, taken from all of them
				uv[x] = static_cast<std::uint8_t>(((-26 * sum[0] - 86 * sum[1] + 112 * sum[2] + 512) >> 10) + 128);
				uv[x + 1] = static_cast<std::uint8_t>(((112 * sum[0] - 102 * sum[1] - 10 * sum[2] + 512) >> 10) + 128);
			}
		}
	}
}
