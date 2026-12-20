#pragma once
#include "Scene.h"

class MenuScene : public Scene
{
public:
	~MenuScene() override;
	void Init() override;
	void Update() override;
	void Render(HDC hdc) override;
	HCURSOR Pointer() const { return _pointer; }

private:
	POINT Mouse() const;
	HDC _landscape = nullptr;
	HBITMAP _backdrop = nullptr;
	HFONT _font = nullptr;
	HCURSOR _pointer = nullptr;
	POINT _lastMouse{};
	int _selected = 0;
	int _pressed = -1;
	float _seconds = 0;
};
