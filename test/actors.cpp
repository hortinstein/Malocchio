#include <cassert>
#include "../engine/actors.hpp"

int main()
{
	// Camera south, west, north and east of the character, in engine axes.
	assert(actors::Facing(0, -1, -1) == 0);
	assert(actors::Facing(2, 1, -1) == 0);
	assert(actors::Facing(4, 1, 1) == 0);
	assert(actors::Facing(6, -1, 1) == 0);
	assert(actors::Facing(4, -1, -1) == 4);
	for (int i = -16; i <= 16; ++i) {
		auto a = actors::MissileOffset(2 * i, i);
		auto b = actors::MissileOffset(-2 * i, i);
		assert(a.x == i / 16.F && a.z == 0);
		assert(b.z == i / 16.F && b.x == 0);
	}
	assert(actors::ScaleDepth(1.F) > 1.F);
	assert(actors::ScaleDepth(3.F) == 3.F);
	for (int i = 0; i < 100; ++i) {
		float f = actors::Pulse(i, 41, 33);
		assert(f >= .85F && f <= 1.15F);
	}
}
