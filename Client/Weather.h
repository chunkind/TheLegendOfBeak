#pragma once
#include "Protocol.pb.h"
#include "../Common/DayClock.h"
#include <cstdint>

namespace Weather
{
	enum class Sky { Dry, Rain, Snow, Storm };

	// Only the animation clock advances locally. Clouds and precipitation
	// stay at the last values sent by the server until the next change.
	struct Sample
	{
		std::uint64_t timeMs = 0;
		float clouds = 0;
		float intensity = 0;
		bool snow = false;
		bool storm = false;
		std::uint64_t lightningMs = 0;

		Sky CurrentSky() const
		{
			// Umbrellas and the HUD follow the server's shelter signal even
			// as the first drops of a natural storm ease in.
			if (storm) return Sky::Storm;
			if (intensity <= .02f) return Sky::Dry;
			return snow ? Sky::Snow : Sky::Rain;
		}

		void Sync(const Protocol::S_Weather& state)
		{
			if (!state.world_ms() || state.cloud_permille() > 1000 || state.intensity_permille() > 1000)
				return;
			clouds = state.cloud_permille() / 1000.f;
			intensity = state.intensity_permille() / 1000.f;
			snow = state.snow();
			storm = state.storm() && !snow && intensity > 0;
			lightningMs = storm ? state.lightning_ms() : 0;
		}
	};
}
