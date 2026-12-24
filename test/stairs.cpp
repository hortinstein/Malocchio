#include "../engine/cathedral.hpp"

#include <cassert>
#include <cmath>

int main()
{
	using cathedral::Stair;
	const Stair portal { 60.5F, 44.15F, 3, true };
	assert(portal.Covers(60, 44));
	assert(portal.Covers(61, 43));
	assert(!portal.Covers(62, 44));
	assert(!portal.Covers(60, 45));
	assert(!Stair {}.Covers(0, 0));

	// Walk the centre ray from the room to the dark end of the stairs.
	for (int column = -9; column <= 9; ++column) {
		const float x = column / 10.F;
		float prev = 0;
		for (int step = 0; step < Stair::Count; ++step) {
			const float edge = Stair::Edge(step, x, 3, 0, -1);
			assert(std::isfinite(edge) && edge > prev);
			assert(Stair::OnTread(step, x, 3 - edge - .001F));
			assert(!Stair::OnTread(step, x, 3 - edge + .001F));
			prev = edge;
		}
	}
	// A grazing side view only sees the rounded front.
	assert(Stair::Edge(0, 2, .5F, -1, 0) > 0);
	assert(Stair::Edge(4, 2, .5F, -1, 0) < 0);
	assert(Stair::Edge(0, 2, 2, 0, -1) < 0);
	assert(Stair::Edge(0, 0, 2, 0, 1) < 0);
}
