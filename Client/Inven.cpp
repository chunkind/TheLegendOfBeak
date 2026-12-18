#include "pch.h"
#include "Inven.h"
#include "InputMgr.h"
#include "TopPanel.h"
#include "ResMgr.h"
#include "Button.h"
#include "SceneMgr.h"
#include "MyPlayer.h"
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

	if (MyPlayer* player = GET(SceneMgr)->GetMyPlayer())
	{
		// The inventory sprite has 8 x 8 slots, 32px each with a 4px gap.
		constexpr int columns = 8;
		constexpr int stride = 36;
		const RECT panel = GetRect();
		const auto& items = player->GetInventory();
		for (int i = 0; i < items.size() && i < columns * 8; ++i)
		{
			const auto& item = items[i];
			const int x = panel.left + 18 + (i % columns) * stride;
			const int y = panel.top + 43 + (i / columns) * stride;
			DrawItemIcon(hdc, item.item_type(), x, y);

			const wstring count = std::to_wstring(item.count());
			const int width = 5 + 7 * static_cast<int>(count.size());
			const RECT badge{ x + 31 - width, y + 18, x + 31, y + 31 };
			const COLORREF old = ::SetDCBrushColor(hdc, RGB(76, 41, 29));
			::FillRect(hdc, &badge, (HBRUSH)::GetStockObject(DC_BRUSH));
			::SetDCBrushColor(hdc, old);
			Utils::DrawText(hdc, { float(x + 29), float(y + 16) }, count, true, 12, RGB(255, 244, 214), true);
		}

		const Vec2 amount = { _pos.x + 55.f, _pos.y + 153.f };
		Utils::DrawText(hdc, amount, std::format(L"{}", player->info.money()), true, 15, RGB(63, 33, 24), true);
	}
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