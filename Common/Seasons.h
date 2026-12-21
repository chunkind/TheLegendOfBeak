#pragma once
#include <cstdint>

namespace Seasons
{
	enum class Season { Spring, Summer, Autumn, Winter };

	constexpr unsigned DaysPerSeason = 7;
	constexpr unsigned DaysPerYear = DaysPerSeason * 4;
	constexpr unsigned SummerStart = DaysPerSeason;

	constexpr Season At(unsigned dayOfYear)
	{
		return static_cast<Season>((dayOfYear % DaysPerYear) / DaysPerSeason);
	}

	// Subtract only the remainders, so a debug rewind before the
	// reference day is just as well-defined as advancing past New Year.
	constexpr unsigned DayFrom(std::uint64_t worldDay, std::uint64_t referenceDay, unsigned referenceDate)
	{
		return static_cast<unsigned>((worldDay % DaysPerYear + referenceDate +
			DaysPerYear - referenceDay % DaysPerYear) % DaysPerYear);
	}
}
