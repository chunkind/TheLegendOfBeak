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
	float invenHalfWidth = (float)(this->GetSprite()->GetSize().x / 2);
	float invenHalfHeight = (float)(this->GetSprite()->GetSize().y / 2);

	// header 생성
	{
		TopPanel* header = new TopPanel();
		Sprite* sprite = GET(ResMgr)->GetSprite(L"InvenHeader");

		float headerHalfHeight = (float)(sprite->GetSize().y / 2);

		header->SetPos({ 0, -invenHalfHeight + headerHalfHeight});
		header->SetSize(sprite->GetSize());
		header->SetSprite(sprite);
		header->SetVisible(true);
		this->SetHeader(header);
	}
	// 버튼
	{
		Button* button = new Button();
		Sprite* sprite = GET(ResMgr)->GetSprite(L"Ui_X");

		float buttonHalfWidth = (float)(sprite->GetSize().x / 2);
		float buttonHalfHeight = (float)(sprite->GetSize().y / 2);

		button->SetPos({ invenHalfWidth - buttonHalfWidth - 8.f, -invenHalfHeight + buttonHalfHeight + 4.f });
		button->SetSize(sprite->GetSize());
		button->SetSprite(sprite, BS_Default);
		button->SetSprite(GET(ResMgr)->GetSprite(L"UI_X_Press"), BS_Pressed);
		button->SetSprite(sprite, BS_Clicked);
		button->AddOnClickDelegate([this]() {
			this->SetVisible(false);
		});
		this->AddButton(button);
	}
}