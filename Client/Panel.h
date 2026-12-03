#pragma once
#include "UI.h"

class Sprite;
class TopPanel;
class Button;

class Panel : public UI
{
	using Super = UI;
public:
	Panel();
	virtual ~Panel();

	virtual void BeginPlay();
	virtual void Tick();
	virtual void Render(HDC hdc);

public:
	virtual void SetPos(Vec2 pos) override;

public:
	//void AddHeader(TopPanel* header) { _header = header; }
	void AddChild(UI* ui);
	bool RemoveChild(UI* ui);
	void AddButton(Button* button);
	bool RemoveButton(Button* button);

protected:
	TopPanel*		_header		= nullptr;
	vector<UI*>		_children;
	vector<Button*> _buttons;

	bool _isClick = false;
	POINT _clickPoint = {};
	POINT _movePoint = {};
};

