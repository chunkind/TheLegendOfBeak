#pragma once

#include "Seasons.h"
#include <chrono>
#include <cstdint>

namespace DayClock
{
	// Every 48 real minutes from the Unix epoch, the village reaches midnight.
	constexpr std::uint64_t DayMs = 48 * 60 * 1000;

	constexpr std::uint64_t HourMs = DayMs / 24;
	constexpr unsigned WakeHour = 6;

	constexpr bool IsNight(double hour)
	{
		return hour >= 20.0 || hour < WakeHour;
	}

	constexpr std::uint64_t NextMorning(std::uint64_t now)
	{
		const auto dawn = now - now % DayMs + WakeHour * HourMs;
		return dawn > now ? dawn : dawn + DayMs;
	}

	constexpr double HourAt(std::uint64_t unixMs)
	{
		return static_cast<double>(unixMs % DayMs) / HourMs;
	}

	inline std::uint64_t UtcMillis()
	{
		using namespace std::chrono;
		return static_cast<std::uint64_t>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
	}

	namespace Detail
	{
		struct Anchor
		{
			std::uint64_t serverMs = 0;
			unsigned dayOfYear = Seasons::SummerStart;
			bool debugTime = false;
			unsigned weather = 0;
			std::chrono::steady_clock::time_point received;
		};

		// Network dispatch and rendering both run on the game thread.
		inline Anchor& LastSync()
		{
			static Anchor anchor;
			return anchor;
		}
	}

	inline unsigned DayOfYearAt(std::uint64_t worldMs)
	{
		const auto& anchor = Detail::LastSync();
		if (!anchor.serverMs || !worldMs)
			return Seasons::SummerStart;
		return Seasons::DayFrom(worldMs / DayMs, anchor.serverMs / DayMs, anchor.dayOfYear);
	}

	inline Seasons::Season SeasonAt(std::uint64_t worldMs)
	{
		return Seasons::At(DayOfYearAt(worldMs));
	}

	// The calendar is anchored to the server snapshot, including a skipped
	// night. Between packets the date advances at each world midnight.
	inline void Sync(std::uint64_t serverUnixMs, unsigned dayOfYear)
	{
		auto& anchor = Detail::LastSync();
		anchor.serverMs = serverUnixMs;
		anchor.dayOfYear = dayOfYear < Seasons::DaysPerYear ? dayOfYear : Seasons::SummerStart;
		anchor.received = std::chrono::steady_clock::now();
	}

	// A bed wake-up corrects the clock without changing the debug controls.
	inline void Sync(std::uint64_t serverUnixMs, unsigned dayOfYear, bool debugTime, unsigned weather)
	{
		Sync(serverUnixMs, dayOfYear);
		Detail::LastSync().debugTime = debugTime;
		Detail::LastSync().weather = weather;
	}

	inline bool DebugTimeActive() { return Detail::LastSync().debugTime; }
	inline unsigned DebugWeather() { return Detail::LastSync().weather; }

	inline std::uint64_t WorldMillis()
	{
		using namespace std::chrono;
		const auto& anchor = Detail::LastSync();
		if (!anchor.serverMs)
			return 0;
		const auto elapsed = duration_cast<milliseconds>(steady_clock::now() - anchor.received).count();
		return anchor.serverMs + static_cast<std::uint64_t>(elapsed);
	}

	inline unsigned DayOfYear() { return DayOfYearAt(WorldMillis()); }
	inline Seasons::Season CurrentSeason() { return Seasons::At(DayOfYear()); }
	inline unsigned SeasonDay() { return DayOfYear() % Seasons::DaysPerSeason + 1; }

	inline double Hour()
	{
		const auto now = WorldMillis();
		return now ? HourAt(now) : 12.0; // Before login or on a server without a clock.
	}
}
