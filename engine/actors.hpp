#pragma once
#include <algorithm>
#include <cmath>

namespace actors {
// In engine coordinates south is (+1,+1). The south sprite faces the viewer.
// Use the bearing to the viewer rather than the camera's look direction.
inline int Facing(int direction, float x, float z)
{
	const int toEye = static_cast<int>(std::round(std::atan2(-x, z) * 1.273239545F)) + 5;
	return (direction - toEye + 16) % 8;
}

struct Offset { float x, z; };
inline Offset MissileOffset(int dx, int dy)
{
	return { (2 * dy + dx) / 64.F, (2 * dy - dx) / 64.F };
}

// Keep the feet anchored while limiting how quickly nearby sprites grow.
inline float ScaleDepth(float depth)
{
	const float close = std::max(0.F, 1.8F - depth);
	return depth + .35F * close * close;
}

inline float Pulse(int frame, int x, int z)
{
	return 1.F + .09F * std::sin(frame * 2.37F + x + z) + .055F * std::sin(frame * 4.3F + x);
}
} // namespace actors
