#pragma once
#include "Protocol.pb.h"
#include <cstdint>

class WorldClock;

class WorldWeather
{
public:
	explicit WorldWeather(const WorldClock& clock);
	Protocol::DebugWeather Mode() const { return _mode; }
	const Protocol::S_Weather& Current() const { return _current; }
	bool Update(); // Broadcast only when this world's visible conditions change.

	// A manual override or clock jump sends conditions with the clock packet.
	void Reset(std::uint64_t worldMs, Protocol::DebugWeather mode);

private:
	bool Refresh(std::uint64_t worldMs);
	const WorldClock& _clock;
	Protocol::DebugWeather _mode = Protocol::WEATHER_AUTO;
	Protocol::S_Weather _current;
	std::uint64_t _previewStrike = 0;
};
