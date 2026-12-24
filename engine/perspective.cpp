bool InBrowserGame();
// Additional camera pass for the running engine. The engine renders the active
// cells and animations into indexed surfaces. No archive reader or asset export.
#include <emscripten.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "cathedral.hpp"
#include "projection.hpp"
#include "picking.hpp"
#include "equipment.hpp"
#include "stride.hpp"
#include "actors.hpp"
#include "nthread.h"
#include "town.hpp"
#include "levels/town_data.h"
#include "levels/trigs.h"
#include "automap.h"
#include "control/control.hpp"
#include "controls/plrctrls.h"
#include "cursor.h"
#include "cursor_scope.hpp"
#include "selection.hpp"
#include "dead.h"
#include "diablo.h"
#include "engine/light_tables.hpp"
#include "engine/palette.h"
#include "engine/render/clx_render.hpp"
#include "engine/render/dun_render.hpp"
#include "game_mode.hpp"
#include "items.h"
#include "levels/dun_tile_data.hpp"
#include "missiles.h"
#include "monster.h"
#include "minitext.h"
#include "stores.h"
#include "objects.h"
#include "towners.h"
#include "utils/ui_fwd.h"

extern "C" void __real__ZN10devilution18DrawSoftwareCursorERKNS_7SurfaceENS_7PointOfIiEEi(const devilution::Surface &, devilution::Point, int);

namespace {
using namespace devilution;

struct Hover {
	picking::Kind kind = picking::Kind::None;
	Point tile {};
};
Hover hovered;

struct Pose {
	float x, z, yaw, pitch, fov, bob;
	float u = .5F, v = .5F, locked = 0;
};

EM_JS(int, ReadCamera, (float *destination, int width, int height, int panelY, int busy, float px, float pz, float bob), {
	const camera = Module['malocchioCamera'];
	if (!camera) return 0;
	const pose = camera(width, height, panelY, busy, px, pz, bob);
	if (!pose) return 0;
	if (pose.length !== 9) return 0;
	HEAPF32.set(pose, destination >>> 2);
	return 1;
});

constexpr int Radius = 14;
constexpr int Span = 2 * Radius + 1;
constexpr int CellHeight = 8 * TILE_HEIGHT;
constexpr float Eye = 1.36F;
constexpr float PixelsPerTile = 38.0F;
constexpr float Near = 0.09F;

stride::Position WalkPosition(const ActorPosition &position, const AnimationInfo &animation, bool walking)
{
	const float t = walking ? animation.getAnimationProgress() / static_cast<float>(AnimationInfo::baseValueFraction) : 0;
	return stride::Sample(position.tile.x, position.tile.y, position.future.x, position.future.y, walking, t);
}

bool Visible(Point p)
{
	return InDungeonBounds(p) && (leveltype == DTYPE_TOWN || IsTileVisible(p));
}

struct Cell {
	const uint8_t *base = nullptr;
	bool raised = false;
	int light = 0;
	int crown = 0;
	bool ground = false;
	const uint8_t *paving = nullptr;
};

// Render only the cells touched by this frame's rays. No cached images survive
// as inputs to the next frame, even when an animation, level or palette changes.
struct Frame {
	OwnedSurface cells { TILE_WIDTH, (Span * Span + 1) * CellHeight };
	OwnedSurface sprite { 512, 512 };
	std::array<Cell, Span * Span> tile;
	std::vector<float> depth;
	std::vector<float> weaponDepth;
	std::vector<int> selections;
	picking::Mask mask;
	std::vector<Point> targets;
	std::array<uint8_t, TILE_WIDTH * CellHeight> neutral {};
	Cell extra;
	int next;
	Point origin;

	// A solid town tile may contain only the bottom of a wall and
	// transparency. Continue nearby terrain underneath its projected face.
	const uint8_t *TownGround(Cell &cell, int x, int z)
	{
		if (cell.ground) return cell.base;
		if (cell.paving) return cell.paving;
		for (int r = 1; r <= 6; ++r) {
			for (int a = -r; a <= r; ++a) {
				const int b = r - std::abs(a);
				for (int offset : { b, -b }) {
					const Cell *nearby = DrawCellAt(x + a, z + offset);
					if (nearby && nearby->ground && !nearby->raised) {
						cell.paving = nearby->base;
						return cell.paving;
					}
				}
			}
		}
		cell.paving = cell.base;
		return cell.paving;
	}

	Cell *DrawCellAt(int x, int z, bool allowExtra = false)
	{
		const int i = x - origin.x + Radius;
		const int j = z - origin.y + Radius;
		const bool outside = i < 0 || j < 0 || i >= Span || j >= Span;
		if ((outside && !allowExtra) || !Visible({ x, z }))
			return nullptr;
		if (outside) extra = {};
		Cell &cell = outside ? extra : tile[j * Span + i];
		if (cell.base != nullptr)
			return &cell;
		const auto piece = dPiece[x][z];
		if (piece >= MAXTILES)
			return nullptr;

		const Surface out = cells.subregionY((outside ? Span * Span : next++) * CellHeight, CellHeight);
		std::memset(out.begin(), 0, out.pitch() * CellHeight);
		const Lightmap lightmap(out.begin(), neutral, out.pitch(), LightTables, FullyLitLightTable, FullyDarkLightTable);
		const bool isFloor = !TileHasAny({ x, z }, TileProperties::Solid | TileProperties::BlockMissile);
		cell.ground = isFloor;
		cell.light = std::min<int>(dLight[x][z], LightsMax);
		cell.base = out.at(0, CellHeight - 1);
		cell.raised = !isFloor && leveltype != DTYPE_TOWN;
		for (int k = 0; k < MicroTileLen; ++k) {
			const auto block = DPieceMicros[piece].mt[k];
			if (!block.hasValue()) continue;
			const Point dst { (k % 2) * DunFrameWidth, CellHeight - 1 - (k / 2) * TILE_HEIGHT };
			const auto *light = LightTables[0].data();
			if (isFloor && k < 2) {
				RenderTileFrame(out, lightmap, dst, k == 0 ? TileType::LeftTriangle : TileType::RightTriangle,
				    GetDunFrame(pDungeonCels.get(), block.frame()), DunFrameTriangleHeight, MaskType::Solid, light);
				if (block.type() == TileType::TransparentSquare)
					RenderTileFoliage(out, lightmap, dst, pDungeonCels.get(), block, light);
			} else {
				RenderTile(out, lightmap, dst, pDungeonCels.get(), block, MaskType::Solid, light);
				if (k >= 2) cell.raised = true;
			}
		}
		const int special = dSpecial[x][z] - 1;
		if (special >= 0 && pSpecialCels && static_cast<uint32_t>(special) < pSpecialCels->numSprites()) {
			ClxDraw(out, { 0, CellHeight - 1 }, (*pSpecialCels)[special]);
			cell.raised = true;
		}
		// A strip belonging only to the ground diamond has no vertical face.
		if (cell.raised) {
			for (int y = CellHeight - 1; y >= 16; --y) {
				const uint8_t *row = cell.base - y * TILE_WIDTH;
				if (std::any_of(row, row + TILE_WIDTH, [](uint8_t c) { return c != 0; })) {
					cell.crown = y;
					break;
				}
			}
			if (leveltype == DTYPE_TOWN && cell.crown < 34) cell.raised = false;
		}
		return &cell;
	}
};

// Town colors do not use dungeon-style consecutive brightness ramps.
// Quantize distance haze to the current palette without changing the palette.
uint8_t Closest(int red, int green, int blue)
{
	int best = 1000000;
	uint8_t result = 0;
	for (int i = 0; i < 255; ++i) {
		const auto &c = logical_palette[i];
		const int r = red - c.r, g = green - c.g, b = blue - c.b;
		const int error = 2*r*r + 3*g*g + 2*b*b;
		if (error < best) {
			best = error;
			result = i;
		}
	}
	return result;
}

struct TownLighting {
	decltype(LightTables) haze;
	std::array<uint8_t, 64> sky, rock;
	uint8_t shadow[8][256];
	uint8_t warm[16][256];
	TownLighting()
	{
		for (int i = 0; i < 16; ++i) {
			for (int j = 0; j < 256; ++j) {
				const auto &c = logical_palette[j];
				warm[i][j] = i == 0 ? j : Closest(std::min(255, c.r + 7 * i), std::min(255, c.g + i * 3), c.b + i / 2);
				if (i < 8) shadow[i][j] = Closest(c.r * (i+4)/12, c.g * (i+4)/12, c.b * (i+4)/12);
				const int f = i * i;
				haze[i][j] = i == 0 ? j : Closest((c.r*(225-f)+26*f)/225,
				    (c.g*(225-f)+25*f)/225, (c.b*(225-f)+38*f)/225);
			}
		}
		for (int i = 0; i < 64; ++i) {
			rock[i] = Closest(i * 6 / 5, i * 7 / 6, i * 5 / 3);
			sky[i] = Closest(8 + i*i/78, 7 + i/3, 16 + i/3);
		}
	}
};

const TownLighting &TownLight()
{
	static const TownLighting colors;
	return colors;
}

const auto &Shades(int light, float distance)
{
	if (leveltype == DTYPE_TOWN)
		return TownLight().haze[std::clamp(static_cast<int>(distance * 1.25F) - 2, 0, 15)];
	// dLight already accounts for distance from the player and other lights.
	return LightTables[std::min<int>(LightsMax, light)];
}

// The original camera never sees the underside of an arch, the back of
// a wall or the risers head on. Shade these surfaces in the active palette.
// Work in fixed world texels to keep the stone grain still while turning.
struct Stone {
	uint8_t tones[16][2][64];
	uint8_t fire[16][256];
	Stone()
	{
		// A generated color may fall in any palette ramp. Apply the
		// engine's light level before quantization to avoid jumping
		// between ramps of different lengths at the edge of a light.
		for (int shade = 0; shade <= LightsMax; ++shade) {
			for (int i = 0; i < 64; ++i) {
				const int c = i * 3 * (LightsMax - shade) / LightsMax;
				tones[shade][0][i] = Closest(c, c * 24 / 25, c * 13 / 12);
				tones[shade][1][i] = Closest(c * 5 / 6, c, c);
			}
		}
		for (int i = 0; i < 256; ++i) {
			const auto &c = logical_palette[i];
			fire[0][i] = i;
			for (int j = 1; j < 16; ++j)
				fire[j][i] = Closest(std::min(255, c.r + 7 * j), std::min(255, c.g + 3 * j), c.b + j / 2);
		}
	}
	uint8_t color(int i, int shade, int family = 0) const
	{
		return tones[std::clamp(shade, 0, 15)][family][std::clamp(i, 0, 63)];
	}
	static int Grain(int u, int v)
	{
		uint32_t h = static_cast<uint32_t>(u) * 374761393U + static_cast<uint32_t>(v) * 668265263U;
		h = (h ^ (h >> 13)) * 1274126177U;
		return static_cast<int>(h >> 29) - 3;
	}
	static int Block(int u, int v)
	{
		const int row = v / 10;
		const int x = u + 10 * (row % 2) + Grain(0, row);
		const int rough = Grain(u, v);
		int l = 26 + Grain(x / 21, row) * 2 + rough + Grain(u / 3, v / 3);
		if (v % 10 == 0 || x % 21 == 0) l = 9 + rough;
		else if (v % 10 == 9 || x % 21 == 1) l += 7;
		else if (v % 10 == 1 || x % 21 == 20) l -= 7;
		return l;
	}
};

// A bay covers two floor tiles. The spring line sits just above eye level.
// Recessed panels stay solid. Only an actual passage cuts through the wall.
uint8_t Arcade(const Stone &stone, int u, int v, bool opening, uint8_t original, int shade)
{
	const int x = u % 96 - 48;
	const int side = std::abs(x);
	if (v < 0) return 0;
	const int rise = std::max(0, v - 76);
	const int radius = static_cast<int>(std::sqrt(x * x + rise * rise));
	const int grain = Stone::Grain(u, v);
	int l = stone.Block(u, v);
	int family = 0;
	if (v > 143) {
		l -= std::min(24, (v - 143) / 2 + 6);
	} else if (v >= 133) {
		constexpr int Cornice[] = { 5, 25, 32, 49, 18, 15, 28, 29, 40, 50, 8 };
		l = Cornice[v - 133] + grain;
	} else if (v <= 80 && side >= 40 - ((v < 13 || v > 67) ? 3 : 0)) {
		// Capital, marble shafts and a stepped plinth.
		const int h = v > 67 ? 80 - v : v;
		if (h < 13) {
			constexpr int Moulding[] = { 12, 22, 27, 40, 53, 12, 25, 38, 45, 15, 19, 35, 10 };
			l = Moulding[h] + grain - (x < 0 ? 8 : 0);
		} else {
			constexpr int Flute[] = { 8, 16, 37, 48, 30, 14, 25, 37, 31, 23, 9, 16, 22, 19, 14, 8, 4 };
			l = Flute[x > 0 ? x - 40 : x + 56] + grain + Stone::Grain(u + v / 3, v / 2);
			family = 1;
		}
	} else if (radius < 37) {
		if (opening) return 0;
		// The original face can contain half a distant pillar or step.
		// Use its variation in the masonry instead of projecting it twice.
		if (original != 0) {
			const auto &c = logical_palette[original];
			l += std::clamp((c.g - 60) / 15, -4, 4);
		}
		l -= 8 + std::max(0, radius - 25) + (v < 18 ? 4 : 0);
		if (v < 9) l = (v == 8 ? 30 : 12) + grain;
	} else if (v > 76 && radius <= 48) {
		constexpr int Rim[] = { 6, 40, 52, 13, 30, 34, 34, 36, 26, 15, 42, 9 };
		l = Rim[radius - 37] + grain;
		if (radius >= 40 && radius <= 45) {
			const int joint = static_cast<int>(std::atan2(static_cast<float>(rise), static_cast<float>(x)) * 48);
			if (joint % 10 == 0) l -= 22;
			if (joint % 10 == 1) l += 9;
		}
		if (side < 4) l += 7;
	} else if (v <= 76) {
		l = 10 + grain;
	}
	return stone.color(l, shade, family);
}

struct Camera {
	Frame &frame;
	Surface out;
	Pose pose;
	float forwardX, forwardZ, horizon, focal;
	int width, height;

	projection::Tilt tilt {};
	cathedral::Stair stair {};
	const Stone *stone = nullptr;

	void Cathedral()
	{
		static const Stone material;
		stone = &material;
		// 128 is the up trigger in InitL1Triggers. Only build the portal
		// when its adjoining tile is present in the visible room.
		for (int i = 0; i < numtrigs; ++i) {
			const Point p = trigs[i].position;
			if (Visible(p) && dPiece[p.x][p.y] == 128 && Visible({ p.x + 1, p.y }) && dPiece[p.x + 1][p.y] == 129) {
				stair = { p.x + .5F, p.y + .15F, dLight[p.x][p.y], true };
				const float range = std::hypot(pose.x - stair.x, pose.z - stair.z);
				pose.bob += std::clamp((stair.Landing - range) / .72F, 0.F, 1.F) * stair.Rise * stair.Curved;
			}
		}
	}

	void Stairs(int col, float dx, float dz)
	{
		using S = cathedral::Stair;
		const float ox = pose.x - stair.x, oz = pose.z - stair.z;
		const float eye = Eye + pose.bob;
		const auto put = [&](int y, float d, uint8_t pixel) {
			float &depth = frame.depth[y * width + col];
			if (d >= depth) return;
			depth = d;
			*out.at(col, y) = pixel;
		};
		const auto screen = [&](float h, float d) {
			return std::clamp(static_cast<int>(std::ceil(horizon + (eye - h) * focal / d - .5F)), 0, height);
		};

		// Return walls and the shadowed vault around the straight run.
		if (dz < -.0001F) {
			const float d = -oz / dz;
			const float x = ox + dx * d;
			if (d >= Near && d < Radius && std::abs(x) < S::HalfWidth + .08F) {
				const float side = std::abs(dx) > .0001F ? (std::copysign(S::HalfWidth, dx) - ox) / dx : 1000.F;
				const float back = std::min(side, (oz + 4) / -dz);
				const int u = static_cast<int>((x + 20) * 48);
				const int limit = screen(0, d);
				for (int y = 0; y < limit; ++y) {
					const float scaling = (horizon - y - .5F) / focal;
					const int v = static_cast<int>((eye + scaling * d) * 48);
					const uint8_t arch = Arcade(*stone, u + 48, v - 26, true, 0, stair.light);
					if (arch != 0 && v >= 26) {
						put(y, d, arch);
					} else if (back > d && back < Radius) {
						const float run = -(oz + dz * back);
						const int wallY = static_cast<int>((eye + scaling * back) * 48);
						const int block = stone->Block(static_cast<int>(run * 48), std::max(0, wallY));
						put(y, back, stone->color(block, stair.light + 2 + static_cast<int>(run * 3)));
					}
				}
			}
		}

		// Each step has a vertical riser and a horizontal top. Intersect
		// them separately so the landing is continuous when seen obliquely.
		for (int i = 0; i < S::Count; ++i) {
			const float d = S::Edge(i, ox, oz, dx, dz);
			const float h = (i + 1) * S::Rise;
			const int dim = std::max(0, stair.light - (i < 4 ? 2 : 0)) + std::max(0, i - 6);
			if (d >= Near && d < Radius) {
				const float x = ox + d * dx;
				const int u = static_cast<int>((x + 20) * 48);
				const int end = screen(h - S::Rise, d);
				for (int y = screen(h, d); y < end; ++y) {
					const int v = static_cast<int>((h - eye + (y + .5F - horizon) * d / focal) * 48);
					const int l = (v == 0 ? 51 : v < 3 ? 10 : 18) + Stone::Grain(u, v + 9 * i);
					put(y, d, stone->color(u % 38 == 0 ? l / 2 : l, dim));
				}
			}
			if (h >= eye || (i >= S::Curved && dz >= 0)) continue;
			const float far = i < S::Curved ? std::sqrt(ox * ox + oz * oz) + S::Landing : (oz + (i + 1) * S::Run) / -dz;
			if (far < Near) continue;
			const int end = screen(h, d > Near ? d : Near);
			for (int y = screen(h, far); y < end; ++y) {
				const float t = (eye - h) * focal / (y + .5F - horizon);
				if (t < Near || t > Radius || frame.depth[y * width + col] <= t) continue;
				const float x = ox + dx * t, z = oz + dz * t;
				if (!S::OnTread(i, x, z)) continue;
				const int u = static_cast<int>((x + 20) * 48), v = static_cast<int>((z + 20) * 48);
				const int l = 37 + Stone::Grain(u, v) + Stone::Grain(u / 4, v / 4) - (u % 38 == 0 ? 10 : 0);
				put(y, t, stone->color(l, dim));
			}
		}
	}

	// The original floor diamond has vertices at the midpoints of a 64x32
	// rectangle. The inverse perspective maps each scanline to a ground ray.
	void Ground()
	{
		const float eye = Eye + pose.bob;
		std::vector<float> skyline(width);
		if (leveltype == DTYPE_TOWN) {
			for (int i = 0; i < width; ++i) {
				const float a = pose.yaw + std::atan((i - width * .5F) / focal);
				skyline[i] = (std::sin(14*a)*.017F + std::cos(23*a)*.012F + std::sin(86*a)*.006F
				                 + std::sin(350*a)*.006F + std::cos(640*a)*.004F - .042F) * height;
			}
		}
		for (int y = 0; y < height; ++y) {
			auto *row = out.at(0, y);
			const float down = y + .5F - horizon;
			const float dy = tilt.Down(down, focal);
			const float ahead = tilt.Forward(down, focal);
			if (dy <= 0 || dy * Radius < eye * ahead) {
				uint8_t color = 0;
				if (leveltype == DTYPE_TOWN) {
					const int band = static_cast<int>(63 + dy * 135 / height);
					for (int col = 0; col < width; ++col) {
						// Ordered palette dithering avoids bands in the sky above town.
						constexpr int Noise[] = { -4, 1, -3, 2, 3, -2, 4, -1 };
						const int tone = std::clamp(band + Noise[(y % 2)*4 + col%4], 0, 63);
						row[col] = dy > skyline[col] ? TownLight().haze[14][0] : TownLight().sky[tone];
					}
					continue;
				}
				// Project a dark coffered ceiling onto the same fixed world grid
				// as the masonry. Sample only revealed cells behind the cornice.
				if (stone && dy < -1) {
					const float step=(185.F/48-eye)/-dy;
					const float d=step*ahead;
					if (d<Radius) {
						for(int i=0;i<width;++i) {
							const float lateral=(i+.5F-width*.5F)*step;
							const float cx=pose.x+.5F+forwardX*d-forwardZ*lateral;
							const float cz=pose.z+.5F+forwardZ*d+forwardX*lateral;
							const Point p{static_cast<int>(std::floor(cx)),static_cast<int>(std::floor(cz))};
							if(!Visible(p)){row[i]=0;continue;}
							frame.depth[y * width + i] = d + .01F;
							const int u=static_cast<int>(cx*48),v=static_cast<int>(cz*48);
							const int rib=std::min(std::abs(u%96-48),std::abs(v%96-48));
							const int l=(rib<5?(rib==3?30:16):((v%16==0 || (u+16*((v/16)%2))%32==0)?5:12));
							row[i]=stone->color(l+Stone::Grain(u,v),dLight[p.x][p.y]+5);
						}
						continue;
					}
				}
				std::memset(row, color, width);
				continue;
			}
			const float step = eye / dy;
			const float d = step * ahead;
			const float side = (.5F - width * .5F) * step;
			float x = pose.x + .5F + forwardX * d - forwardZ * side;
			float z = pose.z + .5F + forwardZ * d + forwardX * side;
			for (int col = 0; col < width; ++col, x -= forwardZ * step, z += forwardX * step) {
				const int tx = static_cast<int>(std::floor(x)), tz = static_cast<int>(std::floor(z));
				auto *cell = frame.DrawCellAt(tx, tz);
				if (cell == nullptr) { row[col] = leveltype == DTYPE_TOWN ? TownLight().haze[14][0] : 0; continue; }
				const float u = x - tx, v = z - tz;
				const int sy = std::clamp(static_cast<int>((2 - u - v) * 16), 0, 30);
				const int inset = 2 * std::abs(15 - sy);
				const int sx = std::clamp(static_cast<int>((1 + u - v) * 32), inset, 63 - inset);
				int light = cell->light;
				if (stone && light < LightsMax) {
					// Filter lighting across the tile centres. Keep the palette
					// and use only neighbours that the engine has revealed.
					const float fx = std::abs(u - .5F), fz = std::abs(v - .5F);
					const int nx = tx + (u < .5F ? -1 : 1), nz = tz + (v < .5F ? -1 : 1);
					const auto sample = [light](int a, int b) {
						return Visible({ a, b }) ? static_cast<int>(dLight[a][b]) : light;
					};
					const float a = light + fx * (sample(nx, tz) - light);
					const float b = (1 - fx) * sample(tx, nz) + fx * sample(nx, nz);
					light = static_cast<int>(a + fz * (b - a) + .5F);
				}
				// The entrance art paints a second set of steps onto the
				// diamond itself. Continue the adjacent visible paving
				// beneath the curved steps to avoid a stray crescent.
				if (stair.active && dPiece[tx][tz] >= 127 && dPiece[tx][tz] <= 143
				    && std::abs(tz - stair.z) < 2 && std::abs(tx - stair.x) < 3) {
					auto *paving = frame.DrawCellAt(tx, tz + 2);
					if (paving && paving->ground && !paving->raised) cell = paving;
				}
				const auto *floor = leveltype == DTYPE_TOWN ? frame.TownGround(*cell, tx, tz) : cell->base;
				uint8_t pixel = floor[sx - sy * TILE_WIDTH];
				if (leveltype == DTYPE_TOWN && pixel == 0) {
					// Thresholds may have only half a ground diamond. Reflect
					// its visible portion across the missing half of the path.
					pixel = floor[63 - sx - sy * TILE_WIDTH];
					if (pixel == 0) pixel = floor[63 - sx - (30 - sy) * TILE_WIDTH];
					if (pixel == 0) pixel = floor[sx - (30 - sy) * TILE_WIDTH];
					// With two incomplete halves, continue the road from the
					// foreground. Only inspect cells inside this camera pass.
					for (int j = 1; pixel == 0 && j <= 4; ++j) {
						const Cell *next = frame.DrawCellAt(tx, tz + j);
						if (next && next->ground) pixel = next->base[sx - sy * TILE_WIDTH];
					}
					if (pixel == 0) pixel = TownLight().haze[12][0];
				}
				if (leveltype == DTYPE_TOWN) {
					frame.depth[y * width + col] = step * focal + .01F;
					// Contact shadow under the animated feet is in ground
					// coordinates, so it stays put when the view pitches.
					if (dMonster[tx][tz] > 0) {
						const float r = (u - .5F) * (u - .5F) + (v - .5F) * (v - .5F);
						if (r < .2F) pixel = TownLight().shadow[std::min(7, static_cast<int>(r * 40))][pixel];
					}
				}
				row[col] = Shades(light, d)[pixel];
			}
		}
	}

	// Traverse the map in depth order. Transparent portions of a fence or
	// tree leave room for the next cell and its occupants in the depth buffer.
	void Walls()
	{
		for (int column = 0; column < width; ++column) {
			const float side = (column + .5F - width * .5F) / focal;
			const float dx = forwardX - side * forwardZ, dz = forwardZ + side * forwardX;
			if (stair.active) Stairs(column, dx, dz);
			const int sx = dx > 0 ? 1 : -1, sz = dz > 0 ? 1 : -1;
			int x = static_cast<int>(std::floor(pose.x + .5F)), z = static_cast<int>(std::floor(pose.z + .5F));
			const float stepX = 1 / std::max(.00001F, std::abs(dx));
			const float stepZ = 1 / std::max(.00001F, std::abs(dz));
			float nextX = (.5F + sx * (x - pose.x)) * stepX, nextZ = (.5F + sz * (z - pose.z)) * stepZ;
			for (int n = 0; n < 2 * Span; ++n) {
				const bool alongX = nextX < nextZ;
				const float d = alongX ? nextX : nextZ;
				if (d > Radius) break;
				if (alongX) { x += sx; nextX += stepX; }
				else { z += sz; nextZ += stepZ; }
				const Cell *cell = frame.DrawCellAt(x, z);
				if (!cell) break;
				if (d < Near || !cell->raised || cell->crown <= 0) continue;
				if (stone && (stair.Covers(x, z) || dPiece[x][z] == 269)) continue;
				const float fraction = alongX ? pose.z + dz * d - z : pose.x + dx * d - x;
				const int u = std::clamp(static_cast<int>((fraction + .5F) * 32), 0, 31);
				const int tx = alongX ? 63 - u : u;
				const float bottom = horizon + (Eye + pose.bob) * focal / d;
				const float increment = d * PixelsPerTile / focal;
				const int base = (31 - u) / 2;
				const auto &light = Shades(cell->light + (alongX ? 1 : 0), d);
				const bool wall = stone && !cell->ground && TileHasAny({ x, z }, TileProperties::BlockLight)
				    && cell->crown >= 90 && !FindObjectAtPosition({ x, z }, false);
				const float hit = alongX ? pose.z + dz * d : pose.x + dx * d;
				const int face = static_cast<int>((hit + .5F) * 48);
				const int top = wall ? 0 : std::max(0, static_cast<int>(bottom - (cell->crown + 1 - base) / increment));
				const int end = std::min(height, static_cast<int>(bottom + 1));
				for (int y = top; y < end; ++y) {
					float &depth = frame.depth[y * width + column];
					if (depth <= d) continue;
					const int ty = base + static_cast<int>((bottom - y) * increment);
					uint8_t pixel = ty >= 0 && ty < CellHeight ? cell->base[tx - ty * TILE_WIDTH] : 0;
					if (wall) {
						const int v = static_cast<int>((bottom - y) * d * 48 / focal);
						if (v > 185) continue;
						const int shade=cell->light + (alongX?1:0) + std::max(0,v-134)/14;
						pixel = Arcade(*stone, face, v, false, pixel, shade);
						if (v>=174) pixel=stone->color((v==174 || v==180?39:15)+Stone::Grain(face,v),shade);
					} else {
						if (pixel == 0) continue;
						pixel = light[pixel];
					}
					*out.at(column, y) = pixel;
					depth = d;
				}
			}
		}
	}

	ClxSprite FacingSprite(const Monster &actor, ClxSprite original, float x, float z) const
	{
		if (actor.direction == Direction::NoDirection) return original;
		const int facing = actors::Facing(static_cast<int>(actor.direction), x, z);
		const auto index = actor.animInfo.getFrameToUseForRendering();
		// Find the actual sequence, including special attacks and death,
		// without changing the animation data or facing in the simulation.
		for (const auto &anim : actor.type().anims) {
			if (!anim.sprites || !anim.sprites->isSheet() || anim.sprites->sheet().numLists() < 8) continue;
			const auto src = anim.spritesForDirection(actor.direction);
			if (!src || src->data() != actor.animInfo.sprites->data()) continue;
			const auto dst = anim.spritesForDirection(static_cast<Direction>(facing));
			if (dst && index >= 0 && static_cast<unsigned>(index) < dst->numSprites()) return (*dst)[index];
		}
		return original;
	}

	ClxSprite PartySprite(const Player &player, stride::Position position) const
	{
		if (player._pdir == Direction::NoDirection || player.previewCelSprite)
			return player.currentSprite();
		const auto frameIndex = player.AnimInfo.getFrameToUseForRendering();
		const auto direction = static_cast<Direction>(actors::Facing(static_cast<int>(player._pdir),
		    position.x - pose.x, position.z - pose.z));
		for (const auto &anim : player.AnimationData) {
			if (!anim.sprites || ClxSpriteSheet { *anim.sprites }.numLists() < 8) continue;
			if (anim.spritesForDirection(player._pdir).data() != player.AnimInfo.sprites->data()) continue;
			const auto sheet = anim.spritesForDirection(direction);
			if (frameIndex >= 0 && static_cast<unsigned>(frameIndex) < sheet.numSprites())
				return sheet[frameIndex];
		}
		return player.currentSprite();
	}

	// Ground-space ellipses follow the animated actor through a step. Test
	// wall depth before applying the palette so a shadow cannot cross a wall.
	void Shadow(float x, float z)
	{
		const float depth = x*forwardX + z*forwardZ;
		if (depth < .4F || depth > Radius) return;
		const float side = z*forwardX - x*forwardZ;
		const float elevation = (Eye+pose.bob)*focal;
		const int start = std::max(0, static_cast<int>(horizon+elevation/(depth+.25F)));
		const int end = std::min(height, static_cast<int>(horizon+elevation/(depth-.25F))+1);
		for (int y=start;y<end;++y) {
			const float d = elevation/(y+.5F-horizon);
			if (d <= 0) continue;
			const float c = width*.5F + side*focal/d;
			const float radius = .42F*focal/d;
			for (int i=std::max(0,static_cast<int>(c-radius));i<width && i<=c+radius;++i) {
				if (frame.depth[y*width+i] < d) continue;
				const float a=(i+.5F-c)/radius, b=(d-depth)*4;
				const int shade=static_cast<int>(9*(1-a*a-b*b));
				if (shade>0) *out.at(i,y)=LightTables[std::min<int>(shade,LightsMax)][*out.at(i,y)];
			}
		}
	}

	void Billboard(Point p, ClxSprite sprite, int light, float elevation = 0, const uint8_t *translation = nullptr, picking::Kind kind = picking::Kind::None, const Monster *actor = nullptr, actors::Offset offset = {}, bool player = false)
	{
		const auto position = actor ? WalkPosition(actor->position, actor->animInfo, actor->isWalking())
		                            : stride::Position { static_cast<float>(p.x), static_cast<float>(p.y), 0 };
		const float x = position.x + offset.x - pose.x, z = position.z + offset.z - pose.z;
		const float depth = x * forwardX + z * forwardZ;
		if (depth < .35F || depth > Radius) return;
		if (actor) sprite = FacingSprite(*actor, sprite, x, z);
		const float scale = focal / ((actor || player ? actors::ScaleDepth(depth) : depth) * PixelsPerTile);
		const int w = sprite.width(), h = sprite.height();
		if (w <= 0 || h <= 0 || w > frame.sprite.w() || h > frame.sprite.h()) return;
		const float left = width * .5F + (z * forwardX - x * forwardZ) * focal / depth - w * scale * .5F;
		const float top = horizon + (Eye + pose.bob - elevation) * focal / depth - h * scale;
		if (leveltype != DTYPE_TOWN && (left >= width || left + w * scale < 0)) return;
		const auto tag = frame.mask.Add(kind);
		if (tag) {
			frame.targets.push_back(p);
			frame.selections.push_back(malocchio::Selection(kind, p));
		}
		const auto scratch = frame.sprite.subregion(0, 0, w, h);
		std::memset(scratch.begin(), 0, h * scratch.pitch());
		if (translation)
			ClxDrawTRN(scratch, { 0, h - 1 }, sprite, translation);
		else
			ClxDraw(scratch, { 0, h - 1 }, sprite);
		if (leveltype == DTYPE_TOWN) {
			// Animation frames include transparent rows below the feet.
			int foot = h;
			while (foot > 0) {
				const auto *row = scratch.at(0, foot - 1);
				if (std::any_of(row, row + w, [](uint8_t c) { return c != 0; })) break;
				--foot;
			}
			if (foot == 0) return;
			TownPlane(z * forwardX - x * forwardZ, depth, .5F * w, foot + elevation * PixelsPerTile, w, foot,
			    [&](int u, int v) { return *scratch.at(u, v); }, tag);
			return;
		}
		const auto &table = Shades(light, depth);
		for (int j = std::max(0, static_cast<int>(top)); j < height && j < top + h * scale; ++j) {
			const int v = std::clamp(static_cast<int>((j - top) / scale), 0, h - 1);
			for (int i = std::max(0, static_cast<int>(left)); i < width && i < left + w * scale; ++i) {
				auto &at = frame.depth[j * width + i];
				if (at < depth) continue;
				const int u = std::clamp(static_cast<int>((i - left) / scale), 0, w - 1);
				const auto pixel = *scratch.at(u, v);
				if (pixel == 0) continue;
				*out.at(i, j) = table[pixel];
				frame.mask.pixels[j * width + i] = tag;
				at = depth;
			}
		}
	}

	// Screen-aligned in yaw only. Using the world vertical here keeps
	// characters and trees standing on the same plane as the buildings.
	template <class Sample>
	void TownPlane(float right, float depth, float pivot, float top, int w, int h, Sample sample, uint16_t tag = 0)
	{
		const projection::Lens lens { width, height, horizon, focal, Near };
		const auto point = [&](float u, float v) {
			return tilt.Rotate({ right + (u - pivot) / PixelsPerTile,
			    Eye + pose.bob + (v - top) / PixelsPerTile, depth, u, v });
		};
		const auto &light = Shades(0, depth);
		const auto paint = [&](int i, int j, float d, float u, float v) {
			auto &current = frame.depth[j * width + i];
			if (d >= current) return;
			const auto pixel = sample(std::clamp(static_cast<int>(u), 0, w - 1), std::clamp(static_cast<int>(v), 0, h - 1));
			if (pixel == 0) return;
			*out.at(i, j) = light[pixel];
			frame.mask.pixels[j * width + i] = tag;
			current = d;
		};
		const auto a = point(0, 0), b = point(w, 0), c = point(w, h), d = point(0, h);
		lens.Triangle(a, b, c, paint);
		lens.Triangle(a, c, d, paint);
	}

	// Assemble a temporary, indexed view of this landmark from the running
	// engine. Cells at the far end can be outside the ordinary ray window.
	void Landmark(const town::Landmark &site)
	{
		constexpr int W = 640, H = 640, Top = 256;
		static std::array<uint8_t, W * H> canvas;
		canvas.fill(0);
		for (int diagonal = site.left + site.back; diagonal <= site.right + site.front; ++diagonal) {
			for (int x = site.left; x <= site.right; ++x) {
				const int z = diagonal - x;
				if (!site.Contains(x, z)) continue;
				const Cell *cell = frame.DrawCellAt(x, z, true);
				if (!cell || !cell->raised) continue;
				const int col = W / 2 + (x - site.x - z + site.z) * 32 - 32;
				const int row = Top + 240 + (x - site.x + z - site.z) * 16;
				const int left = std::max(0, -col), right = std::min(TILE_WIDTH, W - col);
				if (left >= right) continue;
				for (int y = std::max(0, row - H + 1); y <= std::min(row, cell->crown); ++y) {
					const auto *src = cell->base - y * TILE_WIDTH;
					for (int u = left; u < right; ++u)
						if (src[u]) canvas[(row - y) * W + col + u] = src[u];
				}
			}
		}
		const auto camera = [&](town::Corner corner) {
			const float x = corner.p.x - pose.x, z = corner.p.z - pose.z;
			return tilt.Rotate({ z * forwardX - x * forwardZ, Eye + pose.bob - corner.p.h,
				x * forwardX + z * forwardZ, corner.uv.u * .8F, Top + corner.uv.v * .8F });
		};
		const auto paint = [&](int i, int j, float depth, float u, float v) {
			auto &current = frame.depth[j * width + i];
			if (depth >= current || depth > Radius + 3) return;
			auto pixel = canvas[std::clamp(static_cast<int>(v), 0, H - 1) * W + std::clamp(static_cast<int>(u), 0, W - 1)];
			if (site.site == town::Church && pixel == 0) {
				// Fill gaps hidden by the native roof with masonry from the porch.
				pixel = canvas[(Top + 219 + (static_cast<int>(v) % 64)) * W + 256 + (static_cast<int>(u) % 22)];
			}
			if (site.site == town::Forge || site.site == town::Church) {
				const float size = depth / focal;
				const float right = (i + .5F - width * .5F) * size;
				const float forward = tilt.Forward(j + .5F - horizon, focal) * size;
				const bool forge = site.site == town::Forge;
				const float x = pose.x + forwardX * forward - forwardZ * right - (forge ? 61.37F : 25.F);
				const float z = pose.z + forwardZ * forward + forwardX * right - (forge ? 60.42F : 27.02F);
				const float y = Eye + pose.bob - tilt.Down(j + .5F - horizon, focal) * size - (forge ? .95F : .08F);
				const float glow = (forge ? 19.F : 12.F) / (1 + 2 * (x * x + z * z + y * y));
				pixel = TownLight().warm[std::clamp(static_cast<int>(glow), 0, 15)][pixel];
			}
			*out.at(i, j) = Shades(0, depth * .8F)[pixel];
			current = depth;
		};
		const projection::Lens lens { width, height, horizon, focal, Near };
		const auto draw = [&](town::Corner a, town::Corner b, town::Corner c) {
			lens.Triangle(camera(a), camera(b), camera(c), paint);
		};
		town::Model<decltype(draw)> model { draw };
		model.Render(site.site);
	}

	// Runs of dry stone turn at right angles. Joining them as one flat
	// prop folds the far leg into the sky when viewed from a corner.
	void Boundary(int x, int z, bool alongX, const Cell &cell)
	{
		const float dx = x - pose.x, dz = z - pose.z;
		if (dx * forwardX + dz * forwardZ < -1) return;
		const projection::Lens lens { width, height, horizon, focal, Near };
		const auto vertex = [&](float a, float b, float h, float u, float v) {
			const float rx = dx + (alongX ? a : b), rz = dz + (alongX ? b : a);
			return tilt.Rotate({ rz * forwardX - rx * forwardZ, Eye + pose.bob - h,
			    rx * forwardX + rz * forwardZ, u, v });
		};
		// Unskew the top edge of the original wall before projecting
		// its face. Ignore the terrain painted along its bottom edge.
		int edge[TILE_WIDTH], extent[TILE_WIDTH], source[TILE_WIDTH];
		int count = 0;
		for (int i = 0; i < TILE_WIDTH; ++i) {
			int y = cell.crown;
			while (y > 0 && !cell.base[i - y * TILE_WIDTH]) --y;
			edge[i] = y;
			while (y > 0 && cell.base[i - y * TILE_WIDTH]) --y;
			extent[i] = std::min(21, edge[i] - y);
			// Keep full columns of rock and skip grass at strip ends.
			if (extent[i] >= 12 && edge[i] >= 30) source[count++] = i;
		}
		const auto paint = [&](int i, int j, float depth, float u, float v) {
			auto &old = frame.depth[j * width + i];
			if (depth >= old || depth > Radius) return;
			const int texel = std::clamp(static_cast<int>(u), 0, 31);
			uint8_t pixel;
			if (count >= 12) {
				const int col = source[texel * count / 32];
				const int row = edge[col] - static_cast<int>(v * extent[col] / 29);
				pixel = cell.base[col - row * TILE_WIDTH];
			} else {
				// The end cap of a turn may have no visible side at all.
				const int l = Stone::Block(32 * (x + z) + texel, 30 - static_cast<int>(v));
				pixel = TownLight().rock[std::clamp(l, 0, 63)];
			}
			*out.at(i, j) = Shades(0, depth)[pixel];
			old = depth;
		};
		const auto quad = [&](auto a, auto b, auto c, auto d) {
			lens.Triangle(a, b, c, paint);
			lens.Triangle(a, c, d, paint);
		};
		constexpr float Half = .19F;
		const float h = .86F + .025F * Stone::Grain(x, z);
		for (float side : { -Half, Half }) {
			quad(vertex(-.5F, side, h, 0, 3), vertex(.5F, side, h, 32, 3),
			    vertex(.5F, side, 0, 32, 28), vertex(-.5F, side, 0, 0, 28));
			const float end = side < 0 ? -.5F : .5F;
			quad(vertex(end, -Half, h, 6, 3), vertex(end, Half, h, 20, 3),
			    vertex(end, Half, 0, 20, 26), vertex(end, -Half, 0, 6, 26));
		}
		quad(vertex(-.5F, -Half, h, 0, 0), vertex(.5F, -Half, h, 32, 0),
		    vertex(.5F, Half, h, 32, 9), vertex(-.5F, Half, h, 0, 9));
	}

	// Town art spans adjacent cells. Keep each connected facade in its
	// original isometric alignment, using the front row for its foot line.
	void Town()
	{
		std::array<bool, Span * Span> visited {};
		if (GetTownRegistry().GetCurrentTown().value_or(TristramTownId) == TristramTownId) {
			for (const auto &wall : town::Walls) {
				for (int n = 0; n < wall.count; ++n) {
					const int x = wall.x + (wall.alongX ? n : 0), z = wall.z + (wall.alongX ? 0 : n);
					const auto *cell = frame.DrawCellAt(x, z);
					if (!cell || cell->ground || !cell->raised || cell->crown > 70) continue;
					Boundary(x, z, wall.alongX, *cell);
					visited[(z - frame.origin.y + Radius) * Span + x - frame.origin.x + Radius] = true;
				}
			}
			for (const auto &site : town::Landmarks) {
				constexpr int Reach = Radius + 4;
				if (site.left > frame.origin.x + Reach || site.right < frame.origin.x - Reach
				    || site.back > frame.origin.y + Reach || site.front < frame.origin.y - Reach
				    || !TileHasAny({ site.x, site.z }, TileProperties::Solid)) continue;
				Landmark(site);
				for (int j = 0; j < Span; ++j)
					for (int i = 0; i < Span; ++i)
						if (site.Contains(frame.origin.x + i - Radius, frame.origin.y + j - Radius))
							visited[j * Span + i] = true;
			}
		}
		std::vector<Point> group;
		const auto corner = frame.origin - Displacement { Radius, Radius };
		const auto enqueue = [&](int x, int z) {
			const int i = x - corner.x, j = z - corner.y;
			if (i < 0 || i >= Span || j < 0 || j >= Span) return;
			const int index = j * Span + i;
			if (visited[index]) return;
			visited[index] = true;
			const auto *cell = frame.DrawCellAt(x, z);
			if (cell && cell->raised) group.emplace_back(x, z);
		};
		for (int id = 0; id < Span * Span; ++id) {
			group.clear();
			enqueue(corner.x + id % Span, corner.y + id / Span);
			if (group.empty()) continue;
			float centerX = 0, centerZ = 0;
			// Measure the projected ground line across columns of the facade.
			constexpr int Half = Span * 32;
			std::array<int, 2 * Half> baseline;
			baseline.fill(-10000);
			int minU = 2 * Half, maxU = 0;
			auto offset = [&](Point p) {
				return Half + ((p.x - p.y) - (frame.origin.x - frame.origin.y)) * 32 - 32;
			};
			for (size_t i = 0; i < group.size(); ++i) {
				const Point p = group[i];
				centerX += p.x;
				centerZ += p.y;
				const auto &cell = *frame.DrawCellAt(p.x, p.y);
				const int first = offset(p);
				minU = std::min(minU, first);
				maxU = std::max(maxU, first + 63);
				for (int u = 0; u < 64; ++u) {
					const int edge = 31 - std::abs(u - 32) / 2;
					if (cell.ground) continue;
					for (int row = edge; row < 47; ++row) {
						if (!cell.base[u - row * TILE_WIDTH]) continue;
						baseline[first + u] = std::max(baseline[first + u], (p.x + p.y) * 16 - edge);
						break;
					}
				}
				enqueue(p.x + 1, p.y);
				enqueue(p.x - 1, p.y);
				enqueue(p.x, p.y + 1);
				enqueue(p.x, p.y - 1);
				enqueue(p.x + 1, p.y - 1);
				enqueue(p.x - 1, p.y + 1);
			}
			centerX /= group.size();
			centerZ /= group.size();
			const float x = centerX - pose.x, z = centerZ - pose.z;
			const float forward = x * forwardX + z * forwardZ;
			const float right = z * forwardX - x * forwardZ;
			const float range = std::sqrt(x * x + z * z);
			if (range < .45F || range > Radius || forward < -.7F * range) continue;
			// A roof or canopy may extend past the ground contact on both sides.
			// Continue the nearest base underneath it at the isometric 2:1 slope.
			for (int a = minU + 1; a <= maxU; ++a)
				baseline[a] = std::max(baseline[a], baseline[a-1] - (a & 1));
			for (int a = maxU - 1; a >= minU; --a)
				baseline[a] = std::max(baseline[a], baseline[a+1] - (a & 1));
			// Average the contact line over one diamond in either direction.
			// Otherwise every tile imprints a sawtooth on the roof and eaves.
			std::array<int, 2 * Half + 1> integral {};
			for (int a = minU; a <= maxU; ++a)
				integral[a + 1] = integral[a] + baseline[a];
			for (int a = minU; a <= maxU; ++a) {
				const int l = std::max(minU, a - 56);
				const int r = std::min(maxU, a + 56) + 1;
				baseline[a] = (integral[r] - integral[l]) / (r - l);
			}
			// A well or a boulder has one foot line. Shearing each
			// column independently tilts the rim of the well.
			if (group.size() <= 6) {
				const int foot = *std::max_element(baseline.begin() + minU, baseline.begin() + maxU + 1);
				std::fill(baseline.begin() + minU, baseline.begin() + maxU + 1, foot);
			}
			// Smaller props keep their silhouette. Resolve the per-column
			// ground offset before applying the pitched projection.
			const float center = Half + ((centerX - centerZ) - (frame.origin.x - frame.origin.y)) * 32;
			std::sort(group.begin(), group.end(), [](Point a, Point b) { return a.x + a.y < b.x + b.y; });
			for (const Point p : group) {
				const auto &cell = *frame.DrawCellAt(p.x, p.y);
				const int first = offset(p);
				const int base = (p.x + p.y) * 16;
				const int top = cell.crown + 1 - base + *std::max_element(baseline.begin() + first, baseline.begin() + first + 64);
				if (top <= 0) continue;
				TownPlane(right, forward, center - first, top, 64, top, [&](int u, int v) -> uint8_t {
					const int sy = top - v - 1 + base - baseline[first + u];
					const int edge = cell.ground ? 31 - std::abs(u - 32) / 2 : 0;
					if (sy < edge || sy > cell.crown) return 0;
					return cell.base[u - sy * TILE_WIDTH];
				});
			}
		}
	}

	// A small light halo follows each visible brazier. Test the depth
	// before adding warmth, including when a post disappears behind a door.
	void Glow(float cx, float cy, float depth, float radius, float intensity = 1)
	{
		const int x = static_cast<int>(cx), y = static_cast<int>(cy);
		if (x < 0 || x >= width || y < 0 || y >= height || frame.depth[y * width + x] < depth) return;
		for (int j = std::max(0, static_cast<int>(cy - radius)); j < height && j < cy + radius; ++j) {
			auto *row = out.at(0, j);
			for (int i = std::max(0, static_cast<int>(cx - radius)); i < width && i < cx + radius; ++i) {
				if (frame.depth[j * width + i] < depth) continue;
				const float r2 = ((i - cx) * (i - cx) + (j - cy) * (j - cy)) / (radius * radius);
				const float haze = 16 / (1 + 10 * r2) - 1;
				if (haze <= 0) continue;
				const int level = std::min(15, static_cast<int>(haze * intensity + ((i ^ (j * 2)) & 3) * .25F));
				row[i] = stone->fire[level][row[i]];
			}
		}
	}

	// The flame is an animated object but the brazier and its post belong
	// to the floor tile. Keep the two at the same depth and scale.
	void Lamp(Point p, int animation)
	{
		const auto *cell = frame.DrawCellAt(p.x, p.y);
		if (!cell) return;
		const float x = p.x - pose.x, z = p.y - pose.z;
		const float depth = x * forwardX + z * forwardZ;
		if (depth < .35F || depth > Radius) return;
		const float scale = focal / (depth * PixelsPerTile);
		const float middle = width * .5F + (z * forwardX - x * forwardZ) * focal / depth;
		const float foot = horizon + (Eye + pose.bob) * focal / depth;
		const float pulse = actors::Pulse(animation, p.x, p.y);
		Glow(middle, foot - 60 * scale, depth, 45 * scale * pulse, pulse);
		Glow(middle, foot - 28 * scale, depth, 76 * scale * pulse, .32F*pulse);
		for (int j = std::max(0, static_cast<int>(foot - 64 * scale)); j < height && j < foot; ++j) {
			const int v = static_cast<int>((foot - j) / scale) + 16;
			for (int i = std::max(0, static_cast<int>(middle - 14 * scale)); i < width && i < middle + 14 * scale; ++i) {
				const int u = std::clamp(static_cast<int>((i - middle) / scale + 32), 0, 63);
				if (v <= 31 - std::abs(u - 32) / 2) {
					if (std::abs(u - 32) <= (v < 20 ? 6 : 1) && frame.depth[j * width + i] > depth) {
						*out.at(i, j) = stone->color((u == 31 ? 32 : 10) + Stone::Grain(u, v), cell->light);
						frame.depth[j * width + i] = depth;
					}
					continue;
				}
				const auto pixel = cell->base[u - v * TILE_WIDTH];
				float &at = frame.depth[j * width + i];
				if (pixel && at > depth) {
					at = depth;
					*out.at(i, j) = pixel;
				}
			}
		}
	}

	void Weapon()
	{
		using namespace equipment;
		const Player &player = *MyPlayer;
		if (leveltype == DTYPE_TOWN || player._pmode == PM_SPELL)
			return;
		const auto &left = player.InvBody[INVLOC_HAND_LEFT];
		const auto &right = player.InvBody[INVLOC_HAND_RIGHT];
		const auto usable = [](const Item &item) {
			return !item.isEmpty() && item._iStatFlag && (item.isWeapon() || item.isShield());
		};
		if (!usable(left) && !usable(right))
			return;
		Motion motion;
		if (player._pmode == PM_ATTACK || player._pmode == PM_RATTACK) {
			const auto &a = player.AnimInfo;
			const float frameTime = a.currentFrame
			    + (a.tickCounterOfCurrentFrame
			          + ProgressToNextGameTick / static_cast<float>(AnimationInfo::baseValueFraction))
			        / std::max<int>(1, a.ticksPerFrame);
			motion = Attack(frameTime, player._pAFNum - 1, a.numberOfFrames);
		}
		// A fixed lens prevents a field-of-view adjustment from pushing
		// the hilt off screen. Only the equipment shares this depth pass.
		const projection::Lens lens { width, height, height * .5F, height * .74F, Near };
		auto &depth = frame.weaponDepth;
		depth.assign(frame.depth.size(), 1000.F);
		const auto point = [](V v) { return projection::Vertex { v.x, v.y, v.z, 0, 0 }; };
		// Build ramps against the active dungeon palette. Most triangles
		// cover a few dozen pixels, so select shades per face.
		struct Ramps {
			uint8_t color[equipment::Count][32];
			Ramps()
			{
				constexpr int RGB[][3] = { { 222, 230, 249 }, { 240, 169, 69 }, { 125, 75, 54 }, { 176, 90, 38 },
					{ 232, 213, 171 }, { 240, 38, 17 } };
				for (int m = 0; m < equipment::Count; ++m)
					for (int i = 0; i < 32; ++i)
						color[m][i] = Closest(RGB[m][0] * i / 31, RGB[m][1] * i / 31, RGB[m][2] * i / 31);
			}
		};
		static Ramps ramps;
		static auto paletteLevel = leveltype;
		if (paletteLevel != leveltype) {
			ramps = Ramps { };
			paletteLevel = leveltype;
		}
		// Equipment is nearer than every world surface. Exclude its pixels
		// from both the hover outline and the free-pointer click test.
		const auto paintGear = [&](int x, int y, float d, uint8_t color) {
			const int k = y * width + x;
			if (d >= depth[k]) return;
			depth[k] = d;
			frame.mask.pixels[k] = 0;
			frame.depth[k] = 0;
			*out.at(x, y) = color;
		};
		const auto triangle = [&](V a, V b, V c, Finish finish, int tone) {
			lens.Triangle(point(a), point(b), point(c), [&](int x, int y, float d, float, float) {
				const int grain = Stone::Grain(x, y) / 2;
				paintGear(x, y, d, ramps.color[finish][std::clamp(tone + grain, 2, 31)]);
			});
		};
		Model<decltype(triangle)> model { triangle };
		const float bob = pose.bob * .45F;
		const float block = player._pmode == PM_BLOCK
		    ? std::sin(3.14159265F * player.AnimInfo.getAnimationProgress() / AnimationInfo::baseValueFraction)
		    : 0;
		const auto drawHand = [&](const Item &item, float hand) {
			if (!usable(item))
				return;
			// Use the same live sprite and palette as DrawInv. Two backgrounds
			// distinguish transparent pixels from opaque palette index zero.
			const auto sprite = GetInvItemSprite(item._iCurs + CURSOR_FIRSTITEM);
			const int w = sprite.width(), h = sprite.height();
			if (w <= 0 || h <= 0 || w > frame.sprite.w() || 2 * h > frame.sprite.h())
				return;
			const auto surface = frame.sprite.subregion(0, 0, w, 2 * h);
			std::memset(surface.begin(), 0, h * surface.pitch());
			std::memset(surface.at(0, h), 255, h * surface.pitch());
			ClxDraw(surface, { 0, h - 1 }, sprite);
			ClxDraw(surface, { 0, 2 * h - 1 }, sprite);
			const auto visible = [&](int x, int y) { return *surface.at(x, y) == *surface.at(x, y + h); };
			const Bounds bounds = Measure(w, h, visible);
			if (bounds.empty())
				return;
			BowString string;
			using projection::Vertex;
			const auto paint = [&](Vertex a, Vertex b, Vertex c, bool cord = false) {
				lens.Triangle(a, b, c, [&](int x, int y, float d, float u, float v) {
					if (u < 0 || v < 0 || u >= w || v >= h) return;
					const int i = static_cast<int>(u), j = static_cast<int>(v);
					if (!visible(i, j) || (!cord && string.contains(i, j))) return;
					paintGear(x, y, d, *surface.at(i, j));
				});
			};
			if (item.isShield())
				equipment::Shield(bounds, block, bob, paint);
			else if (item._itype == ItemType::Bow)
				model.Bow(bounds, motion, bob, visible, paint, string);
			else
				model.Melee(bounds, motion, bob, visible, paint, hand);
		};
		drawHand(left, 1);
		drawHand(right, usable(left) && left.isWeapon() ? -1.F : 1.F);
	}

	void Highlight()
	{
		if (pose.u < 0 || pose.u >= 1 || pose.v < 0 || pose.v >= 1) return;
		const int x = static_cast<int>(pose.u * width);
		const int y = static_cast<int>(pose.v * height);
		const auto tag = frame.mask.Pick(x, y, pose.locked ? 5 : 2, frame.depth);
		const auto kind = frame.mask.kinds[tag];
		if (tag) hovered = { kind, frame.targets[tag - 1] };
		const auto edge = kind == picking::Kind::Enemy ? Closest(254, 69, 28)
		    : kind == picking::Kind::Loot ? Closest(103, 192, 255) : Closest(255, 197, 79);
		if (tag) {
			const auto rim = kind == picking::Kind::Enemy ? Closest(147, 34, 16)
			    : kind == picking::Kind::Loot ? Closest(56, 92, 169) : Closest(150, 83, 16);
			frame.mask.Outline(tag, frame.depth, [&](int i, int j, int sx, int sy) {
				*out.at(i, j) = edge;
				*out.at(sx, sy) = rim;
			});
		}
		if (!pose.locked || width < 16 || height < 16) return;
		const auto aim = tag ? edge : Closest(239, 220, 177);
		const auto dark = Closest(12, 10, 8);
		for (int k : { -5, -4, -3, 3, 4, 5 }) {
			*out.at(x + k, y + 1) = dark;
			*out.at(x + 1, y + k) = dark;
			*out.at(x + k, y) = aim;
			*out.at(x, y + k) = aim;
		}
	}

	void Occupants()
	{
		if (leveltype != DTYPE_TOWN) {
			for (int z=frame.origin.y-Radius;z<=frame.origin.y+Radius;++z) {
				for (int x=frame.origin.x-Radius;x<=frame.origin.x+Radius;++x) {
					const Point p{x,z};
					if (!Visible(p) || !IsTileLit(p) || dLight[x][z]>=LightsMax) continue;
					const int id=dMonster[x][z]-1;
					if (id<0 || static_cast<size_t>(id)>=MaxMonsters) continue;
					const auto &m=Monsters[id];
					if (!m.animInfo.sprites || m.hasNoLife() || (m.flags & MFLAG_HIDDEN)) continue;
					const auto pos=WalkPosition(m.position,m.animInfo,m.isWalking());
					Shadow(pos.x-pose.x,pos.z-pose.z);
				}
			}
		}
		for (int z = frame.origin.y - Radius; z <= frame.origin.y + Radius; ++z) {
			for (int x = frame.origin.x - Radius; x <= frame.origin.x + Radius; ++x) {
				const Point p { x, z };
				if (!Visible(p)) continue;
				const int light = dLight[x][z];
				if (light >= LightsMax) continue;
				const auto dead = static_cast<uint8_t>(dCorpse[x][z]);
				if ((dead & 31) != 0) {
					const auto &corpse = Corpses[(dead & 31) - 1];
					if (corpse.sprites) {
						const auto facing = actors::Facing(dead >> 5, x - pose.x, z - pose.z);
						const bool directional = corpse.sprites->isSheet() && corpse.sprites->sheet().numLists() >= 8;
						const auto list = corpse.spritesForDirection(static_cast<Direction>(directional ? facing : 0));
						if (corpse.frame >= 0 && static_cast<unsigned>(corpse.frame) < list.numSprites())
							Billboard(p, list[corpse.frame], light);
					}
				}
				const auto *obj = FindObjectAtPosition(p, false);
				if (stone && obj && obj->_otype == OBJ_L1LIGHT) Lamp(p, obj->_oAnimFrame);
				if (obj && obj->_oAnimData && obj->_oAnimFrame > 0)
					Billboard(p, obj->currentSprite(), obj->applyLighting ? light : 0, 0, nullptr,
					    obj->canInteractWith() && !obj->IsDisabled() ? picking::Kind::Object : picking::Kind::None);
				if (dItem[x][z] > 0) {
					const auto &anim = Items[dItem[x][z] - 1].AnimInfo;
					if (anim.sprites) Billboard(p, anim.currentSprite(), light, 0, nullptr, picking::Kind::Loot);
				}
				const int id = dMonster[x][z] - 1;
				if (id < 0) continue;
				if (leveltype == DTYPE_TOWN) {
					if (static_cast<size_t>(id) < Towners.size() && Towners[id].anim)
						Billboard(p, Towners[id].currentSprite(), light, 0, nullptr, picking::Kind::Villager);
				} else if (static_cast<size_t>(id) < MaxMonsters && IsTileLit(p)) {
					const auto &m = Monsters[id];
					if (m.animInfo.sprites && !(m.flags & MFLAG_HIDDEN))
						Billboard(p, m.animInfo.currentSprite(), light, 0, m.uniqueMonsterTRN.get(),
						    m.hasNoLife() || m.isPlayerMinion() ? picking::Kind::None : picking::Kind::Enemy, &m);
				}
			}
		}
		if (gbIsMultiplayer) {
			for (const auto &other : Players) {
				if (&other == MyPlayer || !other.plractive || !other.isOnActiveLevel() || !other.AnimInfo.sprites) continue;
				const Point p=other.position.tile;
				if (!Visible(p) || (leveltype!=DTYPE_TOWN && !IsTileLit(p))) continue;
				const auto step=WalkPosition(other.position, other.AnimInfo, other.isWalking());
				Billboard(p,PartySprite(other, step),dLight[p.x][p.y],0,nullptr,picking::Kind::None,nullptr,{step.x-p.x,step.z-p.y},true);
			}
		}
		for (const auto &m : Missiles) {
			const Point p = m.position.tileForRendering;
			if (!Visible(p) || !m._miDrawFlag || !m._miAnimData || m._miAnimFrame<=0
			    || static_cast<unsigned>(m._miAnimFrame) > m._miAnimData->numSprites()) continue;
			const auto delta=m.position.offsetForRendering;
			const bool flying=m.position.velocity!=Displacement{};
			const auto offset=flying?actors::MissileOffset(delta.deltaX,delta.deltaY):actors::Offset{};
			const float lift=flying?.73F:0.F;
			if (stone && (m._mitype==MissileID::Firebolt || m._mitype==MissileID::Fireball || m._mitype==MissileID::FireArrow)) {
				const float x=p.x+offset.x-pose.x, z=p.y+offset.z-pose.z;
				const float d=x*forwardX+z*forwardZ;
				if (d>.35F && d<Radius) Glow(width*.5F+(z*forwardX-x*forwardZ)*focal/d,
				    horizon+(Eye+pose.bob-lift-.32F)*focal/d,d,.9F*focal/d,.72F);
			}
			Billboard(p, (*m._miAnimData)[m._miAnimFrame - 1], m._miLightFlag ? dLight[p.x][p.y] : 0,
			    lift, nullptr, malocchio::IsPortal(m) ? picking::Kind::Portal : picking::Kind::None, nullptr, offset);
		}
	}
};

// Only the latest playable frame can receive pointer actions.
const Frame *clickFrame = nullptr;

void DrawPerspective(const Surface &out, const Pose &pose, int height, bool busy)
{
	static Frame frame;
	if (!frame.cells.surface || !frame.sprite.surface || height <= 0) return;
	frame.origin = MyPlayer->position.tile;
	if (leveltype == DTYPE_TOWN) {
		const Point center { static_cast<int>(std::round(pose.x)), static_cast<int>(std::round(pose.z)) };
		if (InDungeonBounds(center)) frame.origin = center;
	}
	frame.tile.fill({});
	frame.mask.Begin(out.w(), height);
	frame.targets.clear();
	frame.selections.clear();
	frame.weaponDepth.clear();
	frame.next = 0;
	frame.depth.assign(static_cast<size_t>(out.w()) * height, 1000.0F);
	const float focal = height * .5F / std::tan(pose.fov * .00872664626F);
	const float horizon = height * .5F + focal * std::tan(pose.pitch);
	Camera view { frame, out, pose, std::sin(pose.yaw), -std::cos(pose.yaw), horizon, focal, out.w(), height };
	if (leveltype == DTYPE_TOWN) {
		view.tilt = { std::cos(pose.pitch), std::sin(pose.pitch) };
		view.horizon = height * .5F;
	}
	if (leveltype == DTYPE_CATHEDRAL) view.Cathedral();
	view.Ground();
	if (leveltype == DTYPE_TOWN)
		view.Town();
	else
		view.Walls();
	view.Occupants();
	if (!busy)
		view.Weapon();
	view.Highlight();
	if (!busy && !pose.locked) clickFrame = &frame;
	if (!pose.locked && pose.u >= 0 && pose.u < 1 && pose.v >= 0 && pose.v < 1) {
		const Point pointer { static_cast<int>(pose.u * out.w()),
			static_cast<int>(pose.v * height) + GetInvItemSize(CURSOR_HAND).height - 1 };
		__real__ZN10devilution18DrawSoftwareCursorERKNS_7SurfaceENS_7PointOfIiEEi(
		    out.subregionY(0, height), pointer, CURSOR_HAND);
	}
}

bool CameraCursor = false;

void DrawCameraLayer(const Surface &out)
{
	Pose pose {};
	const auto panel = GetMainPanel();
	const bool unsafe = !gbRunGame || (gbIsMultiplayer && !InBrowserGame()) || ChatFlag || !MyPlayer || !pDungeonCels || MyPlayer->hasNoLife();
	const bool busy = unsafe || InGameMenu() || PauseMode != 0 || IsLeftPanelOpen() || IsRightPanelOpen()
	    || IsPlayerInStore() || qtextflag || SpellSelectFlag || pcurs != CURSOR_HAND;
	CameraCursor = false;
	clickFrame = nullptr;
	hovered = {};
	// Use the same walk fraction as the native isometric camera without
	// first rounding the position to an isometric pixel.
	const auto eye = unsafe ? stride::Position {} : WalkPosition(MyPlayer->position, MyPlayer->AnimInfo, MyPlayer->isWalking());
	if (ReadCamera(&pose.x, out.w(), gnScreenHeight, panel.position.y, busy, eye.x, eye.z, eye.bob) && !unsafe) {
		CameraCursor = !busy && pose.u >= 0 && pose.u < 1 && pose.v >= 0 && pose.v < 1;
		if (busy) {
			pose.u = -1;
			pose.locked = 0;
		}
		DrawPerspective(out, pose, std::min<int>(gnViewportHeight, out.h()), busy);
	}
}
} // namespace

// Resolve the actual mouse-down position, even if the mouse moved after
// the last render. Return a compact selection, never the framebuffer.
extern "C" EMSCRIPTEN_KEEPALIVE int MalocchioPick(float u, float v)
{
	if (!clickFrame || !(u >= 0 && v >= 0 && u < 1 && v < 1)) return 0;
	const Frame &frame = *clickFrame;
	const int x = static_cast<int>(u * frame.mask.width);
	const int y = static_cast<int>(v * frame.mask.height);
	const auto tag = frame.mask.Pick(x, y, 2, frame.depth);
	return tag ? frame.selections[tag - 1] : 0;
}

// DrawView calls the automap before item labels when Tab is active.
// Insert the camera exactly once, before the first native overlay. Keep
// the engine's own map scale, exploration mask and interface ordering.
extern "C" void __real__ZN10devilution11DrawAutomapERKNS_7SurfaceE(const devilution::Surface &);
extern "C" void __wrap__ZN10devilution11DrawAutomapERKNS_7SurfaceE(const devilution::Surface &out)
{
	DrawCameraLayer(out);
	__real__ZN10devilution11DrawAutomapERKNS_7SurfaceE(out);
}

extern "C" void __real__ZN10devilution18DrawItemNameLabelsERKNS_7SurfaceE(const devilution::Surface &);
extern "C" void __wrap__ZN10devilution18DrawItemNameLabelsERKNS_7SurfaceE(const devilution::Surface &out)
{
	if (!devilution::AutomapActive)
		DrawCameraLayer(out);
	__real__ZN10devilution18DrawItemNameLabelsERKNS_7SurfaceE(out);
}

// In captured mouse look the reticle replaces the stationary SDL glove.
// In free look the camera has already drawn the glove at the browser pointer.
extern "C" void __wrap__ZN10devilution18DrawSoftwareCursorERKNS_7SurfaceENS_7PointOfIiEEi(const devilution::Surface &out, devilution::Point p, int cursor)
{
	if (!CameraCursor || !devilution::gbRunGame || cursor != devilution::CURSOR_HAND)
		__real__ZN10devilution18DrawSoftwareCursorERKNS_7SurfaceENS_7PointOfIiEEi(out, p, cursor);
}

// Mirror the visible silhouette in the native info box. This selection only
// lives for the draw call and never becomes an input or a controller target.
extern "C" void __real__ZN10devilution11DrawInfoBoxERKNS_7SurfaceE(const devilution::Surface &);
extern "C" void __wrap__ZN10devilution11DrawInfoBoxERKNS_7SurfaceE(const devilution::Surface &out)
{
	using namespace devilution;
	if (!CameraCursor || !gbRunGame || pcurs != CURSOR_HAND) {
		__real__ZN10devilution11DrawInfoBoxERKNS_7SurfaceE(out);
		return;
	}
	malocchio::CursorScope restore;
	const auto p = hovered.tile;
	const auto kind = hovered.kind;
	pcursmonst = (kind == picking::Kind::Enemy || kind == picking::Kind::Villager) ? dMonster[p.x][p.y] - 1 : -1;
	pcursitem = kind == picking::Kind::Loot ? dItem[p.x][p.y] - 1 : -1;
	ObjectUnderCursor = kind == picking::Kind::Object ? FindObjectAtPosition(p, false) : nullptr;
	PlayerUnderCursor = nullptr;
	__real__ZN10devilution11DrawInfoBoxERKNS_7SurfaceE(out);
}
