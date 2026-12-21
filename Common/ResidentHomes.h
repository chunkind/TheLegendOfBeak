#pragma once
#include "VillageMap.h"

namespace ResidentHomes
{
	// Placement IDs stay the same on both sides of the door. Zero denotes a
	// non-resident (the ball) or a character already assigned to an interior.
	constexpr VillageMap::Id House(unsigned id)
	{
		constexpr VillageMap::Id neuti[] = {
			15, 16, 13, 19, 0, 12, 12, 13, 18, 0, 20, 18, 19, 20, 19, 16, 17, 17, 14
		};
		constexpr VillageMap::Id hill[] = {
			21, 21, 22, 23, 29, 28, 25, 26, 35, 24, 26, 27, 28, 30, 35, VillageMap::BlueHouseId
		};
		static_assert(sizeof(neuti) / sizeof(*neuti) == VillageMap::FirstSchoolResident, "Neuti placements");
		static_assert(sizeof(hill) / sizeof(*hill) == VillageMap::HillResidentCount, "Hill placements");

		if (id < VillageMap::FirstSchoolResident)
			return neuti[id];
		if (id >= VillageMap::FirstHillResident && id < VillageMap::FirstHillHost)
			return hill[id - VillageMap::FirstHillResident];
		return 0;
	}
}
