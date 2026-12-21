#include "pch.h"
#include "DayClockHud.h"
#include "ResMgr.h"
#include "Sprite.h"

namespace
{
	constexpr int Width = 90, Height = 17;
	constexpr COLORREF Key = RGB(255, 0, 255);

	// Transparent paper margin, outline, shade, fill and glint. All art is 1:1.
	using Icon = char[15][16];
	constexpr Icon Sun = {
		".......2.......",
		"..2....4....2..",
		"...4.......4...",
		"......111......",
		"....1143311....",
		"....1433331....",
		"...143333331...",
		"24.133333321.42",
		"...133333221...",
		"....1333221....",
		"....1122211....",
		"......111......",
		"...4.......4...",
		"..2....4....2..",
		".......2......."
	};
	constexpr Icon Horizon = {
		"...............",
		".......2.......",
		".......4.......",
		"...2.......2...",
		"....4.111.4....",
		"....1144411....",
		"...143333331...",
		".2.133333321.2.",
		"...133333221...",
		"111111111111111",
		"..44444444444..",
		"....233332.....",
		"......222......",
		"...............",
		"..............."
	};
	constexpr Icon Moon = {
		"......111......",
		"....11441..4...",
		"...14431..444..",
		"..143331...4...",
		"..14331........",
		".143331........",
		".143331......4.",
		".1433321.......",
		".14333321......",
		".1233333211111.",
		"..12333333331..",
		"..12233333321..",
		"...112222211...",
		".....11111.....",
		"..............."
	};

	constexpr Icon Rain = {
		".....1111......",
		"....144431.....",
		"...14333321....",
		"..11333333211..",
		".1443333333441.",
		"143333333333321",
		"133322333223321",
		".1222222222221.",
		"..11111111111..",
		"....1.......1..",
		"...151..1..151.",
		"..1451.1511451.",
		"..151.1451151..",
		"...1..151..1...",
		".......1......."
	};

	void DrawIcon(HDC dc, int hour, bool raining)
	{
		const bool night = hour >= 20 || hour < 5;
		const bool dusk = hour >= 17 && hour < 20;
		const Icon& icon = raining ? Rain : night ? Moon : hour >= 7 && hour < 17 ? Sun : Horizon;
		const COLORREF dry[] = {
			night ? RGB(44, 53, 75) : RGB(80, 51, 56),
			night ? RGB(132, 185, 189) : dusk ? RGB(180, 65, 52) : RGB(232, 109, 59),
			night ? RGB(255, 237, 181) : dusk ? RGB(237, 101, 80) : RGB(255, 183, 68),
			RGB(255, 246, 227)
		};
		// Dark edges keep the drops separate on grass. Moonlight catches their tips.
		const COLORREF wet[] = {
			RGB(44, 53, 75), RGB(75, 128, 151),
			night ? RGB(132, 185, 189) : RGB(208, 220, 202),
			RGB(255, 246, 227), night ? RGB(134, 196, 198) : RGB(55, 140, 178)
		};
		const auto* colors = raining ? wet : dry;
		for (int y = 0; y < 15; ++y)
			for (int x = 0; x < 15; ++x)
				if (icon[y][x] != '.')
					::SetPixelV(dc, x + 1, y + 1, colors[icon[y][x] - '1']);
	}

	// A game minute lasts two seconds. Cache the complete badge between changes.
	struct ClockBadge
	{
		HDC canvas;
		HBITMAP bitmap;
		int minute = -1;
		bool rainy = false;

		explicit ClockBadge(HDC dc)
			: canvas(::CreateCompatibleDC(dc)), bitmap(::CreateCompatibleBitmap(dc, Width, Height))
		{
			if (canvas && bitmap) ::SelectObject(canvas, bitmap);
		}
		~ClockBadge()
		{
			::DeleteDC(canvas);
			::DeleteObject(bitmap);
		}

		void Update(int time, bool raining)
		{
			auto* frame = GET(ResMgr)->GetSprite(L"ExperienceBar");
			if (!frame) return;

			const RECT area{ 0, 0, Width, Height };
			::SetDCBrushColor(canvas, Key);
			::FillRect(canvas, &area, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
			DrawIcon(canvas, time / 60, raining);

			// Keep the parchment's bevel and shadow by removing only its middle.
			const auto src = frame->GetPos();
			const BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
			::AlphaBlend(canvas, 18, 0, 36, Height, frame->GetDC(), src.x, src.y + 8, 36, Height, blend);
			::AlphaBlend(canvas, 54, 0, 36, Height, frame->GetDC(),
				src.x + frame->GetSize().x - 36, src.y + 8, 36, Height, blend);
			Utils::DrawText(canvas, { 36.f, -1.f }, std::format(L"{:02}:{:02}", time / 60, time % 60),
				true, 13, RGB(56, 30, 22));
			minute = time;
			rainy = raining;
		}
	};
}

void DrawDayClock(HDC dc, double hour, bool raining)
{
	static ClockBadge badge(dc);
	if (!badge.canvas || !badge.bitmap) return;
	// Avoid losing a minute to floating point rounding at exact boundaries.
	const int minute = static_cast<int>(hour * 60.0 + 1e-8) % 1440;
	if (minute != badge.minute || raining != badge.rainy) badge.Update(minute, raining);
	if (badge.minute >= 0)
		::TransparentBlt(dc, 34, 152, Width, Height, badge.canvas, 0, 0, Width, Height, Key);
}
