#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace picking {

// A tag is valid for one camera pass. Zero means empty or unselectable.
enum class Kind : uint8_t { None, Enemy, Villager, Loot, Object, Portal };
struct Mask {
	std::vector<uint16_t> pixels;
	std::vector<Kind> kinds;
	int width, height;

	void Begin(int w, int h)
	{
		width = w;
		height = h;
		pixels.assign(static_cast<size_t>(w) * h, 0);
		kinds.assign(1, Kind::None);
	}
	uint16_t Add(Kind kind)
	{
		if (kind == Kind::None)
			return 0;
		kinds.push_back(kind);
		return static_cast<uint16_t>(kinds.size() - 1);
	}

	uint16_t Pick(int x, int y, int radius, const std::vector<float> &depth) const
	{
		if (x < 0 || y < 0 || x >= width || y >= height)
			return 0;
		const int origin = y * width + x;
		if (pixels[origin])
			return pixels[origin];
		// Allow narrow gaps in a skeleton or between animation frames.
		// A nearer surface at the cursor always wins.
		int best = radius * radius + 1;
		uint16_t result = 0;
		for (int j = std::max(0, y - radius); j <= std::min(height - 1, y + radius); ++j) {
			for (int i = std::max(0, x - radius); i <= std::min(width - 1, x + radius); ++i) {
				const int k = j * width + i;
				const int d = (x - i) * (x - i) + (y - j) * (y - j);
				if (!pixels[k] || d >= best || depth[k] > depth[origin] + .01F)
					continue;
				result = pixels[k];
				best = d;
			}
		}
		return result;
	}

	template <class Paint> void Outline(uint16_t tag, const std::vector<float> &depth, Paint paint) const
	{
		if (!tag)
			return;
		for (int y = 0; y < height; ++y) {
			for (int x = 0; x < width; ++x) {
				const int k = y * width + x;
				if (pixels[k] != tag)
					continue;
				const auto mark = [&](int i, int j) {
					if (i < 0 || j < 0 || i >= width || j >= height)
						return;
					const int n = j * width + i;
					if (pixels[n] == tag || depth[n] < depth[k] - .01F)
						return;
					paint(i, j, x, y);
				};
				mark(x - 1, y);
				mark(x + 1, y);
				mark(x, y - 1);
				mark(x, y + 1);
			}
		}
	}
};
} // namespace picking
