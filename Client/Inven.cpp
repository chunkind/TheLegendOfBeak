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
#include "GameScene.h"
#include "ClientPacketHandler.h"
#include "NetMgr.h"

namespace
{
	// The inventory sprite has 8 x 8 slots, 32px each with a 4px gap.
	constexpr int COLUMNS = 8;
	constexpr int ROWS = 8;
	constexpr int SLOT_SIZE = 32;
	constexpr int STRIDE = 36;
	constexpr int ORIGIN_X = 18;
	constexpr int ORIGIN_Y = 43;

	POINT GetSlotPos(const RECT& panel, int index)
	{
		return { panel.left + ORIGIN_X + (index % COLUMNS) * STRIDE,
				 panel.top + ORIGIN_Y + (index / COLUMNS) * STRIDE };
	}

	// Returns -1 if the point is not on a slot.
	int HitTestSlot(const RECT& panel, POINT mouse)
	{
		const int dx = mouse.x - (panel.left + ORIGIN_X);
		const int dy = mouse.y - (panel.top + ORIGIN_Y);
		if (dx < 0 || dy < 0)
			return -1;

		const int col = dx / STRIDE;
		const int row = dy / STRIDE;
		if (col >= COLUMNS || row >= ROWS)
			return -1;
		if (dx % STRIDE >= SLOT_SIZE || dy % STRIDE >= SLOT_SIZE)
			return -1;

		return row * COLUMNS + col;
	}
}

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

	if (!IsVisible() || !GET(InputMgr)->GetButtonDown(KeyType::RightMouse))
		return;
	if (!IsMouseInRect())
		return;

	// Do not use items while the shop is open.
	if (GameScene* scene = GET(SceneMgr)->GetGameScene())
	{
		UI* shop = scene->GetUIByName("ShopUI");
		if (shop && shop->IsVisible())
			return;
	}

	MyPlayer* player = GET(SceneMgr)->GetMyPlayer();
	if (player == nullptr || player->info.hp() <= 0)
		return;

	const int slot = HitTestSlot(GetRect(), GET(InputMgr)->GetMousePos());
	if (slot < 0 || slot >= player->GetInventory().size())
		return;

	// The server validates and consumes the item, then replies with S_UseItem.
	GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_UseItem(static_cast<uint32>(slot)));
}

void Inven::Render(HDC hdc)
{
	Super::Render(hdc);

	if (MyPlayer* player = GET(SceneMgr)->GetMyPlayer())
	{
		const RECT panel = GetRect();
		const auto& items = player->GetInventory();
		for (int i = 0; i < items.size() && i < COLUMNS * ROWS; ++i)
		{
			const auto& item = items[i];
			const POINT slotPos = GetSlotPos(panel, i);
			const int x = slotPos.x;
			const int y = slotPos.y;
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