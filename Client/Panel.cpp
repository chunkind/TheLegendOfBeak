#include "pch.h"
#include "Panel.h"
#include "TopPanel.h"
#include "InputMgr.h"
#include "Button.h"
#include <algorithm>

Panel::Panel()
{
}

Panel::~Panel() = default;

void Panel::BeginPlay()
{
	Super::BeginPlay();

	for (const auto& child : _children)
		child->BeginPlay();

	if (_header != nullptr)
	{
		_header->SetPos(_pos + _header->GetPos());
		_header->BeginPlay();
	}

	for (const auto& button : _buttons)
	{
		button->SetPos(_pos + button->GetPos());
		button->BeginPlay();
	}
	_controlsPlaced = true;
}

void Panel::Tick()
{
	Super::Tick();

	if (_draggable && GET(InputMgr)->GetButtonDown(KeyType::LeftMouse)) {
		if (IsMouseInRect())
		{
			_isClick = true;
			_clickPoint = GET(InputMgr)->GetMousePos();
		}
	}

	// Esc can hide the inventory before it receives a mouse-up event.
	if (!GET(InputMgr)->GetButtonDown(KeyType::LeftMouse) && !GET(InputMgr)->GetButton(KeyType::LeftMouse))
		_isClick = false;

	if (_isClick)
	{
		POINT mousePos = GET(InputMgr)->GetMousePos();
		_movePoint.x = mousePos.x - _clickPoint.x;
		_movePoint.y = mousePos.y - _clickPoint.y;

		SetPos(_pos + Vec2(_movePoint));
		_clickPoint = mousePos;
	}

	for (const auto& child : _children)
		child->Tick();

	if (_header != nullptr)
		_header->Tick();

	for (const auto& button : _buttons)
		button->Tick();
}

void Panel::Render(HDC hdc)
{
	Super::Render(hdc);

	for (const auto& child : _children)
		child->Render(hdc);

	if (_header != nullptr)
		_header->Render(hdc);

	for (const auto& button : _buttons)
		button->Render(hdc);
}

void Panel::SetPos(Vec2 pos)
{
	const Vec2 delta = pos - _pos;
	Super::SetPos(pos);

	// BeginPlay converts these local offsets to screen coordinates once.
	if (!_controlsPlaced)
		return;

	if (_header)
		_header->SetPos(_header->GetPos() + delta);
	for (const auto& button : _buttons)
		button->SetPos(button->GetPos() + delta);
}

void Panel::SetDraggable(bool enabled)
{
	_draggable = enabled;
	_isClick = false;
	for (const auto& button : _buttons)
		button->SetButtonState(BS_Default);
}

bool Panel::Owns(const UI* ui) const
{
	const auto matches = [ui](const auto& control) { return control.get() == ui; };
	return _header.get() == ui
		|| std::any_of(_children.begin(), _children.end(), matches)
		|| std::any_of(_buttons.begin(), _buttons.end(), matches);
}

void Panel::SetHeader(TopPanel* header)
{
	if (header && Owns(header))
		return;

	_header.reset(header);
}

void Panel::AddChild(UI* ui)
{
	if (ui == nullptr || ui == this || Owns(ui))
		return;

	_children.push_back(std::unique_ptr<UI>(ui));
}

bool Panel::RemoveChild(UI* ui)
{
	return std::erase_if(_children, [ui](const auto& child) { return child.get() == ui; }) != 0;
}

void Panel::AddButton(Button* button)
{
	if (button == nullptr || Owns(button))
		return;

	_buttons.push_back(std::unique_ptr<Button>(button));
}

bool Panel::RemoveButton(Button* button)
{
	return std::erase_if(_buttons, [button](const auto& item) { return item.get() == button; }) != 0;
}
