#include "../engine/projection.hpp"
#include "../engine/town.hpp"

#include <cassert>
#include <cmath>
#include <vector>

int main()
{
	using namespace projection;
	for (float pitch : { -.73F, -.1F, 0.F, .27F, .73F }) {
		const Tilt tilt { std::cos(pitch), std::sin(pitch) };
		for (float y : { -176.F, 0.F, 176.F }) {
			const auto p = tilt.Rotate({ 20, tilt.Down(y, 261), tilt.Forward(y, 261), 7, 9 });
			assert(std::abs(p.down - y) < .001F && std::abs(p.depth - 261) < .001F);
			assert(p.u == 7 && p.v == 9);
		}
	}

	// Both triangulations of a receding plane must produce the same
	// texels and depth, including when the near plane bisects it.
	for (float near : { .09F, 1.5F, 2.9F, 4.F }) {
		const Lens lens { 160, 96, 48, 80, near };
		const Vertex a { -1, -1, 1, 0, 0 }, b { 1, -1, 3, 1, 0 };
		const Vertex c { 1, 1, 3, 1, 1 }, d { -1, 1, 1, 0, 1 };
		std::vector<bool> covered(160 * 96);
		for (int pass : { 0, 1 }) {
			std::vector<bool> seen(160 * 96);
			const auto check = [&](int i, int j, float depth, float u, float v) {
				assert(i >= 0 && i < 160 && j >= 0 && j < 96);
				assert(depth >= near - .001F && depth <= 3.001F);
				assert(std::abs(1 + 2 * u - depth) < .0001F);
				assert(std::abs(2 * v - 1 - depth * (j - 47.5F) / 80) < .0001F);
				seen[j * 160 + i] = true;
			};
			if (pass == 0) {
				lens.Triangle(a, b, c, check);
				lens.Triangle(a, c, d, check);
				covered = seen;
			} else {
				lens.Triangle(a, b, d, check);
				lens.Triangle(b, c, d, check);
				assert(seen == covered);
			}
			assert(seen[48 * 160 + 80] == (near < 2));
		}
	}
	// A post crossing the eye must neither invert nor cover the whole
	// screen. Never divide by the depth of the vertex behind the eye.
	{
		const Lens lens { 320, 176, 88, 131, .09F };
		const Vertex a { -.06F, -.1F, -.5F, 0, 0 };
		const Vertex b { .5F, -.2F, 1, 1, 0 }, c { .35F, .4F, 1, 1, 1 };
		int count = 0;
		const auto check = [&](int i, int j, float d, float u, float v) {
			assert(i >= 0 && i < 320 && j >= 0 && j < 176);
			assert(d >= .08999F && d <= 1.0001F);
			assert(u >= 0 && u <= 1.0001F && v >= 0 && v <= 1.0001F);
			++count;
		};
		lens.Triangle(a, a, a, check);
		assert(count == 0);
		lens.Triangle(a, b, c, check);
		assert(count > 0 && count < 320 * 176);
	}

	for (const auto &site : town::Landmarks) {
		int count = 0;
		const auto check = [&](town::Corner a, town::Corner b, town::Corner c) {
			for (auto corner : { a, b, c }) {
				assert(corner.p.x >= site.left - .5F && corner.p.x <= site.right + .5F);
				assert(corner.p.z >= site.back - .5F && corner.p.z <= site.front + .5F);
				assert(corner.uv.u >= 0 && corner.uv.u < 800);
				assert(corner.uv.v >= -320 && corner.uv.v < 480);
			}
			++count;
		};
		town::Model<decltype(check)> model { check };
		model.Render(site.site);
		assert(count > 0);
	}
}
