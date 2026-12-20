#pragma once
#include "Struct.pb.h"

namespace Equipment
{
	// These four starter items are always owned, independently of consumable slots.
	constexpr Protocol::GearItem Items[] = {
		Protocol::GEAR_GLOVES, Protocol::GEAR_BOW, Protocol::GEAR_DENIM, Protocol::GEAR_CATCHER
	};

	constexpr bool IsWeapon(Protocol::GearItem item)
	{
		return item == Protocol::GEAR_GLOVES || item == Protocol::GEAR_BOW;
	}

	constexpr bool IsArmor(Protocol::GearItem item)
	{
		return item == Protocol::GEAR_DENIM || item == Protocol::GEAR_CATCHER;
	}

	constexpr int Bonus(Protocol::GearItem item)
	{
		switch (item)
		{
		case Protocol::GEAR_GLOVES: return 5;
		case Protocol::GEAR_BOW: return 3;
		case Protocol::GEAR_DENIM: return 2;
		case Protocol::GEAR_CATCHER: return 4;
		default: return 0;
		}
	}
}
