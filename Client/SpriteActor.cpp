#include "pch.h"
#include "SpriteActor.h"
#include "Sprite.h"
#include "SceneMgr.h"

SpriteActor::SpriteActor()
{

}

SpriteActor::~SpriteActor()
{

}

void SpriteActor::BeginPlay()
{
	Super::BeginPlay();


}

void SpriteActor::Tick()
{
	Super::Tick();


}

RECT SpriteActor::GetBoundsAt(Vec2 anchor) const
{
	if (!_sprite)
		return {};

	const Vec2Int size = _sprite->GetSize();
	const Vec2Int pivot = _isCenterPos ? Vec2Int{ size.x / 2, size.y / 2 } : _pivot;
	const int32 x = int32(anchor.x) - pivot.x;
	const int32 y = int32(anchor.y) - pivot.y;
	return { x, y, x + size.x, y + size.y };
}

RECT SpriteActor::GetScreenRect() const
{
	auto rect = GetBoundsAt(_pos);
	const Vec2 camera = GET(SceneMgr)->GetCameraPos();
	::OffsetRect(&rect, GWinSizeX / 2 - int(camera.x), GWinSizeY / 2 - int(camera.y));
	return rect;
}

bool SpriteActor::HitTestPixel(POINT mouse) const
{
	if (_placementHidden || !_sprite) return false;
	const RECT rect = GetScreenRect();
	if (!::PtInRect(&rect, mouse))
		return false;

	const Vec2Int origin = _sprite->GetPos();
	const int x = origin.x + (mouse.x - rect.left);
	const int y = origin.y + (mouse.y - rect.top);
	const HDC dc = _sprite->GetDC();
	if (!_isAlpha)
	{
		const COLORREF color = ::GetPixel(dc, x, y);
		return color != CLR_INVALID && color != static_cast<COLORREF>(_sprite->GetTransparent());
	}

	// GetPixel omits the alpha byte. Read the selected BGRA sheet in its native row order.
	DIBSECTION dib{};
	if (::GetObjectW(::GetCurrentObject(dc, OBJ_BITMAP), sizeof(dib), &dib) != sizeof(dib))
		return false;
	const auto& bmp = dib.dsBm;
	if (!bmp.bmBits || bmp.bmBitsPixel != 32 || x < 0 || y < 0 || x >= bmp.bmWidth || y >= bmp.bmHeight)
		return false;
	const int row = dib.dsBmih.biHeight > 0 ? bmp.bmHeight - 1 - y : y;
	const auto* pixels = static_cast<const BYTE*>(bmp.bmBits) + size_t(row) * bmp.bmWidthBytes;
	return pixels[4 * x + 3] != 0;
}

void SpriteActor::CopyAppearance(const SpriteActor& source)
{
	_sprite = source._sprite;
	_pivot = source._pivot;
	_isCenterPos = source._isCenterPos;
	_isAlpha = source._isAlpha;
}

// Preview anchors are screen coordinates. Hidden originals are still usable as templates.
void SpriteActor::RenderPreview(HDC dc, Vec2 anchor, BYTE opacity) const
{
	if (!_sprite || !opacity) return;
	const RECT r = GetBoundsAt(anchor);
	const auto size = _sprite->GetSize();
	const auto src = _sprite->GetPos();
	if (_isAlpha)
	{
		::AlphaBlend(dc, r.left, r.top, size.x, size.y, _sprite->GetDC(), src.x, src.y, size.x, size.y,
			{ AC_SRC_OVER, 0, opacity, AC_SRC_ALPHA });
		return;
	}

	// Color-keyed lanterns have no alpha channel. Blend a keyed copy over the visible background.
	RECT clip{}, visible{};
	if (!::GetClipBox(dc, &clip) || !::IntersectRect(&visible, &r, &clip)) return;
	const int x = visible.left, y = visible.top, w = visible.right - x, h = visible.bottom - y;
	const HDC temp = ::CreateCompatibleDC(dc);
	if (!temp) return;
	const auto bitmap = ::CreateCompatibleBitmap(dc, w, h);
	if (bitmap && ::SelectObject(temp, bitmap) &&
		::BitBlt(temp, 0, 0, w, h, dc, x, y, SRCCOPY) &&
		::TransparentBlt(temp, 0, 0, w, h, _sprite->GetDC(), src.x + x - r.left, src.y + y - r.top,
			w, h, _sprite->GetTransparent()))
		::AlphaBlend(dc, x, y, w, h, temp, 0, 0, w, h, { AC_SRC_OVER, 0, opacity, 0 });
	::DeleteDC(temp);
	if (bitmap) ::DeleteObject(bitmap);
}

void SpriteActor::Render(HDC hdc)
{
	if (_placementHidden) return;
	Super::Render(hdc);

	const RECT rect = GetScreenRect();
	if (!_sprite || rect.left >= GWinSizeX || rect.top >= GWinSizeY || rect.right <= 0 || rect.bottom <= 0)
		return;

	if (_isAlpha)
		RenderAlpha(hdc, _sprite->GetSize(), rect.left, rect.top);
	else
		RenderNonAlpha(hdc, _sprite->GetSize(), rect.left, rect.top);
}

void SpriteActor::RenderAlpha(HDC hdc, Vec2Int size, int xPos, int yPos)
{
	BLENDFUNCTION bf = {};                    // 전부 0으로 초기화
	bf.BlendOp = AC_SRC_OVER;                 // 합성 방식: 원본을 대상 위에 올린다 (이 값만 허용됨)
	bf.BlendFlags = 0;                        // 예약된 값, 항상 0
	bf.SourceConstantAlpha = 255;          // 이미지 전체에 곱하는 투명도 (0~255)
	bf.AlphaFormat = AC_SRC_ALPHA;            // 이미지 자체의 픽셀별 알파 채널을 사용한다

	::SetStretchBltMode(hdc, COLORONCOLOR);	  // 이미지를 축소하거나 확대해서 그릴 때 픽셀을 어떻게 처리할지 정하는 설정입니다. COLORONCOLOR는 그 방식 중 하나입니다.

	::AlphaBlend(hdc,
		xPos,
		yPos,
		size.x,
		size.y,
		_sprite->GetDC(),
		_sprite->GetPos().x,
		_sprite->GetPos().y,
		_sprite->GetSize().x,
		_sprite->GetSize().y,
		bf);
}

void SpriteActor::RenderNonAlpha(HDC hdc, Vec2Int size, int xPos, int yPos)
{
	::TransparentBlt(hdc,
		xPos,
		yPos,
		size.x,
		size.y,
		_sprite->GetDC(),
		_sprite->GetPos().x,
		_sprite->GetPos().y,
		_sprite->GetSize().x,
		_sprite->GetSize().y,
		_sprite->GetTransparent());

	/*::BitBlt(hdc,
		xPos,
		yPos,
		size.x,
		size.y,
		_sprite->GetDC(),
		_sprite->GetPos().x,
		_sprite->GetPos().y,
		SRCCOPY);*/
}
