#pragma once
#include "Struct.pb.h"

namespace Equipment
{
	constexpr bool IsWeapon(Protocol::GearItem item)
	{
		return item == Protocol::GEAR_GLOVES || item == Protocol::GEAR_BOW;
	}

	constexpr bool IsTop(Protocol::GearItem item)
	{
		return item == Protocol::GEAR_DENIM || item == Protocol::GEAR_CATCHER ||
			item == Protocol::GEAR_WINDBREAKER || item == Protocol::GEAR_SWEATSHIRT ||
			item == Protocol::GEAR_PARKA;
	}

	constexpr bool IsBottom(Protocol::GearItem item)
	{
		return item == Protocol::GEAR_JEANS || item == Protocol::GEAR_TRACK_PANTS ||
			item == Protocol::GEAR_QUILTED_PANTS;
	}

	constexpr int Bonus(Protocol::GearItem item)
	{
		switch (item)
		{
		case Protocol::GEAR_GLOVES: return 5;
		case Protocol::GEAR_BOW: return 3;
		case Protocol::GEAR_DENIM: return 2;
		case Protocol::GEAR_CATCHER: return 4;
		case Protocol::GEAR_WINDBREAKER: return 1;
		case Protocol::GEAR_SWEATSHIRT: return 2;
		case Protocol::GEAR_PARKA: return 3;
		case Protocol::GEAR_JEANS: return 2;
		case Protocol::GEAR_TRACK_PANTS: return 1;
		case Protocol::GEAR_QUILTED_PANTS: return 3;
		default: return 0;
		}
	}
}
