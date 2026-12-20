#pragma once

#include "UI.h"
#include "Sprite.h"

class RectBar : public UI
{
public:
	virtual void Render(HDC hdc) override;
	void RenderBalance(HDC hdc, int32 amount);

	void SetSprite(Sprite* sprite) { _sprite = sprite; }
	void SetColor(COLORREF color) { _color = color; }
	void SetWidth(float width) { _width = width; }
private:
	void DrawFrame(HDC hdc);

protected:
	float _width = 100;
	Sprite* _sprite = nullptr;
	COLORREF _color = RGB(0, 0, 0);
};

