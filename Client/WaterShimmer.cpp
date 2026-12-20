#include "pch.h"
#include "WaterShimmer.h"
#include "MapFloor.h"
#include "SceneMgr.h"
#include "Sprite.h"
#include "TimeMgr.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace
{
	constexpr int W = 24, H = 12, Frames = 8;
	constexpr int SheetWidth = W * Frames, SheetHeight = H * 3;
	constexpr int MarginX = W / 2 + 3, MarginY = H / 2 + 2;

	// Three eight-frame strips: a shadowed ripple, a broken crest and a brief sun glint.
	void DrawStrips(DWORD* pixels)
	{
		std::fill_n(pixels, SheetWidth * SheetHeight, 0u);
		constexpr int radii[Frames] = { 1, 3, 5, 7, 9, 7, 5, 2 };
		for (int row = 0; row < 3; ++row)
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
				const int h = f == 4 ? 4 : 2;
				for (int y = -h; y <= h; ++y)
					line(-1, y, 2, 0xFFFECE, 250);
				line(-h, 0, h * 2, 0xFFFFE9, 255);
				line(-2, -1, 4, 0xFFFFFF, 255);
			}
		}
	}

	// Use the water palette as a mask at load time. Check the entire swept footprint,
	// so ripples cannot touch reeds, lotuses, banks or bridges baked into older maps.
	bool IsOpenWater(int cx, int cy, const auto& pixelAt)
	{
		const BYTE* p = pixelAt(cx, cy);
		const bool river = p[2] == 77 && p[1] == 187 && p[0] == 194;
		const bool deep = p[2] == 38 && p[1] == 159 && p[0] == 167;
		if (!river && !deep) return false;
		for (int y = -MarginY; y < MarginY; ++y)
		{
			for (int x = -MarginX; x < MarginX; ++x)
			{
				const BYTE* q = pixelAt(cx + x, cy + y);
				if (q[1] < 150 || q[0] < 156 || q[1] - q[2] < 25 || abs(q[0] - q[1]) > 24)
					return false;
			}
		}
		return true;
	}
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
	const int columns = bmp.bmWidth / cell;
	std::vector<int> sources;
	const DWORD* clean = nullptr;
	if (floor)
	{
		sources.resize(columns * (bmp.bmHeight / cell), -1);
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

	// Jittered world-space positions stay fixed across pans and map changes.
	std::mt19937 rng(0x53EDu);
	for (int row = MarginY; row < bmp.bmHeight - MarginY; row += 14)
	for (int col = MarginX; col < bmp.bmWidth - MarginX; col += 22)
	{
		const int x = col + int(rng() % 22), y = row + int(rng() % 14);
		if (x > bmp.bmWidth - MarginX || y > bmp.bmHeight - MarginY) continue;
		if (!IsOpenWater(x, y, pixelAt)) continue;
		const int style = int(rng() % 10);
		const int strip = style < 5 ? 0 : style < 9 ? 1 : 2;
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

void WaterShimmer::Tick()
{
	_seconds += DT;
}

void WaterShimmer::Render(HDC dc)
{
	if (!_bitmap) return;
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
		const int drift = int(std::lround(3.f * wave));
		const int lift = int(std::lround(2.f * glow));
		const int frame = int(t * Frames);
		const BYTE opacity = BYTE(255.f * (p.row == 0 ? glow : glow * glow));
		if (opacity < 8) continue;
		const BLENDFUNCTION blend = { AC_SRC_OVER, 0, opacity, AC_SRC_ALPHA };
		::AlphaBlend(dc, x - W / 2 + drift, y - H / 2 - lift, W, H,
			_sheet, frame * W, p.row * H, W, H, blend);
	}
}
