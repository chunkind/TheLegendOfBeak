#pragma once

#include "VillageMap.h"

namespace Aquarium
{
	constexpr int Capacity = 3;
	constexpr int MaxGrowth = 3;
	constexpr int Left = 5, Right = 7, Row = 10;

	inline VillageMap::PlacementOffset Offset()
	{
		static const auto offset = VillageMap::HomeFixtureOffset(L"hill_aquarium");
		return offset;
	}

	inline bool IsNearby(VillageMap::Id map, int x, int y)
	{
		if (map != VillageMap::HeroHomeId) return false;
		const auto offset = Offset();
		x -= offset.x;
		y -= offset.y;
		return ((y == Row - 1 || y == Row + 1) && x >= Left && x <= Right) ||
			(y == Row && (x == Left - 1 || x == Right + 1));
	}
}
