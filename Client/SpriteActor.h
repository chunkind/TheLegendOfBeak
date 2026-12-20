#pragma once
#include "Actor.h"

class Sprite;

class SpriteActor : public Actor
{
	using Super = Actor;
public:
	SpriteActor();
	virtual ~SpriteActor() override;

	virtual void BeginPlay() override;
	virtual void Tick() override;
	virtual void Render(HDC hdc) override;

	RECT GetBoundsAt(Vec2 anchor) const;
	RECT GetScreenRect() const;
	bool HitTestPixel(POINT mouse) const;
	void SetPlacementHidden(bool hidden) { _placementHidden = hidden; }
	bool IsPlacementHidden() const { return _placementHidden; }
	void CopyAppearance(const SpriteActor& source);
	void RenderPreview(HDC dc, Vec2 anchor, BYTE opacity) const;

	void SetSprite(Sprite* sprite) { _sprite = sprite; }
	Sprite* GetSprite() { return _sprite; }
	void SetCenterPos(bool isCenter) { _isCenterPos = isCenter; _pivot = {}; }
	void SetPivot(Vec2Int pivot) { _pivot = pivot; _isCenterPos = false; }

	void SetAlpha(bool alpha) { _isAlpha = alpha; }

	void RenderAlpha(HDC hdc, Vec2Int size, int xPos, int yPos);
	void RenderNonAlpha(HDC hdc, Vec2Int size, int xPos, int yPos);

protected:
	Sprite* _sprite = nullptr;
	bool _isCenterPos = true;
	bool _isAlpha = false;
	bool _placementHidden = false;
	Vec2Int _pivot = {};
};

