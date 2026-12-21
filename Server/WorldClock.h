#pragma once
#include "../Common/DayClock.h"
#include "../Common/SaveFile.h"
#include <iostream>

// All rooms share this world clock. Sleeping advances the calendar and
// time of day, leaving UTC, respawns and skill cooldowns untouched.
namespace WorldClock
{
	inline std::wstring Path(const wchar_t* file = L"world-clock.dat")
	{
		const auto root = SaveFile::Directory(L"Server");
		return root.empty() ? root : root + file;
	}

	inline bool ReadNumber(const std::wstring& path, std::uint64_t& result)
	{
		std::string data;
		// Accept existing decimal saves. Leave headroom for adding UTC and
		// computing the following sunrise even with a malformed clock file.
		if (SaveFile::Read(path, data) != SaveFile::Result::Ok || data.size() > 18)
			return false;
		std::uint64_t value = 0;
		for (const char ch : data)
		{
			if (ch < '0' || ch > '9') return false;
			value = value * 10 + (ch - '0');
		}
		result = value;
		return true;
	}

	// The server loop serializes joins, movement, sleep and resident updates.
	inline std::uint64_t& Offset()
	{
		static std::uint64_t offset = [] {
			std::uint64_t saved = 0;
			ReadNumber(Path(), saved);
			return saved;
		}();
		return offset;
	}

	// Existing saves retain their hour and begin on summer day 1. Store
	// one reference day so the seasons also advance while the server is off.
	inline std::uint64_t SummerStartDay()
	{
		static const auto day = [] {
			const auto path = Path(L"world-calendar.dat");
			std::uint64_t first = 0;
			if (ReadNumber(path, first) && first <= 1'000'000'000'000'000'000ULL / DayClock::DayMs)
				return first;
			first = (DayClock::UtcMillis() + Offset()) / DayClock::DayMs;
			if (!SaveFile::Write(path, std::to_string(first)))
				std::cerr << "Could not persist the village calendar for the next server start.\n";
			return first;
		}();
		return day;
	}

	inline unsigned DayOfYear(std::uint64_t worldMs)
	{
		return Seasons::DayFrom(worldMs / DayClock::DayMs, SummerStartDay(), Seasons::SummerStart);
	}

	// Keep the saved clock running underneath a temporary time override.
	struct TimePreview
	{
		std::uint64_t worldMs = 0;
		std::uint64_t startTick = 0;
	};

	inline TimePreview& Preview()
	{
		static TimePreview preview;
		return preview;
	}

	inline bool IsDebugTime() { return Preview().worldMs != 0; }

	inline std::uint64_t Now()
	{
		const auto& preview = Preview();
		if (preview.worldMs)
			return preview.worldMs + (::GetTickCount64() - preview.startTick);
		return DayClock::UtcMillis() + Offset();
	}

	inline void SetDebugTime(std::uint64_t worldMs)
	{
		Preview() = { worldMs, ::GetTickCount64() };
	}

	inline void ResetDebugTime() { Preview() = {}; }

	inline void AdvanceTo(std::uint64_t morning)
	{
		const auto now = Now();
		if (morning <= now) return;
		if (IsDebugTime())
		{
			Preview().worldMs += morning - now;
			return;
		}
		// Preserve the day number as well as the hour for the weather schedule.
		Offset() += morning - now;
		if (!SaveFile::Write(Path(), std::to_string(Offset())))
			std::cerr << "Could not persist the village clock for the next server start.\n";
	}
}
