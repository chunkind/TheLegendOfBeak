#pragma once

#include "VillageMap.h"
#include "Enum.pb.h"

namespace Fishing
{
	constexpr int RodPrice = 300;
	constexpr int BiteMs = 2000;
	constexpr int StormEelPercent = 3;
	constexpr int ShopX = 38, ShopY = 61;

	inline bool AtShop(VillageMap::Id map, int x, int y)
	{
		return map == VillageMap::Neuti95Id && y == ShopY + 1 &&
			x >= ShopX - 2 && x <= ShopX + 2;
	}

	constexpr Protocol::ITEM_TYPE Baits[]{
		Protocol::ITEM_TYPE_DOUGH, Protocol::ITEM_TYPE_WORM, Protocol::ITEM_TYPE_SHRIMP
	};
	constexpr Protocol::ITEM_TYPE Supplies[]{
		Protocol::ITEM_TYPE_ROD, Baits[0], Baits[1], Baits[2], Protocol::ITEM_TYPE_FISH_FOOD
	};

	constexpr bool IsBait(Protocol::ITEM_TYPE type)
	{
		for (const auto bait : Baits)
			if (type == bait) return true;
		return false;
	}

	constexpr bool IsSupply(Protocol::ITEM_TYPE type)
	{
		return type == Protocol::ITEM_TYPE_ROD || type == Protocol::ITEM_TYPE_FISH_FOOD || IsBait(type);
	}

	constexpr int Bundle(Protocol::ITEM_TYPE type) { return IsBait(type) ? 5 : 1; }

	// These chances are applied before the ordinary catch table. Pairing triples them.
	constexpr int MandarinPercent(Protocol::ITEM_TYPE bait)
	{
		switch (bait)
		{
		case Protocol::ITEM_TYPE_DOUGH: return 3;
		case Protocol::ITEM_TYPE_WORM: return 5;
		case Protocol::ITEM_TYPE_SHRIMP: return 10;
		default: return 0;
		}
	}

	// roll is 1..100. Each bait has its own pool in open water and under ice.
	constexpr Protocol::ITEM_TYPE RegularSpecies(Protocol::ITEM_TYPE bait, bool ice, bool rain, int roll)
	{
		using namespace Protocol;
		switch (bait)
		{
		case ITEM_TYPE_DOUGH:
			return roll <= 65 ? ITEM_TYPE_CRUCIAN : ITEM_TYPE_CARP;
		case ITEM_TYPE_WORM:
			if (ice && roll <= 70) return ITEM_TYPE_SMELT;
			if (!ice && roll <= (rain ? 70 : 45)) return ITEM_TYPE_CATFISH;
			return ITEM_TYPE_CRUCIAN;
		case ITEM_TYPE_SHRIMP:
			if (ice && roll <= 30) return ITEM_TYPE_SMELT;
			if (!ice && roll <= (rain ? 55 : 30)) return ITEM_TYPE_CATFISH;
			return ITEM_TYPE_CARP;
		default: return ITEM_TYPE_NONE;
		}
	}

	constexpr Protocol::ITEM_TYPE Species[]{
		Protocol::ITEM_TYPE_CRUCIAN, Protocol::ITEM_TYPE_CARP, Protocol::ITEM_TYPE_CATFISH,
		Protocol::ITEM_TYPE_SMELT, Protocol::ITEM_TYPE_MANDARIN, Protocol::ITEM_TYPE_STORM_EEL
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
		case Protocol::ITEM_TYPE_STORM_EEL: return { 45, 85 };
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

	constexpr int Price(Protocol::ITEM_TYPE type)
	{
		switch (type)
		{
		case Protocol::ITEM_TYPE_ROD: return RodPrice;
		case Protocol::ITEM_TYPE_FISH_FOOD: return 10;
		case Protocol::ITEM_TYPE_DOUGH: return 25;
		case Protocol::ITEM_TYPE_WORM: return 40;
		case Protocol::ITEM_TYPE_SHRIMP: return 60;
		case Protocol::ITEM_TYPE_CRUCIAN: return 40;
		case Protocol::ITEM_TYPE_CARP: return 80;
		case Protocol::ITEM_TYPE_CATFISH: return 90;
		case Protocol::ITEM_TYPE_SMELT: return 70;
		case Protocol::ITEM_TYPE_MANDARIN: return 180;
		case Protocol::ITEM_TYPE_STORM_EEL: return 500;
		default: return 0;
		}
	}

	constexpr int SalePrice(Protocol::ITEM_TYPE type, bool mature)
	{
		return IsFish(type) ? Price(type) * (mature ? 2 : 1) : 0;
	}

	inline const wchar_t* Description(Protocol::ITEM_TYPE type)
	{
		switch (type)
		{
		case Protocol::ITEM_TYPE_ROD: return L"한 번 사면 계속 쓸 수 있어요.";
		case Protocol::ITEM_TYPE_FISH_FOOD: return L"한 개로 어항 전체에 먹이를 줘요.";
		case Protocol::ITEM_TYPE_DOUGH: return L"붕어와 잉어가 좋아하는 미끼예요.";
		case Protocol::ITEM_TYPE_WORM: return L"비 오는 날엔 메기, 겨울엔 빙어에 좋아요.";
		case Protocol::ITEM_TYPE_SHRIMP: return L"잉어와 쏘가리를 노려 보세요.";
		default: return L"";
		}
	}

	inline const wchar_t* Name(Protocol::ITEM_TYPE type)
	{
		switch (type)
		{
		case Protocol::ITEM_TYPE_ROD: return L"대나무 낚싯대";
		case Protocol::ITEM_TYPE_FISH_FOOD: return L"물고기 밥";
		case Protocol::ITEM_TYPE_DOUGH: return L"떡밥";
		case Protocol::ITEM_TYPE_WORM: return L"지렁이";
		case Protocol::ITEM_TYPE_SHRIMP: return L"민물새우";
		case Protocol::ITEM_TYPE_CRUCIAN: return L"붕어";
		case Protocol::ITEM_TYPE_CARP: return L"잉어";
		case Protocol::ITEM_TYPE_CATFISH: return L"메기";
		case Protocol::ITEM_TYPE_SMELT: return L"빙어";
		case Protocol::ITEM_TYPE_MANDARIN: return L"쏘가리";
		case Protocol::ITEM_TYPE_STORM_EEL: return L"번개장어";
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
