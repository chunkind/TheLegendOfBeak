#pragma once
#include "../Common/DayClock.h"
#include "../Common/SaveFile.h"
#include <iostream>

// A single clock for the server's rooms. Sleeping advances only the time
// of day, leaving UTC, respawns and skill cooldowns untouched.
namespace WorldClock
{
	inline std::wstring Path()
	{
		const auto root = SaveFile::Directory(L"Server");
		return root.empty() ? root : root + L"world-clock.dat";
	}

	inline std::uint64_t LoadOffset()
	{
		std::string data;
		// Accept existing decimal saves. Leave headroom for adding UTC and
		// computing the following sunrise even with a malformed clock file.
		if (SaveFile::Read(Path(), data) != SaveFile::Result::Ok || data.size() > 18)
			return 0;
		std::uint64_t value = 0;
		for (const char ch : data)
		{
			if (ch < '0' || ch > '9') return 0;
			value = value * 10 + (ch - '0');
		}
		return value;
	}

	// The server loop serializes joins, movement, sleep and resident updates.
	inline std::uint64_t& Offset()
	{
		static std::uint64_t offset = LoadOffset();
		return offset;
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

	inline void SetDebugMinute(std::uint32_t minute)
	{
		const auto now = Now();
		const auto midnight = now - now % DayClock::DayMs;
		Preview() = { midnight + minute * (DayClock::HourMs / 60), ::GetTickCount64() };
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
