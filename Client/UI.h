#pragma once

class Sprite;

class UI
{
public:
	UI();
	virtual ~UI();

	virtual void BeginPlay();
	virtual void Tick();
	virtual void Render(HDC hdc);

	virtual void SetPos(Vec2 pos) { _pos = pos; }
	virtual Vec2 GetPos() { return _pos; }

	virtual void SetSize(Vec2Int size) { _size = size; }
	Vec2Int GetSize() { return _size; }

	void SetUIName(string uiName) { _uiName = uiName; }
	string GetUIName() { return _uiName; }

	void SetVisible(bool visible) { _visible = visible; }
	bool IsVisible() { return _visible; }

	RECT GetRect();
	bool IsMouseInRect();

	void SetSprite(Sprite* sprite) { _sprite = sprite; }
	Sprite* GetSprite() { return _sprite; }

protected:
	bool	_visible = false;
	string	_uiName = "";
	Vec2	_pos = { 0, 0 };
	Vec2Int _size = { 10, 10 };

	Sprite* _sprite = nullptr;
	bool _isCenterPos = true;
};

