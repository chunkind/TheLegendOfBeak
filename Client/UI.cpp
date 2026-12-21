#include "pch.h"
#include "UI.h"
#include "InputMgr.h"
#include "Sprite.h"
#include "ResMgr.h"
#include "FishingIcons.h"

UI::UI()
{
	
}

UI::~UI()
{

}

void UI::BeginPlay()
{

}

void UI::Tick()
{
	
}

void UI::Render(HDC hdc)
{
	if (_sprite == nullptr)
		Utils::DrawRect(hdc, _pos, _size.x, _size.y);
	else
	{
		BLENDFUNCTION bf = {};                    // 전부 0으로 초기화
		bf.BlendOp = AC_SRC_OVER;                 // 합성 방식: 원본을 대상 위에 올린다 (이 값만 허용됨)
		bf.BlendFlags = 0;                        // 예약된 값, 항상 0
		bf.SourceConstantAlpha = 255;          // 이미지 전체에 곱하는 투명도 (0~255)
		bf.AlphaFormat = AC_SRC_ALPHA;            // 이미지 자체의 픽셀별 알파 채널을 사용한다

		::SetStretchBltMode(hdc, COLORONCOLOR);	  // 이미지를 축소하거나 확대해서 그릴 때 픽셀을 어떻게 처리할지 정하는 설정입니다. COLORONCOLOR는 그 방식 중 하나입니다.

		Vec2Int size = _sprite->GetSize();

		int32 startXpos = 0;
		int32 startYpos = 0;
		if (_isCenterPos)
		{
			startXpos = (int32)_pos.x - size.x / 2;
			startYpos = (int32)_pos.y - size.y / 2;
		}
		else
		{
			startXpos = (int32)_pos.x;
			startYpos = (int32)_pos.y;
		}

		::AlphaBlend(hdc,
			startXpos,
			startYpos,
			size.x,
			size.y,
			_sprite->GetDC(),
			_sprite->GetPos().x,
			_sprite->GetPos().y,
			_sprite->GetSize().x,
			_sprite->GetSize().y,
			bf);
	}
}

RECT UI::GetRect()
{
	return Utils::CenteredRect(_pos, _size.x, _size.y);
}

bool UI::IsMouseInRect()
{
	if (!GET(InputMgr)->IsMouseInViewport())
		return false;

	RECT rect = GetRect();

	POINT mousePos = GET(InputMgr)->GetMousePos();

	//return ::PtInRect(&rect, mousePos);
	if (mousePos.x < rect.left)
		return false;
	if (mousePos.x > rect.right)
		return false;
	if (mousePos.y < rect.top)
		return false;
	if (mousePos.y > rect.bottom)
		return false;

	return true;
}

void UI::DrawSprite(HDC dc, const wchar_t* key, int x, int y, int scale)
{
	Sprite* sprite = GET(ResMgr)->GetSprite(key);
	if (!sprite)
		return;

	const Vec2Int src = sprite->GetPos();
	const Vec2Int size = sprite->GetSize();
	const BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
	::AlphaBlend(dc, x, y, size.x * scale, size.y * scale,
		sprite->GetDC(), src.x, src.y, size.x, size.y, blend);
}

void UI::DrawItemIcon(HDC dc, Protocol::ITEM_TYPE type, int x, int y, int scale)
{
	const wchar_t* icon = L"UI_Slot";
	if (type == Protocol::ITEM_TYPE_HP_POTION)
		icon = L"Items_Posion";
	else if (type == Protocol::ITEM_TYPE_MP_POTION)
		icon = L"Items_MpPotion";
	else if (FishingIcons::Draw(dc, type, x, y, scale))
		return;

	DrawSprite(dc, icon, x, y, scale);
}

// Draws a translucent dark wedge over the slot icon. The wedge starts at 12 o'clock and shrinks
// clockwise as the cooldown runs out. ratio: remaining cooldown, 1.0 (just used) -> 0.0 (ready).
void UI::DrawCooldownShade(HDC hdc, int x, int y, float ratio)
{
	constexpr int SLOT_SIZE = 32;
	ratio = std::clamp(ratio, 0.f, 1.f);
	if (ratio <= 0.f)
		return;

	constexpr float PI = 3.14159265f;
	constexpr float RADIUS = SLOT_SIZE * 1.0f; // larger than the half diagonal, so the corners are covered
	constexpr int STEPS = 24;
	const float cx = x + SLOT_SIZE * 0.5f;
	const float cy = y + SLOT_SIZE * 0.5f;
	const float startAngle = (1.f - ratio) * 2.f * PI;
	const float endAngle = 2.f * PI;

	POINT points[STEPS + 2];
	points[0] = { static_cast<LONG>(cx), static_cast<LONG>(cy) };
	for (int i = 0; i <= STEPS; ++i)
	{
		const float angle = startAngle + (endAngle - startAngle) * i / STEPS;
		points[i + 1] = { static_cast<LONG>(cx + RADIUS * ::sinf(angle)),
						  static_cast<LONG>(cy - RADIUS * ::cosf(angle)) };
	}

	HRGN wedge = ::CreatePolygonRgn(points, STEPS + 2, WINDING);
	HDC srcDc = ::CreateCompatibleDC(hdc);
	HBITMAP srcBmp = ::CreateCompatibleBitmap(hdc, 1, 1);
	if (wedge && srcDc && srcBmp)
	{
		HGDIOBJ oldBmp = ::SelectObject(srcDc, srcBmp);
		::SetPixel(srcDc, 0, 0, RGB(0, 0, 0));

		const int saved = ::SaveDC(hdc);
		::IntersectClipRect(hdc, x, y, x + SLOT_SIZE, y + SLOT_SIZE);
		::ExtSelectClipRgn(hdc, wedge, RGN_AND);
		const BLENDFUNCTION blend = { AC_SRC_OVER, 0, 130, 0 };
		::AlphaBlend(hdc, x, y, SLOT_SIZE, SLOT_SIZE, srcDc, 0, 0, 1, 1, blend);
		::RestoreDC(hdc, saved);

		::SelectObject(srcDc, oldBmp);
	}
	if (srcBmp) ::DeleteObject(srcBmp);
	if (srcDc) ::DeleteDC(srcDc);
	if (wedge) ::DeleteObject(wedge);
}
