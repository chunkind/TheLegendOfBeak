#pragma once

#include <memory>
#include "Types.h"
#include "../Common/VillageMap.h"

class Tilemap;

namespace MapEditCanvas
{
	inline constexpr RECT View{ 0, 52, 576, 564 };

	// offset is the screen position of map cell (0, 0), including the toolbar offset.
	void Paint(HDC hdc, Tilemap& tiles, VillageMap::Id mapId,
		const std::vector<VillageMap::Portal>& portals, const VillageMap::Portal* source,
		Vec2Int cursor, Vec2 offset, bool portalMode, bool showGrid, bool plainGrid, bool showCollision);
}
