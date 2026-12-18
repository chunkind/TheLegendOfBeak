#include "pch.h"
#include "RectBar.h"
#include <algorithm>
#include <cmath>
#include "MyPlayer.h"
#include "SceneMgr.h"

void RectBar::Render(HDC hdc)
{
	if (_sprite == nullptr)
		return;

	Vec2Int size = _sprite->GetSize();

	BLENDFUNCTION bf = {};                    // 전부 0으로 초기화
	bf.BlendOp = AC_SRC_OVER;                 // 합성 방식: 원본을 대상 위에 올린다 (이 값만 허용됨)
	bf.BlendFlags = 0;                        // 예약된 값, 항상 0
	bf.SourceConstantAlpha = 255;          // 이미지 전체에 곱하는 투명도 (0~255)
	bf.AlphaFormat = AC_SRC_ALPHA;            // 이미지 자체의 픽셀별 알파 채널을 사용한다

	::SetStretchBltMode(hdc, COLORONCOLOR);	  // 이미지를 축소하거나 확대해서 그릴 때 픽셀을 어떻게 처리할지 정하는 설정입니다. COLORONCOLOR는 그 방식 중 하나입니다.

	::AlphaBlend(hdc,
		(int32)_pos.x - size.x / 2,
		(int32)_pos.y - size.y / 2,
		size.x,
		size.y,
		_sprite->GetDC(),
		_sprite->GetPos().x,
		_sprite->GetPos().y,
		_sprite->GetSize().x,
		_sprite->GetSize().y,
		bf);

	MyPlayer* player = GET(SceneMgr)->GetMyPlayer();
	if (!player)
		return;

	const auto& info = player->info;
	if (_uiName == "MnBar")
	{
		Utils::DrawText(hdc, { _pos.x + 54.f, _pos.y - 10.f }, std::format(L"{}", info.money()), true, 14, RGB(56, 30, 22), true);
		return;
	}

	if (_uiName != "HpBar" && _uiName != "MpBar")
		return;

	// MP is stored locally until ObjectInfo carries it.
	const bool hp = _uiName == "HpBar";
	const auto& stat = player->GetStat();
	const int current = hp ? info.hp() : stat.mp;
	const int maximum = hp ? info.maxhp() : stat.maxMp;
	if (maximum <= 0)
		return;

	constexpr int trackWidth = 100;
	SetWidth(std::clamp(static_cast<float>(current) / maximum, 0.f, 1.f) * trackWidth);
	const int width = std::lround(_width);
	if (width == 0)
		return;

	// The 128x32 frame reserves x=22..121 and y=10..21 for the fill.
	const int left = static_cast<int>(_pos.x) - size.x / 2 + 22;
	const int top = static_cast<int>(_pos.y) - size.y / 2 + 10;
	const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
	const COLORREF previousColor = GetDCBrushColor(hdc);
	auto band = [&](int y, int height, COLORREF color)
	{
		RECT rect{ left, top + y, left + width, top + y + height };
		SetDCBrushColor(hdc, color);
		FillRect(hdc, &rect, brush);
	};
	band(0, 2, hp ? RGB(255, 152, 117) : RGB(113, 206, 249));
	band(2, 8, _color);
	band(10, 2, hp ? RGB(159, 29, 48) : RGB(33, 68, 162));
	SetDCBrushColor(hdc, previousColor);
}
