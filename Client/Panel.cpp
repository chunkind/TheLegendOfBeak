#include "pch.h"
#include "Panel.h"
#include "TopPanel.h"
#include "InputMgr.h"
#include "ResMgr.h"

Panel::Panel()
{
	_isClick = false;
	CreateHeader();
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
		_header->BeginPlay();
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

		_clickPoint = mousePos;
	}

	for (UI* child : _children)
		child->Tick();

	if (_header != nullptr)
		_header->Tick();
}

void Panel::Render(HDC hdc)
{
	Super::Render(hdc);

	for (UI* child : _children)
		child->Render(hdc);

	if (_header != nullptr)
		_header->Render(hdc);
}

void Panel::SetPos(Vec2 pos)
{
	Super::SetPos(pos);

	if (_header != nullptr)
	{
		_header->SetSize({ _size.x, 20 });
		_header->SetPos({ pos.x, pos.y - _size.y/2 + _header->GetSize().y/2 });
	}
}

void Panel::CreateHeader()
{
	if (_header != nullptr)
		return;

	TopPanel* header = new TopPanel();
	Sprite* sprite = GET(ResMgr)->GetSprite(L"InvenHeader");

	header->SetPos({ _pos.x, _pos.y + _size.y/2});
	header->SetSize({_size.x, 20});
	header->SetSprite(sprite);
	header->SetVisible(true);

	_header = header;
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