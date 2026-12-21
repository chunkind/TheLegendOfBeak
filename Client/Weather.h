#pragma once
#include "Protocol.pb.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

namespace Weather
{
	struct Sample
	{
		std::uint64_t timeMs = 0;
		float clouds = 0;
		float intensity = 0;
	};

	// One summer shower per four game hours. Offset the intervals so that a
	// storm can continue across midnight. No local random state or timers.
	inline Sample At(std::uint64_t worldMs, unsigned mode = Protocol::WEATHER_AUTO)
	{
		if (!worldMs) return {};
		if (mode == Protocol::WEATHER_CLEAR) return { worldMs, 0.f, 0.f };
		if (mode == Protocol::WEATHER_RAIN)
			return { worldMs, 1.f, .85f + .1f * std::sin(float(worldMs % 20'000) * .00031415927f) };
		constexpr std::uint64_t period = 480'000;
		const auto time = worldMs + period / 2;
		std::minstd_rand sequence(static_cast<unsigned>(time / period) + 5297u);
		auto fraction = [&]() { return float(sequence() % 10000) / 10000.f; };
		// Discard the first value: sequential seeds give correlated first outputs.
		sequence.discard(1);
		const float duration = 90 + 90 * fraction();
		const float start = 45 + (390 - duration) * fraction();
		const float elapsed = float(time % period) / 1000.f - start;
		const float edge = (std::min)(elapsed, duration - elapsed);
		auto ramp = [](float v) {
			v = std::clamp(v, 0.f, 1.f);
			return v * v * (3.f - 2.f * v);
		};
		Sample result{ worldMs };
		result.clouds = ramp((edge + 19) / 26);
		if (edge > 0)
		{
			const float peak = .62f + .38f * fraction();
			const float gust = .9f + .1f * std::sin(elapsed * .32f + fraction() * 6.28f);
			result.intensity = peak * gust * ramp(edge / 12);
		}
		return result;
	}
}
