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
	if (!_indoor && _weather.lightningMs && _weather.timeMs >= _weather.lightningMs)
	{
		const auto age = _weather.timeMs - _weather.lightningMs;
		if (age < 320) DrawLightning(_weather.lightningMs, int(age));
	}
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

	const bool storm = _weather.storm;
	const int patch = storm ? 16 : 22;
	constexpr DWORD pale = 0xd0dcca, glint = 0xfff6e3, blue = 0x86c4c6;
	const float intensity = _weather.intensity;
	const bool frozen = DayClock::SeasonAt(_weather.timeMs) == Seasons::Season::Winter;
	// Include impacts below and to the left of the viewport: their streaks
	// enter the frame before the corresponding drops hit the ground.
	const int reach = storm ? 300 : 220;
	for (int sy = (top - patch) / patch; sy <= (top + height + reach + patch) / patch; ++sy)
	for (int sx = (left - reach / 3 - patch) / patch; sx <= (left + width + patch) / patch; ++sx)
	{
		const unsigned site = Scatter(unsigned(sx) * 379u + unsigned(sy) * 7907u);
		const unsigned period = (storm ? 655 : 840) + site % (storm ? 535 : 741);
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
			const int distance = (storm ? 208 : 154) + int((site >> 16) & 63);
			const int rise = -age * distance / fall;
			const int length = (storm ? 15 : 9) + int((drop >> 22) & 7);
			const int slope = (storm ? 3 : 4) + int((site >> 25) % 3);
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
		if ((drop & (storm ? 1 : 3)) || x < 0 || y < 0 || x >= width || y >= height) continue;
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

// Grow a faint leader first, then light up the same channel from its tip.
// Only the server's strike timestamp seeds the shape, never the frame time.
void DayLighting::DrawLightning(uint64 strike, int ageMs)
{
	unsigned seed = Scatter(unsigned(strike) ^ unsigned(strike >> 32));
	auto roll = [&](int n) {
		seed = Scatter(seed + 1);
		return int(seed % n);
	};

	// Subdivide at several scales. Moving the midpoint across the segment
	// creates sharp turns, including short stretches that double back.
	struct Point { int x, y; };
	auto split = [&](auto& path) {
		const int count = int(std::size(path)) - 1;
		for (int step = count; step >= 2; step /= 2)
		for (int i = 0; i < count; i += step)
		{
			const Point a = path[i], b = path[i+step];
			const int dx = b.x-a.x, dy = b.y-a.y;
			const int along = 40 + roll(21);
			const int sign = roll(2) ? 1 : -1;
			const int bend = sign * (5 + roll(step == count ? 16 : 25));
			path[i+step/2] = { a.x + (dx*along + dy*bend)/100, a.y + (dy*along - dx*bend)/100 };
		}
	};

	// Use a narrow white core and stepped rings of cool light. Composite the
	// glow before the core so tight bends stay bright at the original scale.
	auto halo = [&](int x, int y, int light, int radius, bool branch) {
		for (int v = (std::max)(0,y-radius); v <= (std::min)(GWinSizeY-1,y+radius); ++v)
		for (int u = (std::max)(0,x-radius); u <= (std::min)(GWinSizeX-1,x+radius); ++u)
		{
			const int d = (u-x)*(u-x) + (v-y)*(v-y);
			if (d > radius*radius) continue;
			const int power = d <= 2 ? 112 : d <= 6 ? 54 : d <= 17 ? 18 : d <= 44 ? 7 : 3;
			const int alpha = light * power / (branch ? 768 : 256);
			if (alpha) Blend(_canvas.pixels[v*GWinSizeX+u], d <= 6 ? 0xc7edff : 0x86c4f0, alpha);
		}
	};
	auto paint = [&](const auto& path, int depth, int delay, int travel) {
		const int count = int(std::size(path)) - 1;
		const int fade = std::clamp((320 - depth*46 - ageMs)*255 / (205 - depth*28), 0, 255);
		if (!fade || ageMs < delay) return;
		for (int pass = depth == 2 ? 1 : 0; pass < 2; ++pass)
		for (int i = 0; i < count; ++i)
		{
			const Point a = path[i], b = path[i+1];
			const int dx = b.x-a.x, dy = b.y-a.y;
			const int steps = (std::max)(std::abs(dx), std::abs(dy));
			for (int k = 0; k < steps; ++k)
			{
				const int progress = (i*256 + k*256/steps) / count;
				if (ageMs < delay + travel*progress/256) break;
				const int x = a.x + dx*k/steps, y = a.y + dy*k/steps;
				if (unsigned(x) >= GWinSizeX || unsigned(y) >= GWinSizeY) continue;

				// Fade stray forks above the player's head, allowing longer
				// channels to either side of the player.
				const int edge = GWinSizeY/2 - 62 + std::clamp(std::abs(x-GWinSizeX/2)-48, 0, 36);
				const int taper = (std::min)({ 256, (256-progress)*(depth ? 2 : 9), (edge-y)*10 });
				if (taper <= 0) continue;
				const bool hot = ageMs >= 62 - (std::min)(y,250)/10;
				const int peak = depth == 0 ? 255 : depth == 1 ? 210 : 144;
				const int light = (hot ? peak : peak/3) * fade / 255 * taper / 256;
				if (pass == 0)
					halo(x, y, light, depth ? 3 : 11 - progress/52, depth != 0);
				else
				{
					auto& pixel = _canvas.pixels[y*GWinSizeX+x];
					Blend(pixel, hot && depth < 2 ? 0xfff6e3 : 0xc7edff, light);
				}
			}
		}
	};

	// Fork from actual channel vertices. Keep the longest tips above the
	// player, with shorter, fainter offshoots on the secondary channels.
	const int side = roll(2) ? 1 : -1;
	const int height = 224 + roll(36);
	Point trunk[65];
	trunk[0] = { GWinSizeX/2 + side*(119+roll(61)), -4 };
	trunk[64] = { GWinSizeX/2 + side*(52+roll(73)), height };
	split(trunk);
	const int forks = 4 + roll(3);
	const int firstSide = roll(2) ? 1 : -1;
	for (int n = 0; n < forks; ++n)
	{
		const int joint = 5 + (n*46 + roll(39))/forks;
		const int dir = (n%2 ? -1 : 1) * firstSide;
		const int delay = joint*38/64;
		Point branch[33];
		branch[0] = trunk[joint];
		const int reach = (std::min)(height - branch[0].y, 43 + roll(85));
		branch[32] = { branch[0].x + dir*(31+roll(84)), branch[0].y + reach };
		split(branch);
		const int twigs = 1 + roll(3);
		for (int j = 0; j < twigs; ++j)
		{
			const int at = 5 + (j*20 + roll(18))/twigs;
			Point twig[9];
			twig[0] = branch[at];
			const int span = 14 + roll(36);
			twig[8] = { twig[0].x + dir*(j%2 ? 1 : span), twig[0].y + (j%2 ? span : roll(16)) };
			split(twig);
			paint(twig, 2, delay + at*20/32, 10);
		}
		paint(branch, 1, delay, 20);
	}
	paint(trunk, 0, 0, 38);
}
