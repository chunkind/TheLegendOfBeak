#include "pch.h"
#include "Panel.h"
#include "TopPanel.h"
#include "InputMgr.h"
#include "ResMgr.h"
#include "Button.h"

Panel::Panel()
{
}

Panel::~Panel()
{
	for (UI* child : _children)
		DEL(child);

	if (_header != nullptr)
		DEL(_header);

	_children.clear();
}

void Panel::BeginPlay()
{
	Super::BeginPlay();

	for (UI* child : _children)
		child->BeginPlay();

	if (_header != nullptr)
	{
		_header->SetPos(_pos + _header->GetPos());
		_header->BeginPlay();
	}

	for (Button* button : _buttons)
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
		for (Button* button : _buttons)
		{
			button->SetPos({ button->GetPos().x + _movePoint.x, button->GetPos().y + _movePoint.y });
		}

		_clickPoint = mousePos;
	}

	for (UI* child : _children)
		child->Tick();

	if (_header != nullptr)
		_header->Tick();

	for (Button* button : _buttons)
		button->Tick();
}

void Panel::Render(HDC hdc)
{
	Super::Render(hdc);

	for (UI* child : _children)
		child->Render(hdc);

	if (_header != nullptr)
		_header->Render(hdc);

	for (Button* button : _buttons)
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

void Panel::AddChild(UI* ui)
{
	if (ui == nullptr)
		return;

	_children.push_back(ui);
}

bool Panel::RemoveChild(UI* ui)
{
	auto findIt = std::find(_children.begin(), _children.end(), ui);
	if (findIt == _children.end())
		return false;

	// TODO: 삭제?
	_children.erase(findIt);
	return true;
}

void Panel::AddButton(Button* button)
{
	if (button == nullptr)
		return;

	_buttons.push_back(button);
}

bool Panel::RemoveButton(Button * button)
{
	auto findIt = std::find(_buttons.begin(), _buttons.end(), button);
	if (findIt == _buttons.end())
		return false;

	_buttons.erase(findIt);
	return true;
}
