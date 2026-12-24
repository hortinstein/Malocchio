#pragma once

#include "picking.hpp"
#include "levels/dun_tile_data.hpp"
#include "objects.h"
#include "missiles.h"

namespace malocchio {
inline bool IsPortal(const devilution::Missile &m)
{
	using namespace devilution;
	return !m._miDelFlag && (m._mitype == MissileID::TownPortal || m._mitype == MissileID::RedPortal);
}
inline devilution::Missile *PortalAt(devilution::Point p)
{
	for (auto &m : devilution::Missiles)
		if (m.position.tile == p && IsPortal(m))
			return &m;
	return nullptr;
}
// The low bytes match the existing X/Y command layout. A click also
// identifies the exact entity that painted the pixel on the last frame.
inline int Selection(picking::Kind kind, devilution::Point p)
{
	using namespace devilution;
	int slot = 0;
	switch (kind) {
	case picking::Kind::Enemy:
	case picking::Kind::Villager:
		slot = dMonster[p.x][p.y];
		break;
	case picking::Kind::Loot:
		slot = dItem[p.x][p.y];
		break;
	case picking::Kind::Portal:
		if (const auto *portal = PortalAt(p))
			slot = portal->_mitype == MissileID::RedPortal ? 1 : 3 + portal->_misource;
		break;
	case picking::Kind::Object:
		if (const auto *object = FindObjectAtPosition(p, false))
			slot = static_cast<int>(object->GetId()) + 1;
		break;
	default:
		return 0;
	}
	if (slot <= 0 || slot > 2047) return 0;
	return (slot << 20) | (static_cast<int>(kind) << 16) | (p.x << 8) | p.y;
}
} // namespace malocchio
