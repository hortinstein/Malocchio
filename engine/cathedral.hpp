#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Local coordinates are measured in map squares. Only the renderer uses these
// dimensions. Neither steps nor decorative stone change pathfinding or sight.
namespace cathedral {

struct Stair {
	// Position of the middle of the stair at the wall, in world coordinates.
	float x = 0;
	float z = 0;
	int light = 0;
	bool active = false;

	static constexpr float HalfWidth = 0.94F;
	static constexpr float Landing = 1.64F;
	static constexpr float Run = 0.25F;
	static constexpr float Rise = 0.15625F;
	static constexpr int Curved = 4;
	static constexpr int Count = 20;

	bool Covers(int tx, int tz) const
	{
		return active && std::abs(tx - x) < 1 && tz <= z && tz > z - 2;
	}

	// The first four nosings are concentric semicircles, followed by
	// straight treads extending away from the landing into shadow.
	static float Edge(int step, float ox, float oz, float dx, float dz)
	{
		if (step < Curved) {
			const float r = Landing - step * 0.18F;
			const float a = dx * dx + dz * dz;
			const float b = ox * dx + oz * dz;
			const float disc = b * b - a * (ox * ox + oz * oz - r * r);
			if (disc < 0 || b >= 0) return -1;
			const float d = (-b - std::sqrt(disc)) / a;
			return oz + d * dz >= 0 ? d : -1;
		}
		if (dz >= -0.0001F) return -1;
		const float d = (oz + (step - Curved) * Run) / -dz;
		return std::abs(ox + d * dx) <= HalfWidth ? d : -1;
	}

	static bool OnTread(int step, float x, float z)
	{
		if (step < Curved) {
			const float r = Landing - step * 0.18F;
			return z >= 0 && x * x + z * z <= r * r;
		}
		return std::abs(x) <= HalfWidth && z <= -(step - Curved) * Run && z >= -(step + 1 - Curved) * Run;
	}
};
} // namespace cathedral
