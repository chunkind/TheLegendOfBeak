#pragma once
#include "WorldClockStore.h"
#include <iostream>

// Each owner's rooms share one running clock. Store only the UTC offset and
// reference day so the calendar also advances while the owner is offline.
class WorldClock
{
public:
	// The character save lease protects the matching world file. Pass an empty
	// key for a temporary session without write access.
	WorldClock(const std::wstring& key, bool existingCharacter)
	{
		const auto utc = DayClock::UtcMillis();
		constexpr auto dawn = DayClock::WakeHour * DayClock::HourMs;
		_state.offset = (DayClock::DayMs + dawn - utc % DayClock::DayMs) % DayClock::DayMs;
		_state.summerStart = (utc + _state.offset) / DayClock::DayMs;
		if (key.empty()) return;

		// A stable weather sequence across restarts, independent of invitation codes.
		for (const auto ch : key) _seed = _seed * 31u + ch;
		const auto root = SaveFile::Directory(L"Server");
		if (root.empty()) return;
		_path = root + key + L".world";
		const auto status = WorldClockStore::Read(_path, _state);
		if (status == SaveFile::Result::Ok) return;
		if (status == SaveFile::Result::Error)
		{
			// Never replace a damaged or newer world with defaults.
			_path.clear();
			std::cerr << "Cannot read personal calendar. Using a temporary clock.\n";
			return;
		}
		if (existingCharacter) _state = WorldClockStore::Legacy(root, utc);
		Save();
	}

	unsigned WeatherSeed() const { return _seed; }
	std::uint64_t SummerStartDay() const { return _state.summerStart; }
	unsigned DayOfYear(std::uint64_t worldMs) const
	{
		return Seasons::DayFrom(worldMs / DayClock::DayMs, SummerStartDay(), Seasons::SummerStart);
	}

	bool IsDebugTime() const { return _preview.worldMs != 0; }
	std::uint64_t Now() const
	{
		if (IsDebugTime())
			return _preview.worldMs + (::GetTickCount64() - _preview.startTick);
		return DayClock::UtcMillis() + _state.offset;
	}

	bool IsWinter() const
	{
		return Seasons::At(DayOfYear(Now())) == Seasons::Season::Winter;
	}

	void SetDebugTime(std::uint64_t worldMs) { _preview = { worldMs, ::GetTickCount64() }; }
	void ResetDebugTime() { _preview = {}; }

	void AdvanceTo(std::uint64_t morning)
	{
		const auto now = Now();
		if (morning <= now) return;
		if (IsDebugTime())
		{
			_preview.worldMs += morning - now;
			return;
		}
		_state.offset += morning - now;
		Save();
	}

private:
	void Save() const
	{
		if (!_path.empty() && !WorldClockStore::Write(_path, _state))
			std::cerr << "Could not persist the personal calendar for the next visit.\n";
	}

	WorldClockStore::State _state;
	std::wstring _path;
	unsigned _seed = 5297;
	struct TimePreview
	{
		std::uint64_t worldMs = 0;
		std::uint64_t startTick = 0;
	} _preview;
};
