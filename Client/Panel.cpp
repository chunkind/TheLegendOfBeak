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
}

void Panel::Tick()
{
	Super::Tick();

	if (GET(InputMgr)->GetButtonDown(KeyType::LeftMouse)) {
		if (IsMouseInRect())
		{
			_isClick = true;
			_clickPoint = GET(InputMgr)->GetMousePos();
		}
	}

	if (GET(InputMgr)->GetButtonUp(KeyType::LeftMouse)) {
		_isClick = false;
	}

	if (_isClick)
	{
		POINT mousePos = GET(InputMgr)->GetMousePos();
		_movePoint.x = mousePos.x - _clickPoint.x;
		_movePoint.y = mousePos.y - _clickPoint.y;

		_pos.x += _movePoint.x;
		_pos.y += _movePoint.y;

		if (_header != nullptr)
		{
			_header->SetPos({ _header->GetPos().x + _movePoint.x , _header->GetPos().y + _movePoint.y });
		}
		for (const auto& button : _buttons)
		{
			button->SetPos({ button->GetPos().x + _movePoint.x, button->GetPos().y + _movePoint.y });
		}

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
	Super::SetPos(pos);

	if (_header != nullptr)
	{
		_header->SetSize({ _size.x, 20 });
		_header->SetPos({ 50, 50 });
		//_header->SetPos({ pos.x, pos.y - _size.y/2 + _header->GetSize().y/2 });
	}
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
