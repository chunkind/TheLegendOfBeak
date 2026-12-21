#pragma once

#include "VillageMap.h"
#include "Enum.pb.h"

namespace Fishing
{
	constexpr int RodPrice = 300;
	constexpr int BiteMs = 2000;
	constexpr int ShopX = 38, ShopY = 61;

	inline bool AtShop(VillageMap::Id map, int x, int y)
	{
		return map == VillageMap::Neuti95Id && y == ShopY + 1 &&
			x >= ShopX - 2 && x <= ShopX + 2;
	}

	constexpr Protocol::ITEM_TYPE Species[]{
		Protocol::ITEM_TYPE_CRUCIAN, Protocol::ITEM_TYPE_CARP, Protocol::ITEM_TYPE_CATFISH,
		Protocol::ITEM_TYPE_SMELT, Protocol::ITEM_TYPE_MANDARIN
	};

	// Catch rolls, saved records and the in-game guide share the same limits.
	struct LengthRange { int shortest, longest; };
	constexpr LengthRange Lengths(Protocol::ITEM_TYPE type)
	{
		switch (type)
		{
		case Protocol::ITEM_TYPE_CRUCIAN: return { 10, 40 };
		case Protocol::ITEM_TYPE_CARP: return { 25, 90 };
		case Protocol::ITEM_TYPE_CATFISH: return { 20, 80 };
		case Protocol::ITEM_TYPE_SMELT: return { 6, 16 };
		case Protocol::ITEM_TYPE_MANDARIN: return { 18, 55 };
		default: return { 0, 0 };
		}
	}

	constexpr int MinCm(Protocol::ITEM_TYPE type) { return Lengths(type).shortest; }
	constexpr int MaxCm(Protocol::ITEM_TYPE type) { return Lengths(type).longest; }
	constexpr bool IsFish(Protocol::ITEM_TYPE type) { return MaxCm(type) > 0; }

	// Only a size band is public while the fish is still in the water.
	constexpr int ShadowSize(int cm)
	{
		return cm <= 16 ? 1 : cm <= 27 ? 2 : cm <= 41 ? 3 : cm <= 60 ? 4 : 5;
	}

	inline int Price(Protocol::ITEM_TYPE type)
	{
		switch (type)
		{
		case Protocol::ITEM_TYPE_ROD: return RodPrice;
		case Protocol::ITEM_TYPE_CRUCIAN: return 40;
		case Protocol::ITEM_TYPE_CARP: return 80;
		case Protocol::ITEM_TYPE_CATFISH: return 90;
		case Protocol::ITEM_TYPE_SMELT: return 70;
		case Protocol::ITEM_TYPE_MANDARIN: return 180;
		default: return 0;
		}
	}

	inline const wchar_t* Name(Protocol::ITEM_TYPE type)
	{
		switch (type)
		{
		case Protocol::ITEM_TYPE_ROD: return L"대나무 낚싯대";
		case Protocol::ITEM_TYPE_CRUCIAN: return L"붕어";
		case Protocol::ITEM_TYPE_CARP: return L"잉어";
		case Protocol::ITEM_TYPE_CATFISH: return L"메기";
		case Protocol::ITEM_TYPE_SMELT: return L"빙어";
		case Protocol::ITEM_TYPE_MANDARIN: return L"쏘가리";
		default: return L"";
		}
	}

	struct Spot
	{
		int x, y;
		Protocol::DIR_TYPE dir;
	};

	// The authored ice mask marks open water in every season. Allow for the
	// stone bank or the bridge rail, but never skip over an intervening island.
	inline bool FindSpot(VillageMap::Id map, int x, int y, Protocol::DIR_TYPE facing, Spot& result)
	{
		const auto& terrain = VillageMap::Map(map);
		if (terrain.ice.none()) return false;
		const auto aim = [&](Protocol::DIR_TYPE dir)
		{
			const int dx = (dir == Protocol::DIR_TYPE_RIGHT) - (dir == Protocol::DIR_TYPE_LEFT);
			const int dy = (dir == Protocol::DIR_TYPE_DOWN) - (dir == Protocol::DIR_TYPE_UP);
			bool found = false;
			for (int step = 1; step <= 3; ++step)
			{
				const int tx = x + dx * step, ty = y + dy * step;
				if (terrain.IsIce(tx, ty))
				{
					result = { tx, ty, dir };
					found = true;
				}
				else if (found) break;
			}
			return found;
		};
		if (Protocol::DIR_TYPE_IsValid(facing) && aim(facing)) return true;
		for (auto dir : { Protocol::DIR_TYPE_DOWN, Protocol::DIR_TYPE_RIGHT, Protocol::DIR_TYPE_LEFT, Protocol::DIR_TYPE_UP })
			if (dir != facing && aim(dir)) return true;
		return false;
	}
}
