#include "pch.h"
#include "DayClockHud.h"
#include "ResMgr.h"
#include "Sprite.h"
#include "../Common/DayClock.h"

namespace
{
	constexpr int Width = 122, Height = 17;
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

	constexpr Icon Storm = {
		".....1111......",
		"....133321.....",
		"...13222221....",
		"..11322222211..",
		".1332222222331.",
		"132222111122221",
		"122221466122221",
		".1221466122221.",
		"..11146111111..",
		"....1466661.1..",
		"...1511661.151.",
		"..1451161.1451.",
		"..151161..151..",
		"...1.11....1...",
		".....1........."
	};

	constexpr Icon Snow = {
		".......1.......",
		".....11411.....",
		"..1.1144411.1..",
		".141.11411.141.",
		".1441114111441.",
		"..11441414411..",
		".1111444441111.",
		"144444434444441",
		".1111444441111.",
		"..11441414411..",
		".1431114111341.",
		".131.11411.131.",
		"..1.1143411.1..",
		".....11311.....",
		".......1......."
	};

	void DrawIcon(HDC dc, int hour, Weather::Sky sky)
	{
		const bool night = hour >= 20 || hour < 5;
		const bool dusk = hour >= 17 && hour < 20;
		const Icon& icon = sky == Weather::Sky::Storm ? Storm : sky == Weather::Sky::Snow ? Snow :
			sky == Weather::Sky::Rain ? Rain : night ? Moon : hour >= 7 && hour < 17 ? Sun : Horizon;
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
			RGB(255, 246, 227), night ? RGB(134, 196, 198) : RGB(55, 140, 178), RGB(255, 213, 123)
		};
		const auto* colors = sky == Weather::Sky::Dry ? dry : wet;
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
		unsigned day = 0;
		Weather::Sky shown = Weather::Sky::Dry;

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

		void Update(int time, unsigned date, Weather::Sky sky)
		{
			auto* frame = GET(ResMgr)->GetSprite(L"ExperienceBar");
			if (!frame) return;

			const RECT area{ 0, 0, Width, Height };
			::SetDCBrushColor(canvas, Key);
			::FillRect(canvas, &area, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
			DrawIcon(canvas, time / 60, sky);

			// Align the date and clock with the two ends of the experience bar above.
			const auto src = frame->GetPos();
			const BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
			::AlphaBlend(canvas, 18, 0, Width - 18, Height, frame->GetDC(), src.x, src.y + 8, Width - 18, Height, blend);
			constexpr const wchar_t* names[] = { L"봄", L"여름", L"가을", L"겨울" };
			constexpr COLORREF ink[] = { RGB(180, 65, 52), RGB(31, 69, 63), RGB(134, 80, 61), RGB(55, 86, 117) };
			const auto season = date / Seasons::DaysPerSeason;
			const auto dateText = std::format(L"{} {}일", names[season], date % Seasons::DaysPerSeason + 1);
			Utils::DrawText(canvas, { 24.f, -1.f }, dateText, true, 13, ink[season]);
			Utils::DrawText(canvas, { 116.f, -1.f }, std::format(L"{:02}:{:02}", time / 60, time % 60),
				true, 13, RGB(56, 30, 22), true);
			minute = time;
			day = date;
			shown = sky;
		}
	};
}

void DrawDayClock(HDC dc, double hour, Weather::Sky sky)
{
	static ClockBadge badge(dc);
	if (!badge.canvas || !badge.bitmap) return;
	// Avoid losing a minute to floating point rounding at exact boundaries.
	const int minute = static_cast<int>(hour * 60.0 + 1e-8) % 1440;
	const auto day = DayClock::DayOfYear();
	if (minute != badge.minute || day != badge.day || sky != badge.shown)
		badge.Update(minute, day, sky);
	if (badge.minute >= 0)
		::TransparentBlt(dc, 34, 152, Width, Height, badge.canvas, 0, 0, Width, Height, Key);
}
