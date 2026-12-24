// Observe native game boundaries and committed player kills on the game thread.
// No game state, save data, network packets or random numbers are modified.
#include <array>
#include <string>
#include <emscripten.h>

#include "diablo.h"
#include "game_mode.hpp"
#include "items.h"
#include "monster.h"
#include "multi.h"
#include "player.h"

namespace {
using namespace devilution;
bool Recording = false;
std::array<std::string, MAX_PLRS> Names;
int LastLevel = -1;

EM_JS(int, Begin, (int multiplayer), {
	const send = Module['malocchioEvent'];
	return send ? send({type:'start', multiplayer:!!multiplayer}) : 0;
});
EM_JS(void, End, (), {
	Module['malocchioEvent']({type:'end'});
});
EM_JS(void, Visit, (int level), {
	Module['malocchioEvent']({type:'level', level});
});
EM_JS(void, Roster, (int slot, const char *name, int length), {
	Module['malocchioEvent']({type:length ? 'join' : 'leave', slot, name:UTF8ToString(name, length)});
});
EM_JS(int, Kill, (int slot, const char *hero, const char *enemy, int length, int level, int remote), {
	return Module['malocchioEvent']({type:'kill', slot, name:UTF8ToString(hero),
	    enemy:UTF8ToString(enemy,length), level, source:remote ? 'peer' : 'local'});
});
EM_JS(void, Drop, (int kill, const char *name, int quality, int gold), {
	Module['malocchioEvent']({type:'drop', kill, item:UTF8ToString(name),
	    quality:['normal','magic','unique'][quality] || 'unknown', gold});
});

template <typename Forward>
void ObserveDeath(Monster &monster, const Player &player, bool remote, Forward forward)
{
	if (!Recording || monster.isPlayerMinion() || (remote && (monster.hitPoints == 0 || monster.mode == MonsterMode::Death))) {
		forward();
		return;
	}
	const auto type = monster.type().type;
	const int before = MonsterKillCounts[type];
	const int first = ActiveItemCount;
	forward();
	// M_SyncStartKill can reject a duplicate. Only record accepted deaths.
	if (MonsterKillCounts[type] <= before) return;
	const auto enemy = monster.name();
	const int kill = Kill(player.getId(), player._pName, enemy.data(), enemy.size(), currlevel, remote);
	if (kill == 0) return;
	// AllocateItem appends to ActiveItems. Observe only the synchronous
	// additions from this death. Never reveal an unidentified item's powers.
	for (int i = first; i < ActiveItemCount; ++i) {
		const auto &item = Items[ActiveItems[i]];
		if (!item.isEmpty())
			Drop(kill, item._iName, item._iMagical, item.isGold() ? item._ivalue : 0);
	}
}
} // namespace

void ObserveSessionTick()
{
	if (!Recording) return;
	if (LastLevel != currlevel) {
		LastLevel = currlevel;
		Visit(currlevel);
	}
	for (size_t slot = 0; slot < Names.size(); ++slot) {
		const auto name = slot < Players.size() && Players[slot].plractive
		    ? Players[slot].name() : std::string_view {};
		if (Names[slot] == name) continue;
		Names[slot] = name;
		Roster(slot, Names[slot].c_str(), Names[slot].size());
	}
}

extern "C" {
bool __real__ZN10devilution7NetInitEb(bool);
bool __wrap__ZN10devilution7NetInitEb(bool single)
{
	const bool started = __real__ZN10devilution7NetInitEb(single);
	if (started) {
		Names = {};
		LastLevel = -1;
		Recording = Begin(!single) != 0;
	}
	return started;
}

void __real__ZN10devilution8NetCloseEv();
void __wrap__ZN10devilution8NetCloseEv()
{
	__real__ZN10devilution8NetCloseEv();
	if (Recording) End();
	Recording = false;
}

void __real__ZN10devilution11M_StartKillERNS_7MonsterERKNS_6PlayerE(Monster &, const Player &);
void __wrap__ZN10devilution11M_StartKillERNS_7MonsterERKNS_6PlayerE(Monster &m, const Player &p)
{
	ObserveDeath(m, p, false, [&] { __real__ZN10devilution11M_StartKillERNS_7MonsterERKNS_6PlayerE(m, p); });
}

void __real__ZN10devilution15M_SyncStartKillERNS_7MonsterENS_7PointOfIiEERKNS_6PlayerE(Monster &, Point, const Player &);
void __wrap__ZN10devilution15M_SyncStartKillERNS_7MonsterENS_7PointOfIiEERKNS_6PlayerE(Monster &m, Point pos, const Player &p)
{
	ObserveDeath(m, p, true, [&] { __real__ZN10devilution15M_SyncStartKillERNS_7MonsterENS_7PointOfIiEERKNS_6PlayerE(m, pos, p); });
}
}
