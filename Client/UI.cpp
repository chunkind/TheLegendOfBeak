#include "pch.h"
#include "UI.h"
#include "InputMgr.h"
#include "Sprite.h"
#include "ResMgr.h"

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
	RECT rect =
	{
		_pos.x - _size.x / 2,
		_pos.y - _size.y / 2,
		_pos.x + _size.x / 2,
		_pos.y + _size.y / 2
	};

	return rect;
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

	DrawSprite(dc, icon, x, y, scale);
}
