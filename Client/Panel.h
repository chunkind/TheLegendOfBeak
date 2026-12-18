#pragma once
#include "UI.h"
#include <memory>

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
	virtual void SetPos(Vec2 pos);
	void SetDraggable(bool enabled);

public:
	// The panel owns each attached control until removal, replacement or destruction.
	void SetHeader(TopPanel* header);
	void AddChild(UI* ui);
	bool RemoveChild(UI* ui);
	void AddButton(Button* button);
	bool RemoveButton(Button* button);

private:
	bool Owns(const UI* ui) const;

	std::unique_ptr<TopPanel> _header;
	vector<std::unique_ptr<UI>> _children;
	vector<std::unique_ptr<Button>> _buttons;

protected:
	bool _controlsPlaced = false;
	bool _draggable = true;
	bool _isClick = false;
	POINT _clickPoint = {};
	POINT _movePoint = {};
};

