#include "pch.h"
#include "WorldWeather.h"
#include "WorldClock.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace
{
	constexpr std::uint64_t IntervalMs = 250;

	struct Sample
	{
		std::uint64_t timeMs = 0;
		float clouds = 0;
		float intensity = 0;
		bool snow = false;
		bool storm = false;
		std::uint64_t lightning = 0;
	};

	// Independent daily rolls keep the same forecast after reconnects, clock
	// jumps and server restarts without consuming the regular rain sequence.
	unsigned Mix(unsigned n)
	{
		n ^= n >> 16;
		n *= 0x7feb352du;
		n ^= n >> 15;
		n *= 0x846ca68bu;
		return n ^ (n >> 16);
	}

	bool StormWindow(const WorldClock& clock, std::uint64_t now, Seasons::Season season)
	{
		const unsigned chance = season == Seasons::Season::Summer ? 35 :
			season == Seasons::Season::Autumn ? 20 : season == Seasons::Season::Spring ? 15 : 0;
		if (!chance) return false;
		const auto day = static_cast<unsigned>(now / DayClock::DayMs);
		const unsigned roll = Mix(clock.WeatherSeed() ^ (day * 0x9e3779b9u));
		// Upgrade one of the five complete four-hour windows (02:00 to 22:00).
		// The ordinary midnight shower can still cross midnight freely.
		const auto hour = now % DayClock::DayMs / DayClock::HourMs;
		return roll % 100 < chance && (hour + 2) / 4 == 1 + (roll / 100) % 5;
	}

	// Announce the next strike in advance, keeping its timestamp through the
	// thunder. Adjacent 20 s slots have up to 8 s of jitter, never a rapid burst.
	std::uint64_t StrikeAt(std::uint64_t now, std::uint64_t first, unsigned seed)
	{
		constexpr std::uint64_t gap = 20'000, hold = 4'000;
		auto slot = now > first ? (now - first) / gap : 0;
		auto strike = [=](std::uint64_t i) {
			return first + i * gap + (i ? Mix(seed + static_cast<unsigned>(i)) % 8001 : 0);
		};
		const auto current = strike(slot);
		return now > current + hold ? strike(slot+1) : current;
	}

	// One precipitation cycle per four game hours. Offset the intervals so that a
	// storm can continue across midnight. No local random state or timers.
	Sample Evaluate(const WorldClock& clock, std::uint64_t worldMs, Protocol::DebugWeather mode, std::uint64_t previewStrike)
	{
		if (!worldMs) return {};
		if (mode == Protocol::WEATHER_CLEAR) return { worldMs, 0.f, 0.f };
		if (mode == Protocol::WEATHER_SNOW) return { worldMs, .38f, .94f, true };
		if (mode == Protocol::WEATHER_RAIN)
			return { worldMs, 1.f, .85f + .1f * std::sin(float(worldMs % 20'000) * .00031415927f) };
		if (mode == Protocol::WEATHER_STORM)
			return { worldMs, 1.f, .96f + .04f * std::sin(float(worldMs % 20'000) * .00031415927f),
				false, true, StrikeAt(worldMs, previewStrike, clock.WeatherSeed()) };
		constexpr std::uint64_t period = 4 * DayClock::HourMs;
		const auto time = worldMs + period / 2;
		std::minstd_rand sequence(static_cast<unsigned>(time / period) + clock.WeatherSeed());
		auto fraction = [&]() { return float(sequence() % 10000) / 10000.f; };
		// Discard the first value: sequential seeds give correlated first outputs.
		sequence.discard(1);
		const auto season = Seasons::At(clock.DayOfYear(worldMs));
		const bool winter = season == Seasons::Season::Winter;
		const bool storm = StormWindow(clock, worldMs, season);
		const float duration = storm ? 210 + 90 * fraction() : winter ? 130 + 80 * fraction() : 90 + 90 * fraction();
		const float start = storm ? (480 - duration) * .5f + 90 * (fraction() - .5f) : 45 + (390 - duration) * fraction();
		const float elapsed = float(time % period) / 1000.f - start;
		const float edge = (std::min)(elapsed, duration - elapsed);
		auto ramp = [](float v) {
			v = (std::max)(0.f, (std::min)(v, 1.f));
			return v * v * (3.f - 2.f * v);
		};
		Sample result{ worldMs };
		result.snow = winter;
		result.clouds = ramp((edge + 19) / 26) * (winter ? .38f : 1.f);
		if (storm && edge > 0)
		{
			result.storm = true;
			result.intensity = (.96f + .04f * std::sin(elapsed * .32f)) * ramp(edge / 12);
			const auto begin = worldMs - time % period + static_cast<std::uint64_t>(start * 1000);
			const auto end = begin + static_cast<std::uint64_t>(duration * 1000);
			const auto seed = Mix(clock.WeatherSeed() + static_cast<unsigned>(time / period));
			const auto bolt = StrikeAt(worldMs, begin + 12'000 + seed % 5000, seed);
			if (bolt + 6'000 < end) result.lightning = bolt;
		}
		else if (edge > 0)
		{
			const float peak = .62f + .38f * fraction();
			const float gust = .9f + .1f * std::sin(elapsed * .32f + fraction() * 6.28f);
			const float strength = season == Seasons::Season::Spring ? .68f :
				season == Seasons::Season::Autumn ? .76f : 1.f;
			result.intensity = peak * gust * ramp(edge / 12) * strength;
		}
		return result;
	}
}

WorldWeather::WorldWeather(const WorldClock& clock) : _clock(clock)
{
	Refresh(_clock.Now());
}

bool WorldWeather::Refresh(std::uint64_t worldMs)
{
	const auto sample = Evaluate(_clock, worldMs, _mode, _previewStrike);
	const auto clouds = static_cast<uint32>(std::lround(sample.clouds * 1000.f));
	const auto intensity = static_cast<uint32>(std::lround(sample.intensity * 1000.f));
	const bool snow = sample.snow && intensity != 0;
	const bool storm = sample.storm && intensity != 0;
	const auto lightning = storm ? sample.lightning : 0;
	const bool changed = storm != _current.storm() || lightning != _current.lightning_ms() ||
		clouds != _current.cloud_permille() ||
		intensity != _current.intensity_permille() || snow != _current.snow();
	_current.set_world_ms(sample.timeMs);
	_current.set_cloud_permille(clouds);
	_current.set_intensity_permille(intensity);
	_current.set_snow(snow);
	_current.set_storm(storm);
	_current.set_lightning_ms(lightning);
	return changed;
}

void WorldWeather::Reset(std::uint64_t worldMs, Protocol::DebugWeather mode)
{
	_mode = mode;
	_previewStrike = mode == Protocol::WEATHER_STORM ? worldMs + 3'000 : 0;
	Refresh(worldMs);
}

bool WorldWeather::Update()
{
	const auto now = _clock.Now();
	if (now >= _current.world_ms() && now - _current.world_ms() < IntervalMs) return false;
	return Refresh(now);
}
