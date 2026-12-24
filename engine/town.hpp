#pragma once

#include <algorithm>
#include <cmath>

namespace town {

// Coordinates of the solid footprint and an isometric registration point.
// Restrict the reconstruction to the standard Tristram layout.
enum Site { Home, Forge, Inn, Cottage, Outskirts, Church };
struct Landmark {
	Site site;
	int left, back, right, front, x, z;
	bool Contains(int i, int j) const
	{
		return i >= left && i <= right && j >= back && j <= front;
	}
};
constexpr Landmark Landmarks[] = {
	{ Home, 70, 66, 74, 72, 72, 69 },
	{ Forge, 60, 56, 71, 64, 65, 60 },
	{ Inn, 46, 54, 56, 64, 51, 59 },
	{ Cottage, 36, 64, 42, 68, 40, 66 },
	{ Outskirts, 26, 48, 30, 52, 28, 50 },
	{ Church, 18, 13, 30, 30, 24, 26 },
};

struct Wall {
	int x, z, count;
	bool alongX;
};
constexpr Wall Walls[] = {
	{ 34, 56, 3, false }, { 34, 58, 4, true },
	{ 12, 38, 12, true }, { 28, 38, 7, true }, { 34, 34, 5, false },
	{ 34, 34, 7, true }, { 40, 30, 5, false }, { 38, 30, 3, true },
};

struct UV {
	float u, v;
	UV Up(float n) const { return { u, v - n }; }
};
struct Point3 {
	float x, z, h = 0;
	Point3 At(float y) const { return { x, z, y }; }
};
struct Corner {
	Point3 p;
	UV uv;
};

// Registration is measured in a local isometric coordinate system with
// an 80 x 40 diamond, origin (400,280) on the landmark's reference tile.
// Positions are in map units. Only geometry and registration are stored.
template <class Draw>
struct Model {
	Draw draw;
	void Strip(Point3 a, Point3 b, float h, UV l, UV r, float rise)
	{
		Quad({ a, l }, { b, r }, { b.At(h), r.Up(rise) }, { a.At(h), l.Up(rise) });
	}
	void Quad(Corner a, Corner b, Corner c, Corner d)
	{
		draw(a, b, c);
		draw(a, c, d);
	}

	// The camera can see both sides of a roof. Fold the visible thatch
	// over the ridge and reuse the end wall on the hidden gable.
	void House(bool alongX, float start, float end, float low, float high,
	    float eave, float peak, UV left, UV right, UV apex, float rise,
	    UV bottom, UV far, UV top, UV ridge, bool open = false)
	{
		const auto point = [alongX](float a, float b, float y = 0) {
			return alongX ? Point3 { b, a, y } : Point3 { a, b, y };
		};
		const float mid = (low + high) * .5F;
		for (float side : { low, high }) {
			const float edge = side + (side == low ? -.14F : .14F);
			Quad({ point(edge, end + .13F, eave - .06F), bottom },
			    { point(edge, start - .13F, eave - .06F), far },
			    { point(mid, start - .13F, peak), ridge },
			    { point(mid, end + .13F, peak), top });
		}
		if (open) return;
		for (float b : { start, end }) {
			const auto a = point(alongX ? high : low, b);
			const auto c = point(alongX ? low : high, b);
			Strip(a, c, eave, left, right, rise);
			draw({ a.At(eave), left.Up(rise) }, { c.At(eave), right.Up(rise) }, { point(mid, b, peak), apex });
		}
		for (float side : { low, high }) {
			const UV a = alongX ? left : right;
			const int panels = end - start > 10 ? 3 : 1;
			const float span = (end - start) / panels;
			const float length = span * 39;
			for (int n = 0; n < panels; ++n)
				Strip(point(side, end - n * span), point(side, end - (n + 1) * span), eave, a,
				    { a.u + (alongX ? -length : length), a.v - length * .5F }, rise);
		}
	}

	void Smithy()
	{
		House(true, 61, 69.6F, 56.7F, 60.1F, 2.16F, 4.42F,
		    { 630, 394 }, { 763, 327 }, { 701, 196 }, 55,
		    { 623, 340 }, { 323, 190 }, { 699, 170 }, { 398, 20 });
		// Open annex. Leave space for the smith and his animation.
		House(false, 59.8F, 63.22F, 60.45F, 63.42F, 2.49F, 4.47F,
		    {}, {}, {}, 0, { 222, 263 }, { 344, 210 }, { 151, 122 }, { 315, 42 }, true);
		for (float x : { 60.45F, 63.42F }) {
			for (float z : { 60.1F, 63.18F }) {
				for (float k : { -.096F, .096F }) {
					Strip({ x + k, z - .1F }, { x + k, z + .1F }, 2.56F, { 215, 316 }, { 224, 316 }, 47);
					Strip({ x - .1F, z + k }, { x + .1F, z + k }, 2.56F, { 212, 316 }, { 222, 316 }, 47);
				}
			}
		}
		// The back wall and the heavy bench under the canopy.
		Quad({ { 60.54F, 61.47F, .78F }, { 142, 210 } }, { { 61.98F, 61.47F, .78F }, { 171, 222 } },
		    { { 61.98F, 60.68F, .78F }, { 191, 212 } }, { { 60.54F, 60.68F, .78F }, { 163, 199 } });
		Strip({ 60.54F, 61.47F, .63F }, { 61.98F, 61.47F, .63F }, .78F, { 355, 278 }, { 456, 328 }, 8);
		for (float x : { 60.65F, 61.87F })
			Strip({ x - .07F, 61.4F }, { x + .07F, 61.4F }, .73F, { 212, 316 }, { 222, 316 }, 47);
		Strip({ 60.35F, 60.28F }, { 63.48F, 60.28F }, 2.51F, { 362, 281 }, { 477, 338 }, 56);
		for (float z : { 60.39F, 63.25F }) {
			for (float x : { 60.43F, 63.42F }) {
				const float dx = x < 62 ? .61F : -.61F;
				Quad({ { x, z, 1.67F }, { 211, 312 } }, { { x + dx, z, 2.38F }, { 211, 272 } },
				    { { x + dx * .71F, z, 2.38F }, { 223, 272 } }, { { x, z, 1.95F }, { 223, 312 } });
			}
		}
		Strip({ 60.48F, 63.16F, 2.37F }, { 63.4F, 63.16F, 2.37F }, 2.57F, { 363, 277 }, { 460, 326 }, 9);
	}

	void Tavern()
	{
		// Two intersecting wings, with the innkeeper on the path in
		// front of the inset between them.
		House(false, 55.6F, 63.24F, 47.6F, 51.95F, 3.04F, 6.06F,
		    { 123, 315 }, { 279, 393 }, { 193, 82 }, 120,
		    { 280, 271 }, { 372, 236 }, { 194, 60 }, { 385, -31 }, true);
		for (float z : { 55.6F, 63.24F }) {
			Strip({ 47.6F, z }, { 51.95F, z }, 3.04F, { 123, 315 }, { 279, 393 }, 120);
			draw({ { 47.6F, z, 3.04F }, { 123, 195 } }, { { 51.95F, z, 3.04F }, { 279, 273 } },
			    { { 49.775F, z, 6.06F }, { 191, 77 } });
		}
		for (float x : { 47.6F, 51.95F }) {
			for (float z : { 63.24F, 61.33F, 59.42F, 57.51F })
				Strip({ x, z }, { x, z - 1.91F }, 3.04F, { 282, 385 }, { 344, 354 }, 103);
		}
		House(true, 49.7F, 56.04F, 55.8F, 61.42F, 3.04F, 5.93F,
		    { 482, 414 }, { 675, 317 }, { 595, 86 }, 114,
		    { 476, 292 }, { 364, 246 }, { 589, 66 }, { 399, -27 }, true);
		for (float x : { 49.7F, 56.04F }) {
			Strip({ x, 61.42F }, { x, 55.8F }, 3.04F, { 482, 414 }, { 675, 317 }, 114);
			draw({ { x, 61.42F, 3.04F }, { 482, 300 } }, { { x, 55.8F, 3.04F }, { 675, 203 } },
			    { { x, 58.61F, 5.93F }, { 593, 83 } });
		}
		Strip({ 49.7F, 55.8F }, { 56.04F, 55.8F }, 3.04F, { 482, 414 }, { 675, 317 }, 114);
		Strip({ 51.93F, 61.42F }, { 56.04F, 61.42F }, 3.04F, { 358, 349 }, { 481, 411 }, 108);
		// The open door extends out from the wall toward the street.
		Strip({ 53.61F, 62.19F }, { 53.61F, 61.4F }, 1.52F, { 376, 404 }, { 401, 388 }, 49);
	}

	void Cathedral()
	{
		// Nave and bell tower.
		House(false, 15, 26.53F, 19.5F, 29.43F, 5.6F, 9.15F,
		    { 240, 215 }, { 478, 334 }, { 368, -21 }, 103,
		    { 554, 263 }, { 632, 221 }, { 453, 120 }, { 533, 83 });
		for (float z : { 21.2F, 24.1F })
			Strip({ 21.4F, z }, { 24.35F, z }, 11.8F, { 414, -85 }, { 535, -25 }, 143);
		for (float x : { 21.4F, 24.35F })
			Strip({ x, 24.1F }, { x, 21.2F }, 11.8F, { 541, -6 }, { 630, -50 }, 139);
		for (int i = 0; i < 4; ++i) {
			constexpr Point3 Rim[] = { { 21.2F, 21, 11.8F }, { 24.55F, 21, 11.8F }, { 24.55F, 24.3F, 11.8F }, { 21.2F, 24.3F, 11.8F } };
			draw({ Rim[i], { 253, 207 } }, { Rim[(i + 1) % 4], { 428, 233 } }, { { 22.88F, 22.65F, 15.9F }, { 352, 147 } });
		}
		// Rounded porch and two flanking apses. The centre bay lines
		// up with the level trigger. Keep the red floor visible.
		const auto apse = [&](float x, float r, float h, bool entry) {
			const auto at = [&](int i) {
				const float t = (i - 8) * .19634954F;
				return Point3 { x + r * std::sin(t), 26.52F + r * std::cos(t) };
			};
			for (int i = 0; i < 16; ++i) {
				const auto a = at(i), b = at(i + 1);
				const auto rim = [](int n) {
					const float t = (n - 8) * .145F;
					return UV { 344 + 93 * std::sin(t), 200 + 52 * std::cos(t) };
				};
				draw({ a.At(h), rim(i) }, { b.At(h), rim(i + 1) },
				    { { x, 26.52F, h + r * .91F }, { 355, 142 } });
				if (entry && i >= 6 && i < 10) continue;
				const int k = i < 8 ? i : 15 - i;
				const float s = 315 + (entry ? k : k % 6) * 12;
				const float u = i < 8 ? s : s + 12;
				const float v = i < 8 ? s + 12 : s;
				Strip(a, b, h, { u, 382 }, { v, 382 }, 116);
			}
			if (!entry) return;
			const auto l = at(6), b = at(10);
			// Separate the ground plane from the portal. The native
			// view sees the red pavement diagonally through the opening.
			constexpr float rear = 26.61F;
			for (float side : { l.x, b.x })
				Strip({ side, l.z }, { side, rear }, h, { 268, 337 }, { 303, 320 }, 53);
			Strip({ l.x, rear }, { b.x, rear }, h, { 316, 365 }, { 351, 365 }, 96);
			// A few shallow treads continue the red paving into the
			// shadow of the entry. Only the game's trigger changes level.
			for (int n = 0; n < 4; ++n) {
				const float front = 27.84F - .30F * n;
				const float y = n * .112F;
				Strip({ l.x, front, y }, { b.x, front, y }, y + .112F, { 275, 354 }, { 304, 368 }, 6);
				Quad({ { l.x, front, y + .112F }, { 274, 351 } }, { { b.x, front, y + .112F }, { 306, 367 } },
				    { { b.x, front - .30F, y + .112F }, { 309, 362 } }, { { l.x, front - .30F, y + .112F }, { 277, 346 } });
			}
			Quad({ l, { 273, 356 } }, { b, { 307, 373 } },
			    { { b.x, rear }, { 309, 332 } }, { { l.x, rear }, { 295, 324 } });
			for (int i = 0; i < 10; ++i) {
				const auto arch = [&](int n) {
					const float t = (n - 5) * .2F;
					return Point3 { x + t * (b.x - x), l.z, 2.01F + .78F * std::sqrt(std::max(0.F, 1 - t * t)) };
				};
				const auto u = arch(i), v = arch(i + 1);
				const float s = 319 + 7 * i;
				Quad({ u, { s, 282 } }, { v, { s + 7, 282 } }, { v.At(h), { s + 7, 261 } }, { u.At(h), { s, 261 } });
				Quad({ u, { 283, 307 } }, { v, { 293, 307 } },
				    { { v.x, rear, v.h }, { 293, 278 } }, { { u.x, rear, u.h }, { 283, 278 } });
			}
		};
		apse(25, 2.25F, 3.34F, true);
		apse(21.83F, 1.18F, 2.35F, false);
		apse(28.13F, 1.12F, 2.35F, false);
	}

	void Render(Site site)
	{
		switch (site) {
		case Home:
			House(false, 66.27F, 72.17F, 70, 73.68F, 1.57F, 4.31F,
			    { 197, 306 }, { 335, 375 }, { 245, 174 }, 55,
			    { 339, 325 }, { 586, 202 }, { 246, 157 }, { 503, 30 });
			break;
		case Outskirts:
			House(false, 48.25F, 52.12F, 26.36F, 29.75F, 1.57F, 4.31F,
			    { 234, 283 }, { 375, 353 }, { 286, 154 }, 55,
			    { 381, 305 }, { 544, 224 }, { 291, 137 }, { 459, 54 });
			break;
		case Cottage:
			House(true, 37.9F, 42.05F, 64.38F, 67.97F, 1.61F, 4.23F,
			    { 432, 355 }, { 575, 284 }, { 518, 164 }, 55,
			    { 425, 307 }, { 223, 210 }, { 518, 137 }, { 307, 32 });
			break;
		case Forge: Smithy(); break;
		case Inn: Tavern(); break;
		case Church: Cathedral(); break;
		}
	}
};
} // namespace town
