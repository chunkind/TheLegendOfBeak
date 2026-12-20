#pragma once
#include "Struct.pb.h"

namespace Skills
{
	// Stable indices for C_Skill and the two parallel arrays in S_SkillState.
	enum Id : int { None, Basic, Heal, Punch, Shot, Dodge, Count };

	struct Definition
	{
		int initialRank;
		int maxRank;
		int mana;
		int cooldownMs;
		int basePower;
		int powerPerRank;
		int range;
	};

	// Power is HP for Heal, bonus attack for Punch/Shot and milliseconds for Dodge.
	constexpr Definition Table[Count] = {
		{ 0, 0,  0,    0,    0,   0, 0 }, // None
		{ 1, 1,  0,    0,    0,   0, 0 }, // Basic follows the equipped weapon
		{ 1, 3, 12, 5000,   20,  10, 0 }, // Heal
		{ 1, 3,  8, 2000,   10,   5, 1 }, // Punch
		{ 1, 3, 10, 3000,   12,   6, 6 }, // Shot
		{ 0, 3, 12, 6000, 1500, 500, 0 }, // Dodge
	};

	constexpr int InitialRank(Id id) { return Table[id].initialRank; }
	constexpr int MaxRank(Id id) { return Table[id].maxRank; }
	constexpr int Mana(Id id) { return Table[id].mana; }
	constexpr int CooldownMs(Id id) { return Table[id].cooldownMs; }
	constexpr int Range(Id id) { return Table[id].range; }

	constexpr int Power(Id id, int rank)
	{
		return rank > 0 ? Table[id].basePower + (rank - 1) * Table[id].powerPerRank : 0;
	}

	constexpr bool Compatible(Id id, Protocol::GearItem weapon)
	{
		if (id == Punch)
			return weapon != Protocol::GEAR_BOW;
		if (id == Shot)
			return weapon == Protocol::GEAR_BOW;
		return id == Basic || id == Heal || id == Dodge;
	}
}
