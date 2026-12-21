#pragma once
#include "Protocol.pb.h"
#include "../Common/DayClock.h"
#include <cstdint>

namespace Weather
{
	// Only the animation clock advances locally. Clouds and precipitation
	// stay at the last values sent by the server until the next change.
	struct Sample
	{
		std::uint64_t timeMs = 0;
		float clouds = 0;
		float intensity = 0;
		bool snow = false;

		void Sync(const Protocol::S_Weather& state)
		{
			if (!state.world_ms() || state.cloud_permille() > 1000 || state.intensity_permille() > 1000)
				return;
			clouds = state.cloud_permille() / 1000.f;
			intensity = state.intensity_permille() / 1000.f;
			snow = state.snow();
		}
	};
}
