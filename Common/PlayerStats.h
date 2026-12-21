#pragma once

namespace PlayerStats
{
	constexpr int InventoryCapacity = 8 * 8;

	struct Attributes
	{
		int maxHp;
		int maxMp;
		int attack;
	};

	constexpr Attributes Base{ 50, 100, 20 };
	constexpr Attributes PerLevel{ 10, 10, 2 };

	constexpr Attributes AtLevel(unsigned level)
	{
		const int steps = static_cast<int>(level - 1);
		return {
			Base.maxHp + steps * PerLevel.maxHp,
			Base.maxMp + steps * PerLevel.maxMp,
			Base.attack + steps * PerLevel.attack
		};
	}

	// Both room snapshots and kill rewards carry lifetime experience for this session.
	constexpr unsigned ExperiencePerLevel = 100;

	constexpr unsigned LevelFromExperience(unsigned total)
	{
		return 1 + total / ExperiencePerLevel;
	}

	constexpr unsigned LevelExperience(unsigned total)
	{
		return total % ExperiencePerLevel;
	}
}
