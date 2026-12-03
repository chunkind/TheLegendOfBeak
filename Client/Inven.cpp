#include "pch.h"
#include "Inven.h"
#include "InputMgr.h"
#include "TopPanel.h"
#include "ResMgr.h"
#include "Button.h"
#include "SceneMgr.h"
#include "Scene.h"

Inven::Inven()
{
}

Inven::~Inven()
{
}

void Inven::BeginPlay()
{
	Super::BeginPlay();

	_isClick = false;

	// header 생성
	{
		TopPanel* header = new TopPanel();
		Sprite* sprite = GET(ResMgr)->GetSprite(L"InvenHeader");
		header->SetPos({ 0, 100});
		header->SetSize({ _size.x, 20 });
		header->SetSprite(sprite);
		header->SetVisible(true);
		_header = header;
	}
	// 버튼
	{
		Button* button = new Button();
		Sprite* sprite = GET(ResMgr)->GetSprite(L"Ui_X");
		button->SetPos({ 0, 0});
		button->SetSize({ 32, 32 });
		button->SetSprite(sprite, BS_Default);
		button->AddOnClickDelegate([this]() {
			this->SetVisible(false);
		});
		_buttons.push_back(button);
	}
}

void Inven::Tick()
{
	Super::Tick();
}

void Inven::Render(HDC hdc)
{
	Super::Render(hdc);

}
