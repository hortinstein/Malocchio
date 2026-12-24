void ObserveSessionTick();
bool InBrowserGame();
// Malocchio browser adapter. Additional translation unit for DevilutionX.
// No writes to player, world, simulation, or save data. Cursor selection is
// scoped to a single controller action, just as for an alternate input device.
#include <emscripten.h>
#include <algorithm>
#include <array>
#include <cstdlib>

#include "automap.h"
#include "control/control.hpp"
#include "controls/plrctrls.h"
#include "cursor.h"
#include "diablo.h"
#include "game_mode.hpp"
#include "items.h"
#include "levels/dun_tile_data.hpp"
#include "levels/tile_properties.hpp"
#include "levels/trigs.h"
#include "monster.h"
#include "minitext.h"
#include "stores.h"
#include "msg.h"
#include "objects.h"
#include "cursor_scope.hpp"
#include "selection.hpp"

namespace {
using namespace devilution;

enum Cell : uint8_t {
	Floor, Wall, Door, Enemy, Npc, Loot, Prop, Exit, PortalCell
};

Cell Describe(Point p)
{
	if (leveltype != DTYPE_TOWN && !IsTileVisible(p))
		return Wall;
	auto *object = FindObjectAtPosition(p, false);
	if (object && object->isDoor() && !IsTileWalkable(p))
		return Door;
	const int id = std::abs(dMonster[p.x][p.y]) - 1;
	if (id >= 0) {
		if (leveltype == DTYPE_TOWN)
			return Npc;
		const auto &monster = Monsters[id];
		if (IsTileLit(p) && !monster.hasNoLife() && !monster.isPlayerMinion() && (monster.flags & MFLAG_HIDDEN) == 0)
			return Enemy;
	}
	if (object && object->canInteractWith() && !object->IsDisabled())
		return Prop;
	if (!IsTileWalkable(p))
		return Wall;
	if (dItem[p.x][p.y] > 0)
		return Loot;
	return Floor;
}

EM_JS(int, Exchange, (const uint8_t *cells, int w, int h, int x, int z, int hp, int life, int mp, int mana, int level, int type, int ranged), {
	if (!Module['malocchio']) return 0;
	return Module['malocchio'](HEAPU8.subarray(cells,cells+w*h), w,h,x,z,hp,life,mp,mana,level,type,ranged);
});

void Input(int command, Point origin)
{
	const bool cast = command < 0;
	command &= 0x7fffffff;
	int action = command >> 16;
	if (cast && (!(command >> 20) || ((command >> 16) & 15) != static_cast<int>(picking::Kind::Enemy))) return;
	const Point p { (command >> 8) & 255, command & 255 };
	if (!InDungeonBounds(p) || !MyPlayer->CanChangeAction())
		return;
	// Recheck the visible type and slot after the engine tick. Never
	// redirect a stale click to a different entity on the same tile.
	if (command >> 20) {
		const auto kind = static_cast<picking::Kind>((command >> 16) & 15);
		if (malocchio::Selection(kind, p) != command) return;
		const Cell cell = Describe(p);
		if ((kind == picking::Kind::Enemy && cell != Enemy)
		    || (kind == picking::Kind::Villager && cell != Npc)
		    || (kind == picking::Kind::Loot && cell != Loot)
		    || (kind == picking::Kind::Object && cell != Door && cell != Prop)) return;
		if (kind == picking::Kind::Portal && cell != Floor) return;
		action = cast ? 3 : cell == Enemy ? 2 : 4;
	}
	const int distance = origin.WalkingDistance(p);
	if (action == 1) {
		if (distance == 1 && IsTileWalkable(p) && CanStep(origin, p) && dMonster[p.x][p.y] == 0)
			NetSendCmdLoc(MyPlayerId, true, CMD_WALKXY, p);
		return;
	}
	if (action == 5 || action == 6) {
		UseBeltItem(action == 5 ? BeltItemType::Healing : BeltItemType::Mana);
		return;
	}
	if (distance > 12 || (action == 4 && distance > 1))
		return;
	const Cell cell = Describe(p);
	malocchio::CursorScope restore;
	cursPosition = p;
	MousePosition = { 0, 0 };
	PlayerUnderCursor = nullptr;
	pcursmissile = nullptr;
	pcurstrig = -1;
	if (action == 4 && cell == Floor) {
		pcursmissile = malocchio::PortalAt(p);
		for (int i = 0; i < numtrigs; ++i)
			if (trigs[i].position == p) pcurstrig = i;
	}
	pcursmonst = (cell == Enemy || cell == Npc) ? std::abs(dMonster[p.x][p.y]) - 1 : -1;
	ObjectUnderCursor = (cell == Door || cell == Prop) ? FindObjectAtPosition(p, false) : nullptr;
	pcursitem = cell == Loot ? dItem[p.x][p.y] - 1 : -1;
	if (action == 2 && cell == Enemy)
		PerformPrimaryAction();
	if (action == 3 && cell != Npc)
		CheckPlrSpell(false);
	if (action == 4) {
		if (cell == Npc)
			PerformPrimaryAction();
		else if (cell == Loot || ObjectUnderCursor != nullptr || pcursmissile || pcurstrig != -1)
			PerformSecondaryAction();
	}
}
} // namespace

// wasm-ld interposition: forward the original callback exactly once, first.
// Reached only inside the active gameplay loop, never while loading a level.
extern "C" void __real__ZN10devilution25plrctrls_after_game_logicEv();
extern "C" void __wrap__ZN10devilution25plrctrls_after_game_logicEv()
{
	__real__ZN10devilution25plrctrls_after_game_logicEv();
	using namespace devilution;
	if (gbRunGame && MyPlayer != nullptr) ObserveSessionTick();
	if (!gbRunGame || (gbIsMultiplayer && !InBrowserGame()) || ChatFlag || MyPlayer == nullptr || InGameMenu()
	    || PauseMode != 0 || IsLeftPanelOpen() || IsRightPanelOpen() || IsPlayerInStore() || qtextflag
	    || SpellSelectFlag || pcurs != CURSOR_HAND || MyPlayer->hasNoLife())
		return;

	const auto &player = *MyPlayer;
	const Point origin = player.position.tile;
	static std::array<uint8_t, MAXDUNX * MAXDUNY> cells;
	cells.fill(Wall);
	for (int y = std::max(0, origin.y - 14); y <= std::min(MAXDUNY - 1, origin.y + 14); ++y)
		for (int x = std::max(0, origin.x - 14); x <= std::min(MAXDUNX - 1, origin.x + 14); ++x)
			cells[y * MAXDUNX + x] = Describe({ x, y });
	for (int i = 0; i < numtrigs; ++i) {
		const Point p = trigs[i].position;
		if (InDungeonBounds(p) && cells[p.y * MAXDUNX + p.x] == Floor)
			cells[p.y * MAXDUNX + p.x] = Exit;
	}
	for (const auto &missile : Missiles) {
		const Point p = missile.position.tile;
		if (malocchio::IsPortal(missile) && InDungeonBounds(p) && cells[p.y * MAXDUNX + p.x] == Floor)
			cells[p.y * MAXDUNX + p.x] = PortalCell;
	}
	const int command = Exchange(cells.data(), MAXDUNX, MAXDUNY, origin.x, origin.y,
	    player._pHitPoints.whole(), player._pMaxHP.whole(), player._pMana.whole(),
	    player._pMaxMana.whole(), currlevel, leveltype, player.UsesRangedWeapon());
	if (command != 0)
		Input(command, origin);
}
