#include "pch.h"
#include "Inven.h"
#include "InputMgr.h"
#include "TopPanel.h"
#include "ResMgr.h"
#include "Button.h"
#include "SceneMgr.h"
#include "Scene.h"
#include "Sprite.h"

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
}

void Inven::Tick()
{
	Super::Tick();
}

void Inven::Render(HDC hdc)
{
	Super::Render(hdc);

}

void Inven::SetPos(Vec2 pos)
{
	Super::SetPos(pos);
}


void Inven::DefaultSetting()
{
	// header 생성
	{
		TopPanel* header = new TopPanel();
		Sprite* sprite = GET(ResMgr)->GetSprite(L"InvenHeader");
		header->SetPos({ 0, -(float)(this->GetSprite()->GetSize().y / 2) });
		header->SetSize({ sprite->GetSize().x, 20 });
		header->SetSprite(sprite);
		header->SetVisible(true);
		this->SetHeader(header);
	}
	// 버튼
	{
		Button* button = new Button();
		Sprite* sprite = GET(ResMgr)->GetSprite(L"Ui_X");
		button->SetPos({ (float)(this->GetSprite()->GetSize().x / 2) - (float)(sprite->GetSize().x / 2), -(float)(this->GetSprite()->GetSize().y / 2) });
		button->SetSize({ 32, 32 });
		button->SetSprite(sprite, BS_Default);
		button->AddOnClickDelegate([this]() {
			this->SetVisible(false);
		});
		this->AddButton(button);
	}
}