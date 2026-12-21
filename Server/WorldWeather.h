#pragma once
#include "Protocol.pb.h"

namespace WorldWeather
{
	// All rooms read the same snapshot on the single world update thread.
	Protocol::DebugWeather Mode();
	const Protocol::S_Weather& Current();
	void Update();

	// For a clock jump or manual override, the caller sends the new
	// conditions in the same packet as the updated clock.
	void Reset(std::uint64_t worldMs, Protocol::DebugWeather mode);
}
