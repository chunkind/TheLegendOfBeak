#include "pch.h"
#include "WaterShimmer.h"
#include "MapFloor.h"
#include "SceneMgr.h"
#include "Sprite.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace
{
	constexpr DWORD Dark = 0x91b8d1, Base = 0xa8cfe1, Pale = 0xb5d9e8, Gleam = 0xcce7ef;
	constexpr int W = 24, H = 12, Frames = 8;
	constexpr int SheetWidth = W * Frames, SheetHeight = H * 4;
	constexpr int MarginX = W / 2 + 3, MarginY = H / 2 + 2;

	// Eight-frame strips for ripples, crests, sun glints and the distant river.
	void DrawStrips(DWORD* pixels)
	{
		std::fill_n(pixels, SheetWidth * SheetHeight, 0u);
		constexpr int radii[Frames] = { 1, 3, 5, 7, 9, 7, 5, 2 };
		for (int row = 0; row < 4; ++row)
		for (int f = 0; f < Frames; ++f)
		{
			auto line = [&](int x, int y, int n, DWORD rgb, DWORD a) {
				// GDI's AC_SRC_ALPHA expects premultiplied BGRA.
				const DWORD red = (rgb >> 16) * a / 255;
				const DWORD green = ((rgb >> 8) & 255) * a / 255;
				const DWORD blue = (rgb & 255) * a / 255;
				const int offset = (row * H + H / 2 + y) * SheetWidth + f * W + W / 2 + x;
				std::fill_n(pixels + offset, n, (a << 24) | (red << 16) | (green << 8) | blue);
			};
			const int r = radii[f];
			if (row == 3)
			{
				line(-r / 4, 0, 1 + 2 * (r / 4), 0xFFF6E3, 220);
				continue;
			}
			if (row == 0)
			{
				line(2 - r, 2, r + 2, 0x187E9C, 95);
				line(-r, 0, r * 2, 0xA4F6EB, 109);
				line(-r / 2, -1, r, 0xBBFFF0, 80);
				continue;
			}

			line(-r, 0, 2 * r, 0x97EFEB, 175);
			line(-r / 2, -1, r + 1, 0xDDFFF3, 220);
			if (r >= 5)
			{
				line(3 - f, 3, r, 0x97F0E9, 145);
				line(-r - 2, -3, r / 2, 0xC1FFF4, 168);
			}
			if (row == 2 && r >= 7)
			{
				const int h = f == 4 ? 3 : 1;
				for (int y = -h; y <= h; ++y)
					line(0, y, 1, 0xFFF0BF, 245);
				line(-h - 1, 0, h * 2 + 3, 0xFFF6E3, 255);
				if (h == 3) line(-1, -1, 3, 0xFFF6E3, 255);
			}
		}
	}

	// Pale foam is specific to open water. The deeper shades also occur in
	// the mountains and on roofs, so only use them near a confirmed bank.
	bool Foam(DWORD c)
	{
		return c == 0x7bcabd || c == 0xadddc5 || c == 0xe2f4cb || c == 0xfffbd6;
	}

	bool RiverBlue(DWORD c)
	{
		return c == 0x368e96 || c == 0x4eacaa;
	}

	bool Water(DWORD c)
	{
		const int r = c >> 16, g = (c >> 8) & 255, b = c & 255;
		return Foam(c) || (g > r + 24 && b > r + 25 && abs(g - b) < 32);
	}

	// Test the whole eight-frame sweep, including its vertical bob.
	bool IsOpenWater(int cx, int cy, const auto& colorAt)
	{
		for (int y = cy - MarginY; y < cy + MarginY; ++y)
		for (int x = cx - MarginX; x < cx + MarginX; ++x)
			if (!Water(colorAt(x, y))) return false;
		return true;
	}
}

bool WaterShimmer::Swimmable(DWORD pixel, bool winter)
{
	const DWORD c = pixel & 0xffffff;
	if (winter) return c == Dark || c == Base || c == Pale || c == Gleam;
	return Water(c);
}

WaterShimmer::WaterShimmer(Sprite& ground, MapFloor* floor)
{
	SetLayer(LAYER_BACKGROUND);

	DIBSECTION dib{};

	const auto bitmap = ::GetCurrentObject(ground.GetDC(), OBJ_BITMAP);
	if (::GetObjectW(bitmap, sizeof(dib), &dib) != sizeof(dib))
		return;

	const auto& bmp = dib.dsBm;
	const int bpp = bmp.bmBitsPixel / 8;
	if (!bmp.bmBits || (bpp != 3 && bpp != 4)) return;
	const int stride = dib.dsBmih.biHeight > 0 ? -bmp.bmWidthBytes : bmp.bmWidthBytes;
	const BYTE* first = static_cast<const BYTE*>(bmp.bmBits);
	if (stride < 0) first += (bmp.bmHeight - 1) * bmp.bmWidthBytes;

	// Resolve overrides once when the map opens. A ripple may span several different tiles.
	constexpr int cell = VillageMap::CellSize;
	const int columns = bmp.bmWidth / cell, rows = bmp.bmHeight / cell;
	if (columns * cell != bmp.bmWidth || rows * cell != bmp.bmHeight) return;
	std::vector<int> sources;
	const DWORD* clean = nullptr;
	if (floor)
	{
		sources.resize(columns * rows, -1);
		for (const auto& [dest, source] : floor->Tiles()) sources[dest] = source;
		const auto& pixels = floor->CleanTerrain();
		if (!pixels.empty()) clean = pixels.data();
	}
	auto pixelAt = [&](int x, int y) -> const BYTE*
	{
		if (!sources.empty())
		{
			const int src = sources[y / cell * columns + x / cell];
			if (src >= 0)
			{
				x = src % columns * cell + x % cell;
				y = src / columns * cell + y % cell;
				if (clean) return reinterpret_cast<const BYTE*>(clean + y * bmp.bmWidth + x);
			}
		}
		return first + y * stride + x * bpp;
	};

	auto colorAt = [&](int x, int y) {
		const auto* p = pixelAt(x, y);
		return DWORD(p[2] << 16 | p[1] << 8 | p[0]);
	};

	// Find the water once, including edited floor tiles. Expand by one cell
	// so dark water in a bridge shadow stays attached to its river.
	enum : BYTE { Dry, Distant, River };
	std::vector<BYTE> mask(columns * rows, Dry);
	for (int j = 0; j < rows; ++j)
	for (int i = 0; i < columns; ++i)
	{
		auto& tile = mask[j * columns + i];
		for (int y = j * cell; y < (j + 1) * cell && tile != River; y += 4)
		for (int x = i * cell; x < (i + 1) * cell; x += 4)
		{
			const auto c = colorAt(x, y);
			if (Foam(c)) { tile = River; break; }
			if (RiverBlue(c)) tile = Distant;
		}
	}
	std::mt19937 rng(0x53EDu);
	for (int j = 0; j < rows; ++j)
	for (int i = 0; i < columns; ++i)
	{
		bool river = false;
		for (int v = (std::max)(0, j - 1); v <= (std::min)(rows - 1, j + 1); ++v)
		for (int u = (std::max)(0, i - 1); u <= (std::min)(columns - 1, i + 1); ++u)
			if (mask[v * columns + u] == River) river = true;
		if (!river && mask[j * columns + i] == Dry) continue;
		_tiles.push_back({ i * cell, j * cell, !river });

		// Keep glints staggered and fixed to the map as the camera pans.
		const int x = i * cell + int(rng() % cell), y = j * cell + int(rng() % cell);
		if (x < MarginX || y < MarginY || x > bmp.bmWidth - MarginX || y > bmp.bmHeight - MarginY) continue;
		if (!river)
		{
			bool clear = true;
			for (int dx = -2; dx <= 2; ++dx)
				if (!RiverBlue(colorAt(x + dx, y))) clear = false;
			if (clear) _ripples.push_back({ x, y, 3, float(rng() % 1024) / 1024.f, .55f });
			continue;
		}
		if (!IsOpenWater(x, y, colorAt)) continue;
		const int style = int(rng() % 10);
		const int strip = style < 4 ? 0 : style < 8 ? 1 : 2;
		const float speed = (strip == 0 ? 0.30f : 0.48f) + float(rng() % 35) * 0.01f;
		_ripples.push_back({ x, y, strip, float(rng() % 1024) / 1024.f, speed });
	}
	if (_ripples.empty()) return;

	BITMAPINFO format{};
	auto& header = format.bmiHeader;
	header.biSize = sizeof(header);
	header.biWidth = SheetWidth;
	header.biHeight = -SheetHeight;
	header.biPlanes = 1;
	header.biBitCount = 32;
	header.biCompression = BI_RGB;
	void* bits = nullptr;
	_sheet = ::CreateCompatibleDC(ground.GetDC());
	if (!_sheet) return;
	_bitmap = ::CreateDIBSection(_sheet, &format, DIB_RGB_COLORS, &bits, nullptr, 0);
	if (!_bitmap) return;
	if (!::SelectObject(_sheet, _bitmap))
	{
		::DeleteObject(_bitmap);
		_bitmap = nullptr;
		return;
	}
	DrawStrips(static_cast<DWORD*>(bits));
}

WaterShimmer::~WaterShimmer()
{
	if (_sheet) ::DeleteDC(_sheet);
	if (_bitmap) ::DeleteObject(_bitmap);
}

void WaterShimmer::SetSun(double light, uint64 worldMs)
{
	_sun = light;
	_seconds = double(worldMs) * .001;
}

// The ground buffer is still free of people and buildings. Its icy blues
// stay outside the snow and path palette applied by SeasonScenery next.
void WaterShimmer::PaintIce(DWORD* pixels) const
{
	constexpr int width = GWinSizeX, height = GWinSizeY, cell = VillageMap::CellSize;
	const auto camera = GET(SceneMgr)->GetCameraPos();
	const int left = int(camera.x) - width / 2, top = int(camera.y) - height / 2;
	for (const auto& tile : _tiles)
	{
		const int x0 = tile.x - left, y0 = tile.y - top;
		if (x0 <= -cell || x0 >= width || y0 <= -cell || y0 >= height) continue;
		const int endX = (std::min)(width, x0 + cell), endY = (std::min)(height, y0 + cell);
		for (int y = (std::max)(0, y0); y < endY; ++y)
		for (int x = (std::max)(0, x0); x < endX; ++x)
		{
			auto& pixel = pixels[y * width + x];
			const DWORD c = pixel & 0xffffff;
			if (tile.distant)
			{
				// Only H3 and H4 belong to the far river in the valley panorama.
				if (RiverBlue(c)) pixel = c == 0x368e96 ? 0xa5bdd4 : 0xb8d7e7;
				continue;
			}
			if (!Water(c)) continue;
			const int g = (c >> 8) & 255;
			if (g < 105) pixel = Dark;
			else if (g >= 190) pixel = Gleam;
			else pixel = g >= 150 ? Pale : Base;
		}
	}

	// Hairline fractures and trapped air in world coordinates. Clip every
	// pixel, including the ends of branches next to rocks and bridge piers.
	auto dot = [&](int x, int y, DWORD color) {
		if (unsigned(x) >= width || unsigned(y) >= height) return;
		auto& p = pixels[y * width + x];
		if (p != Base && p != Dark && p != Pale && p != Gleam) return;
		if (color == Pale) p = p == Base ? Pale : p == Dark ? Base : Gleam;
		else p = color;
	};
	constexpr DWORD White = 0xedf8fa, Shade = 0x7ba6c3;
	for (int j = top / 56 - 1; j <= (top + height) / 56 + 1; ++j)
	for (int i = left / 93 - 1; i <= (left + width) / 93 + 1; ++i)
	{
		unsigned n = unsigned(i) * 0x9e3779b9u + unsigned(j) * 0x85ebca6bu;
		n = (n ^ (n >> 16)) * 0x7feb352du;
		const int x = i * 93 + int(n % 88) - left, y = j * 56 + int((n >> 8) % 54) - top;
		const int dir = (n & 0x80000) ? 1 : -1;
		const int length = 6 + int(n >> 29);
		if (n & 0x300000)
		{
			// Short pairs of tapered highlights, leaving clear patches of ice.
			if ((n >> 12) & 1)
			{
				const int run = 18 + int((n >> 21) % 46);
				for (int k = 0; k < run; ++k)
				{
					const int v = y - k / 2;
					const int h = (std::min)({ 1 + k / 6, (run - k + 3) / 4, length / 2 });
					for (int d = 0; d < h; ++d) dot(x + k, v + d, Pale);
					if (k > 6 && k < run - 5) dot(x + k, v - 3, Gleam);
				}
			}
			for (int k = 0; k < length; ++k)
				dot(x + k, y - k / 2, White);
			for (int k = 0; k < length / 2; ++k)
				dot(x + 5 + k, y + 1 - k / 2, Gleam);
			dot(x - 6, y + 2, White);
			dot(x - 4, y + 4, White);
			continue;
		}
		int u = x, v = y;
		auto segment = [&](int dx, int dy) {
			const int steps = (std::max)(abs(dx), abs(dy));
			for (int k = 0; k < steps; ++k)
			{
				const int a = u + dir * k * dx / steps, b = v + k * dy / steps;
				dot(a, b + 1, Shade);
				dot(a, b, White);
			}
			u += dir * dx;
			v += dy;
		};
		const int tilt = n & 0x40 ? -1 : 1;
		segment(length, -tilt * 3);
		segment(-3, tilt * (length - 1));
		const int forkX = u, forkY = v;
		segment(length + 4, -tilt * 2);
		segment(7, tilt * int(3 + (n >> 9) % 7));
		if (n & 0x20) segment(length, 1);
		u = forkX; v = forkY;
		segment(-length, tilt * 7);
		if (n & 0x80) segment(2, tilt * 4);
	}
}

void WaterShimmer::Render(HDC dc)
{
	if (!_bitmap || _sun <= 0.) return;
	const Vec2 camera = GET(SceneMgr)->GetCameraPos();
	const int left = int(camera.x) - GWinSizeX / 2;
	const int top = int(camera.y) - GWinSizeY / 2;
	for (const auto& p : _ripples)
	{
		const int x = p.x - left, y = p.y - top;
		if (x < -MarginX || x >= GWinSizeX + MarginX || y < -MarginY || y >= GWinSizeY + MarginY)
			continue;

		const double cycle = _seconds * p.frequency + p.phase;
		const double t = cycle - std::floor(cycle);
		const float wave = float(std::sin(t * 2.0 * PI));
		const float glow = 0.5f - 0.5f * float(std::cos(t * 2.0 * PI));
		const int drift = p.row == 3 ? 0 : int(std::lround(3.f * wave));
		const int lift = p.row == 3 ? 0 : int(std::lround(2.f * glow));
		const int frame = int(t * Frames);
		const BYTE opacity = BYTE(255. * _sun * (p.row == 0 ? glow : glow * glow));
		if (opacity < 8) continue;
		const BLENDFUNCTION blend = { AC_SRC_OVER, 0, opacity, AC_SRC_ALPHA };
		::AlphaBlend(dc, x - W / 2 + drift, y - H / 2 - lift, W, H,
			_sheet, frame * W, p.row * H, W, H, blend);
	}
}
