#pragma once
#include "projection.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace equipment {

// Geometry in camera space. X points right, Y down, Z into the scene.
// The caller supplies the live palette, rasterizer and attack clock.
struct V {
	float x, y, z;
	V operator+(V b) const { return { x + b.x, y + b.y, z + b.z }; }
	V operator-(V b) const { return { x - b.x, y - b.y, z - b.z }; }
	V operator*(float a) const { return { x * a, y * a, z * a }; }
	V unit() const { return *this * (1.F / std::max(.00001F, std::sqrt(x * x + y * y + z * z))); }
	V cross(V b) const { return { y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x }; }
};
inline V Mix(V a, V b, float t) { return a + (b - a) * t; }
inline float Ease(float t)
{
	t = std::clamp(t, 0.F, 1.F);
	return t * t * (3 - 2 * t);
}

enum Finish { Steel, Brass, Leather, Wood, Cord, Ruby, Count };
struct Motion {
	float wind = 0, cut = 0, follow = 0, pull = 0, recoil = 0;
	bool arrow = true;
};

// Frame zero is the first animation frame. Contact and arrow release
// happen on the engine's action frame, even if an attack is interrupted.
inline Motion Attack(float time, float hit, float end)
{
	const float a = std::clamp(time / std::max(1.F, hit), 0.F, 1.F);
	const float b = std::clamp((time - hit) / std::max(1.F, end - hit), 0.F, 1.F);
	const float back = 1 - Ease((b - .27F) / .73F);
	return { Ease(a / .58F) * back, Ease((a - .56F) / .44F) * back, Ease(b / .28F) * back, a < 1 ? Ease(a) : 0,
		a < 1 ? 0 : (1 - Ease(b / .75F)), a < 1 || b > .82F };
}

// Work in the source sprite's pixel coordinates. Transparent margins vary
// between items, including items occupying the same inventory slot size.
struct Bounds {
	int left, top, right, bottom;
	float width() const { return right - left; }
	float height() const { return bottom - top; }
	bool empty() const { return right <= left || bottom <= top; }
};

template <class Opaque> Bounds Measure(int w, int h, Opaque visible)
{
	Bounds result { w, h, 0, 0 };
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			if (!visible(x, y))
				continue;
			result.left = std::min(result.left, x);
			result.right = std::max(result.right, x + 1);
			result.top = std::min(result.top, y);
			result.bottom = std::max(result.bottom, y + 1);
		}
	}
	return result;
}

// Locate the long axis even when the inventory art lies diagonally.
// Measure the bow from its tips and other weapons near their grip and tip.
template <class Opaque> float Center(Bounds b, float start, float end, Opaque visible)
{
	int count = 0;
	float sum = 0;
	for (int y = b.top; y < b.bottom; ++y) {
		const float t = (y + .5F - b.top) / b.height();
		if (t < start || t > end)
			continue;
		for (int x = b.left; x < b.right; ++x) {
			if (!visible(x, y))
				continue;
			sum += x + .5F;
			++count;
		}
	}
	return count ? sum / count : (b.left + b.right) * .5F;
}

// Trace the thin, uninterrupted run nearest the line between the tips.
// Leave unfamiliar artwork intact when it has no identifiable string.
struct BowString {
	struct Run {
		int first = 0, last = 0;
		int width() const { return last - first; }
		float center() const { return (first + last) * .5F; }
	};
	std::array<Run, 256> rows { };
	int top = 0, bottom = 0;
	bool contains(int x, int y) const { return y >= top && y < bottom && x >= rows[y].first && x < rows[y].last; }
	template <class Opaque> void Trace(Bounds b, float upper, float lower, Opaque visible)
	{
		top = bottom = 0;
		if (b.bottom > static_cast<int>(rows.size()) || b.height() < 10)
			return;
		const auto scan = [&](int y) {
			const float t = (y + .5F - b.top) / b.height();
			const float x = upper + (lower - upper) * (t - .02F) / .96F;
			Run best;
			float nearest = b.width() * .16F;
			for (int i = b.left; i < b.right;) {
				if (!visible(i, y)) {
					++i;
					continue;
				}
				Run run { i, i + 1 };
				while (run.last < b.right && visible(run.last, y))
					++run.last;
				i = run.last;
				const float d = std::abs(x - run.center());
				if (run.width() <= std::max(3.F, b.width() * .095F) && d < nearest) {
					nearest = d;
					best = run;
				}
			}
			rows[y] = best;
			return best.width() != 0;
		};
		const int mid = (b.top + b.bottom) / 2;
		top = bottom = mid;
		while (top > b.top && scan(top - 1))
			--top;
		while (bottom < b.bottom && scan(bottom))
			++bottom;
		if (bottom - top < b.height() * .55F)
			top = bottom = 0;
	}
};

// Every vertex retains its original sprite coordinates. The shield curves
// across the arm, and the bow flexes at its ends as the string is drawn.
template <class Place, class Paint> void SurfaceGrid(Bounds b, int columns, int rows, Place place, Paint paint)
{
	const auto vertex = [&](int i, int j) {
		const float u = b.left + b.width() * i / columns;
		const float v = b.top + b.height() * j / rows;
		const V p = place(u, v);
		return projection::Vertex { p.x, p.y, p.z, u, v };
	};
	for (int j = 0; j < rows; ++j) {
		for (int i = 0; i < columns; ++i) {
			const auto tl = vertex(i, j), tr = vertex(i + 1, j), bl = vertex(i, j + 1), br = vertex(i + 1, j + 1);
			paint(tl, tr, br);
			paint(tl, br, bl);
		}
	}
}

template <class Paint> void Shield(Bounds b, float block, float bob, Paint paint)
{
	const V center = Mix({ -.55F, .39F + bob, .66F }, { -.24F, .126F, .60F }, block);
	const float scale = .56F / std::max(b.width(), b.height());
	SurfaceGrid(
	    b, 12, 1,
	    [&](float u, float v) {
		    const float x = (u - (b.left + b.right) * .5F) * scale;
		    const float y = (v - (b.top + b.bottom) * .5F) * scale;
		    return center + V { x * .94F + y * .12F, y - x * .12F, x * (.3F - block * .22F) - .53F * x * x };
	    },
	    paint);
}

template <class Paint> struct Model {
	Paint draw;
	void Quad(V a, V b, V c, V d, Finish m, int tone)
	{
		draw(a, b, c, m, tone);
		draw(a, c, d, m, tone);
	}

	// A tapered octagonal section with the light above the left shoulder.
	void Rod(V a, V b, float radius, float tip, Finish m, int tone = 0)
	{
		const V n = (b - a).unit();
		const V r = n.cross(std::abs(n.z) < .95F ? V { 0, 0, 1 } : V { 0, 1, 0 }).unit();
		const V s = n.cross(r);
		constexpr float C[] = { 1, .7071F, 0, -.7071F, -1, -.7071F, 0, .7071F, 1 };
		V prev = r;
		for (int i = 1; i <= 8; ++i) {
			const V axis = r * C[i] + s * C[(i + 6) % 8];
			const V normal = (prev + axis) * .5F;
			const int l = tone + static_cast<int>(11 - 5 * normal.x - 6 * normal.y - 5 * normal.z);
			Quad(a + prev * radius, b + prev * tip, b + axis * tip, a + axis * radius, m, l);
			draw(a, a + axis * radius, a + prev * radius, m, tone + 6);
			draw(b, b + prev * tip, b + axis * tip, m, tone + 15);
			prev = axis;
		}
	}

	void Grip(V p, V up, V side, float hand)
	{
		const V palm = p + side * (hand * .025F);
		const V wrist = p + V { hand * .105F, .137F, -.095F };
		const V arm = wrist + V { hand * .19F, .26F, -.17F };
		Rod(arm, wrist, .099F, .073F, Leather, -4);
		Rod(Mix(arm, wrist, .50F), wrist, .11F, .081F, Steel, -8);
		for (int i = 0; i < 3; i++) {
			const V band = Mix(arm, wrist, .56F + i * .17F);
			Rod(band, band + (wrist - arm) * .034F, .108F - i * .009F, .105F - i * .009F, Brass, -3);
		}
		Rod(wrist, palm, .069F, .085F, Leather, -2);
		Rod(palm - up * .074F, palm + up * .067F, .064F, .078F, Leather, -4);
		for (int i = 0; i < 4; i++) {
			const V finger = p + up * (.065F - .042F * i) + V { 0, 0, -.046F };
			const V joint = finger + side * (hand * .041F);
			Rod(finger - side * (hand * .048F), joint, .019F, .022F, Leather, 1 - i);
			Rod(joint, joint + side * (hand * .038F) + V { 0, 0, .04F }, .022F, .017F, Steel, -6);
		}
		Rod(p + side * (hand * .062F) + V { 0, 0, -.048F },
		    p + up * .067F - side * (hand * .016F) + V { 0, 0, -.07F }, .031F, .022F, Leather, 2);
	}

	template <class Opaque, class PaintItem>
	void Melee(Bounds b, Motion m, float bob, Opaque visible, PaintItem paint, float hand = 1)
	{
		const V rest { .465F, .358F + bob, .64F };
		V p = Mix(rest, { .64F, .225F, .57F }, m.wind);
		p = Mix(p, { .228F, .225F, .78F }, m.cut);
		p = Mix(p, { .033F, .383F, .72F }, m.follow);
		V up = Mix({ -.24F, -.83F, .51F }, { .13F, -.97F, .21F }, m.wind);
		up = Mix(up, { -.55F, -.38F, .76F }, m.cut);
		up = Mix(up, { -.87F, -.07F, .49F }, m.follow).unit();
		const V side = V { 0, 0, 1 }.cross(up).unit();
		const float handle = Center(b, .79F, .91F, visible);
		const float tip = Center(b, .02F, .12F, visible);
		const float slope = (handle - tip) / (.78F * b.height());
		const float length = std::clamp(1.34F + b.height() * .0015F, 1.35F, 1.5F);
		const float scale = length / b.height();
		const auto mirror = [&](V v) { return V { hand * v.x, v.y, v.z }; };
		SurfaceGrid(
		    b, 1, 1,
		    [&](float u, float v) {
			    const float down = v - b.top - .85F * b.height();
			    return mirror(p + side * ((u - handle - down * slope) * scale * .82F) - up * (down * scale));
		    },
		    paint);
		Grip(mirror(p), mirror(up), mirror(side) * hand, hand);
	}

	template <class Opaque, class PaintItem>
	void Bow(Bounds b, Motion m, float bob, Opaque visible, PaintItem paint, BowString &string)
	{
		const float lift = m.pull + m.recoil;
		const V p = Mix({ -.33F, .235F + bob, .82F }, { -.14F, .11F, .9F }, lift);
		const V up = Mix({ .25F, -.97F, 0 }, { .09F, -.99F, 0 }, lift).unit();
		const V side { -up.y, up.x, 0 };
		const float upper = Center(b, 0, .042F, visible);
		const float lower = Center(b, .958F, 1, visible);
		string.Trace(b, upper, lower, visible);
		const float middle
		    = Center(b, .45F, .55F, [&](int i, int j) { return visible(i, j) && !string.contains(i, j); });
		const float delta = (upper + lower) * .5F - middle;
		const float span = std::copysign(std::max(.2F * b.width(), std::abs(delta)), delta);
		const V rest = p + up * .115F + side * .043F;
		const V nock = Mix({ .123F, .197F, .48F }, { .025F, .06F, .31F }, m.pull);
		const V cord = m.arrow ? nock : p + side * .22F + V { 0, 0, -.25F };
		const auto limb = [&](float u, float v) {
			const float t = (v - b.top) / b.height();
			const float chord = upper + (lower - upper) * (t - .02F) / .96F;
			const float x = 1 + (u - chord) / span;
			const float y = 1 - 2 * t;
			const V edge = side * (.25F - .10F * lift) + V { 0, 0, -.22F - .08F * m.pull };
			return p + up * (y * (.6F - .055F * m.pull)) + edge * x;
		};
		SurfaceGrid(b, 1, 1, limb, paint);
		if (string.bottom > string.top) {
			// Keep the original per-row colors, but give the string a
			// consistent diameter and two straight runs to the nock.
			const int mid = (string.top + string.bottom) / 2;
			const V a = limb(string.rows[string.top].center(), string.top);
			const V z = limb(string.rows[string.bottom - 1].center(), string.bottom);
			const auto at = [&](int i) {
				return i < mid ? Mix(a, cord, float(i - string.top) / (mid - string.top))
				               : Mix(cord, z, float(i - mid) / (string.bottom - mid));
			};
			for (int y = string.top; y < string.bottom; ++y) {
				const auto vertex = [&](int i, float sign) {
					const V v = at(i) + side * (sign * .00265F);
					return projection::Vertex { v.x, v.y, v.z, string.rows[y].center(), y + .5F };
				};
				const auto tl = vertex(y, -1), tr = vertex(y, 1), bl = vertex(y + 1, -1), br = vertex(y + 1, 1);
				paint(tl, tr, br, true);
				paint(tl, br, bl, true);
			}
		}
		Grip(p, up, side, -1);
		if (!m.arrow)
			return;
		const V shaft = (rest - nock).unit();
		const V tip = nock + shaft * .94F;
		Rod(nock, tip, .007F, .006F, Wood, 5);
		Rod(tip - shaft * .055F, tip + shaft * .041F, .022F, .001F, Steel, 5);
		const V vane = shaft.cross(side).unit();
		for (float sign : { -1.F, 1.F }) {
			Quad(nock + shaft * .022F, nock + shaft * .155F, nock + shaft * .115F + vane * (sign * .021F),
			    nock + shaft * .026F + vane * (sign * .022F), Cord, sign > 0 ? 11 : 17);
		}
		Rod(nock, nock + shaft * .016F, .01F, .01F, Ruby);
		// Fingertips pinch the string below the arrow.
		const V fist = nock + V { .042F, .062F, -.004F };
		Rod(fist, fist + V { .14F, .145F, -.038F }, .059F, .084F, Leather, -4);
		for (int k = 0; k < 3; k++) {
			const V finger = nock + V { .002F, .023F + k * .028F, -.006F };
			Rod(finger, finger + V { .083F, .008F, .014F }, .015F, .018F, Leather, -k);
		}
	}
};
} // namespace equipment
