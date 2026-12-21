#include "pch.h"
#include "WorldWeather.h"
#include "WorldClock.h"
#include "GameRoom.h"
#include "ServerPacketHandler.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace
{
	constexpr std::uint64_t IntervalMs = 250;
	Protocol::DebugWeather overrideMode = Protocol::WEATHER_AUTO;
	Protocol::S_Weather current;

	struct Sample
	{
		std::uint64_t timeMs = 0;
		float clouds = 0;
		float intensity = 0;
		bool snow = false;
	};

	// One precipitation cycle per four game hours. Offset the intervals so that a
	// storm can continue across midnight. No local random state or timers.
	Sample Evaluate(std::uint64_t worldMs, Protocol::DebugWeather mode)
	{
		if (!worldMs) return {};
		if (mode == Protocol::WEATHER_CLEAR) return { worldMs, 0.f, 0.f };
		if (mode == Protocol::WEATHER_SNOW) return { worldMs, .38f, .94f, true };
		if (mode == Protocol::WEATHER_RAIN)
			return { worldMs, 1.f, .85f + .1f * std::sin(float(worldMs % 20'000) * .00031415927f) };
		constexpr std::uint64_t period = 480'000;
		const auto time = worldMs + period / 2;
		std::minstd_rand sequence(static_cast<unsigned>(time / period) + 5297u);
		auto fraction = [&]() { return float(sequence() % 10000) / 10000.f; };
		// Discard the first value: sequential seeds give correlated first outputs.
		sequence.discard(1);
		const auto season = Seasons::At(WorldClock::DayOfYear(worldMs));
		const bool winter = season == Seasons::Season::Winter;
		const float duration = winter ? 130 + 80 * fraction() : 90 + 90 * fraction();
		const float start = 45 + (390 - duration) * fraction();
		const float elapsed = float(time % period) / 1000.f - start;
		const float edge = (std::min)(elapsed, duration - elapsed);
		auto ramp = [](float v) {
			v = (std::max)(0.f, (std::min)(v, 1.f));
			return v * v * (3.f - 2.f * v);
		};
		Sample result{ worldMs };
		result.snow = winter;
		result.clouds = ramp((edge + 19) / 26) * (winter ? .38f : 1.f);
		if (edge > 0)
		{
			const float peak = .62f + .38f * fraction();
			const float gust = .9f + .1f * std::sin(elapsed * .32f + fraction() * 6.28f);
			const float strength = season == Seasons::Season::Spring ? .68f :
				season == Seasons::Season::Autumn ? .76f : 1.f;
			result.intensity = peak * gust * ramp(edge / 12) * strength;
		}
		return result;
	}

	bool Refresh(std::uint64_t worldMs)
	{
		const auto sample = Evaluate(worldMs, overrideMode);
		const auto clouds = static_cast<uint32>(std::lround(sample.clouds * 1000.f));
		const auto intensity = static_cast<uint32>(std::lround(sample.intensity * 1000.f));
		const bool snow = sample.snow && intensity != 0;
		const bool changed = clouds != current.cloud_permille() ||
			intensity != current.intensity_permille() || snow != current.snow();
		current.set_world_ms(sample.timeMs);
		current.set_cloud_permille(clouds);
		current.set_intensity_permille(intensity);
		current.set_snow(snow);
		return changed;
	}
}

Protocol::DebugWeather WorldWeather::Mode()
{
	return overrideMode;
}

const Protocol::S_Weather& WorldWeather::Current()
{
	return current;
}

void WorldWeather::Reset(std::uint64_t worldMs, Protocol::DebugWeather mode)
{
	overrideMode = mode;
	Refresh(worldMs);
}

void WorldWeather::Update()
{
	const auto now = WorldClock::Now();
	if (now >= current.world_ms() && now - current.world_ms() < IntervalMs) return;
	if (!Refresh(now)) return;

	// Only players already in a room should receive world updates.
	auto packet = ServerPacketHandler::MakeSendBuffer(current, S_Weather);
	for (const auto& entry : GRooms)
		entry.second->Broadcast(packet);
}
