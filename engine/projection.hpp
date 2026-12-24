#pragma once

#include <algorithm>
#include <cmath>

namespace projection {

// Camera-space coordinates before clipping. UVs are affine in this space.
struct Vertex {
	float right, down, depth, u, v;
};

// Positive pitch looks up. Inverse rotation of a screen ray gives
// the matching forward/down pair used to intersect the ground plane.
struct Tilt {
	float cosine = 1, sine = 0;
	Vertex Rotate(Vertex p) const
	{
		return { p.right, cosine * p.down + sine * p.depth, cosine * p.depth - sine * p.down, p.u, p.v };
	}
	float Down(float y, float focal) const { return cosine * y - sine * focal; }
	float Forward(float y, float focal) const { return cosine * focal + sine * y; }
};

inline Vertex Clip(Vertex a, Vertex b, float near)
{
	const float t = (near - a.depth) / (b.depth - a.depth);
	return { a.right + t * (b.right - a.right), a.down + t * (b.down - a.down),
		near, a.u + t * (b.u - a.u), a.v + t * (b.v - a.v) };
}

struct Lens {
	int width, height;
	float horizon, focal, near;

	Vertex Project(Vertex p) const
	{
		const float q = 1 / p.depth;
		return { width * .5F + p.right * focal * q, horizon + p.down * focal * q, q, p.u * q, p.v * q };
	}

	// Interpolate reciprocal depth and UV/depth. Linear interpolation of
	// UV in screen space makes the two halves of a roof slide apart.
	template <typename Put>
	void Fill(Vertex a, Vertex b, Vertex c, const Put &put) const
	{
		const float dx = b.right - a.right, dy = b.down - a.down;
		const float ex = c.right - a.right, ey = c.down - a.down;
		const float area = dx * ey - dy * ex;
		if (std::abs(area) < .001F) return;
		const int x0 = std::max(0, static_cast<int>(std::min({ a.right, b.right, c.right })));
		const int x1 = std::min(width, static_cast<int>(std::max({ a.right, b.right, c.right })) + 1);
		const int y0 = std::max(0, static_cast<int>(std::min({ a.down, b.down, c.down })));
		const int y1 = std::min(height, static_cast<int>(std::max({ a.down, b.down, c.down })) + 1);
		if (x0 >= x1 || y0 >= y1) return;
		const float inv = 1 / area;
		for (int j = y0; j < y1; ++j) {
			const float y = j + .5F - a.down;
			for (int i = x0; i < x1; ++i) {
				const float x = i + .5F - a.right;
				const float t = (x * ey - y * ex) * inv;
				const float s = (dx * y - dy * x) * inv;
				const float r = 1 - t - s;
				if (std::min({ r, s, t }) < -.00001F) continue;
				const float depth = 1 / (a.depth * r + b.depth * t + c.depth * s);
				put(i, j, depth, (a.u * r + b.u * t + c.u * s) * depth,
				    (a.v * r + b.v * t + c.v * s) * depth);
			}
		}
	}

	template <typename Put>
	void Triangle(Vertex a, Vertex b, Vertex c, const Put &put) const
	{
		Vertex edge[4];
		int count = 0;
		Vertex last = c;
		for (const Vertex p : { a, b, c }) {
			if ((p.depth >= near) != (last.depth >= near))
				edge[count++] = Project(Clip(last, p, near));
			if (p.depth >= near) edge[count++] = Project(p);
			last = p;
		}
		for (int i = 2; i < count; ++i)
			Fill(edge[0], edge[i - 1], edge[i], put);
	}
};
} // namespace projection
