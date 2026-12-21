#include "pch.h"
#include "DayLighting.h"
#include <algorithm>
#include <cmath>

namespace
{
	// Scatter impacts in world space. A new cycle changes the landing point
	// within the same patch, so panning never drags ripples with the camera.
	unsigned Scatter(unsigned n)
	{
		n ^= n >> 16;
		n *= 0x7feb352du;
		n ^= n >> 15;
		n *= 0x846ca68bu;
		return n ^ (n >> 16);
	}

	void Blend(DWORD& pixel, DWORD tint, int alpha)
	{
		constexpr DWORD rb = 0xff00ff, g = 0x00ff00;
		const int keep = 256 - alpha;
		const DWORD redBlue = (pixel & rb) * keep + (tint & rb) * alpha;
		const DWORD green = (pixel & g) * keep + (tint & g) * alpha;
		pixel = ((redBlue >> 8) & rb) | ((green >> 8) & g);
	}
}

// Petals, dry leaves and snow drift in world space. The same clock and
// world origin also place them behind the rooftop room's window cutout.
void DayLighting::DrawWeather(RECT view, const VillageMap::MapInfo& map, Vec2Int offset)
{
	const int width = view.right - view.left, height = view.bottom - view.top;
	const int left = view.left + offset.x, top = view.top + offset.y;
	const bool snow = _weather.snow && _weather.intensity > 0;
	if (!snow && _weather.intensity > 0) DrawRain(view, map, offset);
	if (!snow && !_scenery.Drifting()) return;
	const bool autumn = DayClock::SeasonAt(_weather.timeMs) == Seasons::Season::Autumn;
	const int patch = snow ? 36 : autumn ? 135 : 117;
	auto dot = [&](int x, int y, DWORD color, int alpha) {
		if (unsigned(x) < unsigned(width) && unsigned(y) < unsigned(height))
			Blend(_canvas.pixels[y * GWinSizeX + x], color, alpha);
	};
	for (int sy = top / patch - 2; sy <= (top + height + 190) / patch + 1; ++sy)
	for (int sx = left / patch - 3; sx <= (left + width) / patch + 2; ++sx)
	{
		const unsigned seed = Scatter(unsigned(sx)*379u + unsigned(sy)*7907u);
		const unsigned duration = (snow ? 2700 : 3800) + seed % 2200;
		const auto time = _weather.timeMs + seed;
		const unsigned cycle = Scatter(seed + unsigned(time / duration));
		const float age = float(time % duration) / duration;
		const float density = snow ? std::clamp((_weather.intensity - (seed & 255) / 300.f) * 5.f, 0.f, 1.f) : 1.f;
		if (density <= 0) continue;
		const int y = sy*patch + int((cycle >> 12) % patch) - top - int((1-age)*174);
		if (y < -4 || y > height+4) continue;
		const float wind = std::sin(age*8.f + (seed & 63));
		const int x = sx*patch + int(cycle % patch) - left + int(age*50 + wind*(snow ? 8 : 23));
		const int alpha = int((snow ? 216 : 224) * density * (std::min)({1.f, age*8, (1-age)*8}));
		if (snow)
		{
			dot(x, y, 0xffffff, alpha);
			if (seed & 4)
			{
				dot(x+1, y, 0xffffff, alpha);
				dot(x, y+1, 0xe6edf3, alpha);
				dot(x+1, y+1, 0xffffff, alpha/2);
			}
			if ((seed & 7) == 7)
			{
				dot(x, y-1, 0xffffff, alpha/2);
				dot(x-1, y, 0xffffff, alpha/2);
			}
		}
		else
		{
			const int tilt = wind > 0 ? 1 : -1;
			const DWORD pale = autumn ? 0xffd57b : 0xfff6e3;
			const DWORD color = autumn ? (seed & 1 ? 0xe86d3b : 0xffb744) : 0xffbdcc;
			dot(x, y+1, autumn ? 0xb74332 : 0xd47c75, alpha);
			dot(x, y, pale, alpha);
			dot(x+1, y, color, alpha);
			dot(x+tilt, y-1, pale, alpha);
			if (std::abs(wind) > .35f)
			{
				dot(x-1, y, color, alpha);
				dot(x+tilt*2, y-1, color, alpha);
				dot(x+1, y+1, color, alpha);
			}
		}
	}
}

// The outdoor frame and the window snapshot both occupy the upper left of
// the lighting DIB. Only the outdoor pixels of the window will be copied back.
void DayLighting::DrawRain(RECT view, const VillageMap::MapInfo& map, Vec2Int offset)
{
	const int width = view.right - view.left, height = view.bottom - view.top;
	const int left = view.left + offset.x, top = view.top + offset.y;
	auto dot = [&](int x, int y, DWORD color, int alpha) {
		if (unsigned(x) < unsigned(width) && unsigned(y) < unsigned(height))
			Blend(_canvas.pixels[y * GWinSizeX + x], color, alpha);
	};

	constexpr int patch = 22;
	constexpr DWORD pale = 0xd0dcca, glint = 0xfff6e3, blue = 0x86c4c6;
	const float intensity = _weather.intensity;
	const bool frozen = DayClock::SeasonAt(_weather.timeMs) == Seasons::Season::Winter;
	// Include impacts below and to the left of the viewport: their streaks
	// enter the frame before the corresponding drops hit the ground.
	for (int sy = (top - patch) / patch; sy <= (top + height + patch) / patch + 10; ++sy)
	for (int sx = (left - 96) / patch; sx <= (left + width + patch) / patch; ++sx)
	{
		const unsigned site = Scatter(unsigned(sx) * 379u + unsigned(sy) * 7907u);
		const unsigned period = 840 + site % 741;
		const auto time = _weather.timeMs + (site >> 12) % period;
		const unsigned drop = Scatter(site + unsigned(time / period));
		const float density = std::clamp((intensity - (drop & 255) / 310.f) * 5.f, 0.f, 1.f);
		if (density <= 0) continue;
		const int fall = 280 + int((site >> 8) & 127);
		const int age = int(time % period) - fall;
		if (age >= 160) continue;
		const int x = sx * patch + int((drop >> 8) % patch) - left;
		const int y = sy * patch + int((drop >> 16) % patch) - top;
		const int alpha = int((120 + (drop >> 26)) * density);

		if (age < 0)
		{
			// A short stepped, tapering trail. Different speeds give the rain
			// depth without enlarging any source pixels.
			const int distance = 154 + int((site >> 16) & 63);
			const int rise = -age * distance / fall;
			const int length = 9 + int((drop >> 22) & 7);
			const int slope = 4 + int((site >> 25) % 3);
			if (y < rise || y - rise >= height + length) continue;
			for (int k = 0; k < length; ++k)
			{
				const int h = rise + k;
				dot(x + h / slope, y - h, k < length / 2 ? glint : pale, alpha * (length - k) / length);
			}
			continue;
		}

		// Avoid splashes on walls and the upper stories of houses. On water
		// use an expanding broken ellipse instead of a crown of droplets.
		if ((drop & 3) || x < 0 || y < 0 || x >= width || y >= height) continue;
		const int u = x + view.left, v = y + view.top;
		if (u < 0 || v < 0 || u >= VillageMap::Width * VillageMap::CellSize ||
			v >= VillageMap::Height * VillageMap::CellSize) continue;
		const auto color = _canvas.pixels[y * GWinSizeX + x];
		const int red = (color >> 16) & 255, green = (color >> 8) & 255, b = color & 255;
		const bool water = !frozen && green > red + 42 && b > red + 55 && green + 36 > b;
		if (!water && map.grid[v / VillageMap::CellSize][u / VillageMap::CellSize] == '1') continue;
		const int strength = alpha * (190 - age) / 160;
		const int radius = 1 + age / (water ? 26 : 42);
		dot(x - radius, y, blue, strength);
		dot(x + radius, y, pale, strength);
		dot(x, y + 1, glint, strength);
		if (water)
		{
			dot(x + 1, y + 1, pale, strength);
			dot(x + 2, y + 1, blue, strength);
			dot(x - 1, y - 1, blue, strength);
			dot(x, y - 1, pale, strength);
		}
		else if (age < 105)
		{
			const int dy = age < 35 || age > 75 ? 1 : 2;
			dot(x - radius, y - dy, glint, strength);
			dot(x + radius, y - dy, pale, strength);
		}
	}
}
