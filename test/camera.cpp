#include "../engine/equipment.hpp"
#include "../engine/picking.hpp"
#include "../engine/stride.hpp"

#include <cassert>
#include <cmath>

int main()
{
	// Repeat each of the eight directions with no state between samples.
	for (int dx = -1; dx <= 1; ++dx) {
		for (int dz = -1; dz <= 1; ++dz) {
			for (int i = 0; i <= 128; ++i) {
				const float t = i / 128.F;
				const auto p = stride::Sample(40, 60, 40 + dx, 60 + dz, true, t);
				assert(p.x == 40 + t * dx && p.z == 60 + t * dz);
				assert(p.bob >= 0 && p.bob <= .018F);
				if (i == 0 || i == 128 || (!dx && !dz))
					assert(p.bob == 0);
			}
		}
	}
	const auto stopped = stride::Sample(62, 66, 62, 65, false, .75F);
	assert(stopped.x == 62 && stopped.z == 66 && stopped.bob == 0);
	const auto transition = stride::Sample(25, 29, 62, 66, true, .5F);
	assert(transition.x == 25 && transition.z == 29 && transition.bob == 0);

	picking::Mask mask;
	mask.Begin(5, 5);
	std::vector<float> depth(25, 20);
	const auto enemy = mask.Add(picking::Kind::Enemy);
	const auto item = mask.Add(picking::Kind::Loot);
	mask.pixels[12] = enemy;
	mask.pixels[14] = item;
	depth[12] = 3;
	depth[14] = 4;
	assert(mask.Pick(4, 2, 3, depth) == item);
	assert(mask.Pick(1, 2, 2, depth) == enemy);
	depth[11] = 1;
	assert(mask.Pick(1, 2, 2, depth) == 0);
	assert(mask.Pick(-1, 2, 4, depth) == 0);
	int count = 0;
	mask.Outline(enemy, depth, [&](int x, int y, int, int) {
		assert(x != 1 || y != 2);
		++count;
	});
	assert(count == 3);
	mask.Begin(5, 5);
	assert(mask.Pick(2, 2, 2, depth) == 0);

	using namespace equipment;
	assert(Attack(5.99F, 6, 12).arrow);
	assert(!Attack(6, 6, 12).arrow);
	assert(Attack(6, 6, 12).cut == 1);
	assert(Attack(12, 6, 12).arrow);
	int faces = 0;
	const auto triangle = [&](V a, V b, V c, Finish, int) {
		for (auto p : { a, b, c })
			assert(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
		++faces;
	};
	Model<decltype(triangle)> model { triangle };
	// Synthetic, padded sprite. The transparent border must not affect
	// the center, scale or texture coordinates of the projected gear.
	const auto blank = [](int, int) { return false; };
	assert(Measure(40, 72, blank).empty());
	const auto visible
	    = [](int x, int y) { return y >= 4 && y < 68 && (x == 28 - (y - 4) / 4 || (x == 7 && y > 30 && y < 40)); };
	const auto bounds = Measure(40, 72, visible);
	assert(bounds.left == 7 && bounds.right == 29 && bounds.top == 4 && bounds.bottom == 68);
	assert(Center(bounds, 0, .05F, visible) > Center(bounds, .95F, 1, visible));
	BowString trace;
	trace.Trace(bounds, 28.5F, 13.5F, visible);
	assert(trace.contains(20, 36) && !trace.contains(7, 36));
	trace.Trace(bounds, 28.5F, 13.5F, [](int, int) { return true; });
	assert(trace.top == trace.bottom);
	trace.Trace({ 0, 0, 30, 257 }, 28.5F, 13.5F, visible);
	assert(trace.top == trace.bottom);

	int itemFaces = 0;
	float minY = 1000;
	const auto paint = [&](projection::Vertex a, projection::Vertex b, projection::Vertex c, bool = false) {
		for (auto v : { a, b, c }) {
			assert(v.u >= bounds.left && v.u <= bounds.right && v.v >= bounds.top && v.v <= bounds.bottom);
			assert(std::isfinite(v.depth) && std::isfinite(v.right) && std::isfinite(v.down));
			minY = std::min(minY, v.down);
		}
		++itemFaces;
	};
	Shield(bounds, 0, 0, paint);
	const float rest = minY;
	minY = 1000;
	Shield(bounds, 1, 0, paint);
	assert(itemFaces > 0 && minY < rest);
	for (int i = 0; i <= 48; ++i) {
		const Motion motion = Attack(i * .25F, 6, 12);
		faces = itemFaces = 0;
		BowString string;
		model.Bow(bounds, motion, 0, visible, paint, string);
		assert(faces > 0 && itemFaces > 2 && string.contains(20, 36));
		faces = itemFaces = 0;
		model.Melee(bounds, motion, 0, visible, paint);
		assert(faces > 0 && itemFaces == 2);
		model.Melee(bounds, motion, 0, visible, paint, -1);
		assert(itemFaces == 4);
	}
}
