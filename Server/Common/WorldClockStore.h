#pragma once
#include "../../Common/DayClock.h"
#include "../../Common/SaveFile.h"

namespace WorldClockStore
{
	struct State
	{
		std::uint64_t offset = 0;
		std::uint64_t summerStart = 0;
	};

	constexpr auto MaxDay = 1'000'000'000'000'000'000ULL / DayClock::DayMs;

	// Leave headroom for UTC and the next sunrise, even on malformed input.
	inline bool Decimal(const std::string& text, std::uint64_t& value)
	{
		if (text.empty() || text.size() > 18) return false;
		value = 0;
		for (const char ch : text)
		{
			if (ch < '0' || ch > '9') return false;
			value = value * 10 + (ch - '0');
		}
		return true;
	}

	inline SaveFile::Result Read(const std::wstring& path, State& state)
	{
		std::string record;
		const auto status = SaveFile::Read(path, record);
		if (status != SaveFile::Result::Ok) return status;
		const auto space = record.find(' ', 2);
		State parsed;
		if (record.compare(0, 2, "1 ") != 0 || space == std::string::npos ||
			!Decimal(record.substr(2, space - 2), parsed.offset) ||
			!Decimal(record.substr(space + 1), parsed.summerStart) ||
			parsed.summerStart > MaxDay)
			return SaveFile::Result::Error;
		state = parsed;
		return SaveFile::Result::Ok;
	}

	// Load the shared clock once for each pre-existing character, read-only.
	inline State Legacy(const std::wstring& root, std::uint64_t utc)
	{
		State state;
		std::string data;
		std::uint64_t value = 0;
		if (SaveFile::Read(root + L"world-clock.dat", data) == SaveFile::Result::Ok && Decimal(data, value))
			state.offset = value;
		state.summerStart = (utc + state.offset) / DayClock::DayMs;
		if (SaveFile::Read(root + L"world-calendar.dat", data) == SaveFile::Result::Ok &&
			Decimal(data, value) && value <= MaxDay)
			state.summerStart = value;
		return state;
	}

	inline bool Write(const std::wstring& path, const State& state)
	{
		return SaveFile::Write(path, "1 " + std::to_string(state.offset) + " " + std::to_string(state.summerStart));
	}
}
