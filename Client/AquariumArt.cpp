#include "pch.h"
#include "AquariumArt.h"
#include "GameScene.h"
#include "SceneMgr.h"
#include "ResMgr.h"
#include "Texture.h"
#include "QuickSlots.h"
#include "../Common/Aquarium.h"
#include "../Common/Fishing.h"
#include "../Common/DayClock.h"
#include <algorithm>
#include <cmath>

namespace
{
	constexpr BLENDFUNCTION Alpha{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
	constexpr int ViewHeight = 112, Frames = 3;
	constexpr int SmallRows = ViewHeight + int(std::size(Fishing::Species)) * Frames * 32;
	static_assert(Aquarium::Capacity == 3 && Aquarium::MaxGrowth == 3 && std::size(Fishing::Species) == 6);

	void Swim(HDC dc, int x, int y, const Protocol::AquariumState& tank, uint64 fedAt, bool close)
	{
		auto* sheet = GET(ResMgr)->GetTexture(L"Aquarium");
		if (!sheet) return;
		const auto now = ::GetTickCount64();
		const auto ms = DayClock::WorldMillis();
		const int w = close ? 64 : 24, h = close ? 32 : 16;
		const int center = close ? 210 : 48;
		const int water = y + (close ? 12 : 11);
		const auto pixel = [&](int u, int v, COLORREF color, int size = 1)
		{
			const RECT rect{ u, v, u + size, v + size };
			::SetDCBrushColor(dc, color);
			::FillRect(dc, &rect, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
		};
		const auto old = ::GetDCBrushColor(dc);
		for (int i = 0; i < (close ? 9 : 3); ++i)
		{
			const int age = int((ms + i * 991) % 3100);
			const int dx = int(std::sin(age * .005 + i) * (close ? 3 : 1));
			const int bx = x + (close ? 59 + (i % 4) * 3 : 15) + dx;
			const int by = water + (close ? 76 : 22) * (3100 - age) / 3100;
			constexpr auto glint = RGB(213,245,216);
			pixel(bx, by, glint);
			if (close && i % 3)
			{
				pixel(bx+1, by, glint);
				pixel(bx-1, by+1, glint);
				pixel(bx+2, by+1, RGB(134,196,198));
				pixel(bx, by+2, RGB(134,196,198));
			}
		}

		// An approach and a short pause at the surface, then ease back into the swim.
		const double age = fedAt && now >= fedAt ? double(now-fedAt)/1000 : 10.;
		const double t = std::clamp((std::min)(age * .93, (4.5-age)*.68), 0., 1.);
		const double eating = t*t*(3.-2.*t);
		const double approach = 6.*t*(1.-t)*(age < 2. ? .93 : -.68);
		for (const auto& fish : tank.fish())
		{
			const int slot = static_cast<int>(fish.slot());
			if (fish.slot() >= Aquarium::Capacity || fish.growth() > Aquarium::MaxGrowth) continue;
			const auto it = std::find(std::begin(Fishing::Species), std::end(Fishing::Species), fish.item());
			if (it == std::end(Fishing::Species)) continue;
			const int species = int(it - std::begin(Fishing::Species));
			const int period = 13300 + slot * 1900 + species * 232;
			const double phase = double(ms % period) * 6.2831853 / period + slot * 2.1;
			const int lane = slot-1;
			const int radius = close ? 116 : 20;
			const double cruise = lane*(close ? 50 : 8) + std::sin(phase)*radius;
			const int target = lane*(close ? 111 : 25);
			// Face the direction of travel even when the food is behind the fish.
			const double velocity = std::cos(phase)*radius*6283.1853/period;
			const double dx = velocity*(1.-eating) + (target-cruise)*approach;
			const bool right = eating == 1. ? lane <= 0 : dx > 0.;
			const int px = x + center + int(std::round(cruise*(1.-eating) + target*eating));
			const double depth = (close ? 41 + 24*lane : 12 + 7*lane) +
				std::sin(phase*2. + species)*(close ? 3.2 : 1.);
			const int py = water + int(std::round(depth*(1.-eating) + (close ? 13 : 5)*eating));
			constexpr int beat[]{ 0, 1, 2, 1 };
			const int frame = beat[(ms / (145 + 11*slot) + slot) % 4];
			// Each row is hand-sized for this view, with four growth stages in each direction.
			const int sx = (int(fish.growth()) + (right ? 4 : 0)) * w;
			const int sy = (close ? ViewHeight : SmallRows) + (species*Frames+frame) * h;
			::AlphaBlend(dc,px-w/2,py-h/2,w,h,sheet->GetDC(),sx,sy,w,h,Alpha);
			for (int i=0; i<3 && age<3.; ++i)
			{
				const double drop = (age - i*.54) / 1.24;
				if (drop < 0 || drop >= 1) continue;
				const int fx = x+center+target+(i-1)*(close ? 7 : 2);
				const int fy = water + int(drop*(close ? 13 : 5));
				pixel(fx,fy,RGB(132,80,62),close ? 3 : 1);
				pixel(fx,fy,RGB(255,213,123),close ? 2 : 1);
			}
		}
		::SetDCBrushColor(dc, old);
	}
}

void AquariumArt::Cabinet::Render(HDC dc)
{
	if (IsPlacementHidden()) return;
	SpriteActor::Render(dc);
	if (const auto* scene = GET(SceneMgr)->GetGameScene())
	{
		const auto rect = GetScreenRect();
		const auto& ui = scene->HomeTank();
		Swim(dc,rect.left,rect.top,ui.Tank(),ui.FedAt(),false);
	}
}

void AquariumArt::DrawPreview(HDC dc, int left, int top, const Protocol::AquariumState& tank, uint64 fedAt)
{
	if (auto* sheet = GET(ResMgr)->GetTexture(L"Aquarium"))
	{
		::BitBlt(dc,left,top,420,ViewHeight,sheet->GetDC(),0,0,SRCCOPY);
		Swim(dc,left,top,tank,fedAt,true);
	}
}

void AquariumArt::DrawHint(HDC dc)
{
	constexpr float cx = GWinSizeX/2.f, cy = float(QuickSlots::HintY);
	constexpr COLORREF cream = RGB(255,234,193);
	const auto align = ::SetTextAlign(dc, TA_CENTER | TA_TOP);
	Utils::DrawRectColored(dc, { cx-45,cy }, 60, 24, cream);
	Utils::DrawText(dc, { cx-45,cy-9 }, L"Space", true, 15, RGB(57,35,29));
	Utils::DrawText(dc, { cx+34,cy-10 }, L"어항 보기", true, 16, cream);
	::SetTextAlign(dc, align);
}
