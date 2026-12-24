#pragma once

#include "cursor.h"
#include "diablo.h"

namespace devilution {
struct Missile;
extern Missile *pcursmissile;
extern int pcurstrig;
}
namespace malocchio {
using namespace devilution;

struct CursorScope {
	Point position = cursPosition;
	Point mouse = MousePosition;
	int monster = pcursmonst;
	Missile *missile = pcursmissile;
	int trigger = pcurstrig;
	int8_t item = pcursitem;
	Object *object = ObjectUnderCursor;
	const Player *player = PlayerUnderCursor;
	~CursorScope()
	{
		cursPosition = position;
		MousePosition = mouse;
		pcursmonst = monster;
		pcursmissile = missile;
		pcurstrig = trigger;
		pcursitem = item;
		ObjectUnderCursor = object;
		PlayerUnderCursor = player;
	}
};

} // namespace malocchio
