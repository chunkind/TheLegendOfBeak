#include "pch.h"
#include "FlipbookActor.h"
#include "Flipbook.h"
#include "Texture.h"
#include "Sprite.h"
#include "TimeMgr.h"
#include "SceneMgr.h"
#include "TilemapActor.h"

FlipbookActor::FlipbookActor()
{

}

FlipbookActor::~FlipbookActor()
{

}

void FlipbookActor::BeginPlay()
{
	Super::BeginPlay();
}

void FlipbookActor::Tick()
{
	Super::Tick();
	if (_flipbook)
		TickAnimation();
}

void FlipbookActor::TickAnimation()
{
	const FlipbookInfo& info = _flipbook->GetInfo();
	if (!info.frameEnds.empty())
	{
		SetClipTime(_sumTime + DT);
		return;
	}
	if (info.loop == false && _idx == info.end)
		return;

	_sumTime += DT;

	int32 frameCount = (info.end - info.start + 1);
	float delta = info.duration / frameCount;

	if (_sumTime >= delta)
	{
		_sumTime = 0.f;
		_idx = (_idx + 1) % frameCount;
	}
}

void FlipbookActor::SetClipTime(float elapsed)
{
	const FlipbookInfo& clip = _flipbook->GetInfo();
	_sumTime = clip.loop ? std::fmod(elapsed, clip.duration) : (std::min)(elapsed, clip.duration);
	_idx = 0;
	while (_idx < clip.end - clip.start && _sumTime >= clip.frameEnds[_idx])
		++_idx;
}

void FlipbookActor::Render(HDC hdc)
{
	Super::Render(hdc);

	if (_flipbook == nullptr)
		return;

	const FlipbookInfo& info = _flipbook->GetInfo();
	Vec2 cameraPos = GET(SceneMgr)->GetCameraPos();

	const int32 w = info.size.x, h = info.size.y;
	const int32 x = (int32)_pos.x - w / 2 - ((int32)cameraPos.x - GWinSizeX / 2);
	const int32 y = (int32)_pos.y - h + GPixcelHeight / 2 - ((int32)cameraPos.y - GWinSizeY / 2);
	RenderFrame(hdc, info, _idx, x, y);
}

void FlipbookActor::RenderFrame(HDC hdc, const FlipbookInfo& info, int32 frame, int x, int y) const
{
	const int32 w = info.size.x, h = info.size.y;
	const int32 sx = (info.start + frame) * w, sy = info.line * h;
	HDC source = info.texture->GetDC();

	if (info.useAlpha)
	{
		const BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
		::AlphaBlend(hdc, x, y, w, h, source, sx, sy, w, h, blend);
	}
	else
		::TransparentBlt(hdc, x, y, w, h, source, sx, sy, w, h, info.texture->GetTransparent());
}

void FlipbookActor::SetFlipbook(Flipbook* flipbook)
{
	if (flipbook && _flipbook == flipbook)
		return;

	_flipbook = flipbook;
	Reset();
}

void FlipbookActor::Reset()
{
	_sumTime = 0.f;
	_idx = 0;
}

bool FlipbookActor::IsAnimationEnded()
{
	if (_flipbook == nullptr)
		return true;

	const FlipbookInfo& info = _flipbook->GetInfo();
	if (!info.frameEnds.empty())
		return !info.loop && _sumTime >= info.duration;

	if (info.loop == false && _idx == info.end)
		return true;

	return false;
}
