#pragma once

#include <algorithm>
#include <cmath>

namespace stride {
struct Position {
	float x, z, bob;
};

// No clock, retained velocity, or prediction. Only blend a walk the
// simulation already accepted. Stops and level transitions snap to tile.
inline Position Sample(int x, int z, int nextX, int nextZ, bool walking, float progress)
{
	if (!walking || std::abs(nextX - x) > 1 || std::abs(nextZ - z) > 1 || (x == nextX && z == nextZ))
		return { static_cast<float>(x), static_cast<float>(z), 0 };
	const float t = std::clamp(progress, 0.F, 1.F);
	const float lift = 4 * t * (1 - t);
	return { x + (nextX - x) * t, z + (nextZ - z) * t, .018F * lift * lift };
}
} // namespace stride
