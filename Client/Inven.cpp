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
#include "../Common/Fishing.h"

namespace
{
	// The inventory sprite has 8 x 8 slots, 32px each with a 4px gap.
	constexpr int COLUMNS = 8;
	constexpr int ROWS = 8;
	constexpr int SLOT_SIZE = 32;
	constexpr int STRIDE = 36;
	constexpr int ORIGIN_X = 18;
	constexpr int ORIGIN_Y = 43;

	// Cooldown per item type in ms. Keep in sync with Player.cpp on the server.
	constexpr ULONGLONG USE_ITEM_COOLDOWN_MS = 1000;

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

int Inven::HoveredSlot()
{
	if (!IsVisible() || !IsMouseInRect()) return -1;
	return HitTestSlot(GetRect(), GET(InputMgr)->GetMousePos());
}

void Inven::Tick()
{
	Super::Tick();

	// A press on an occupied cell drags the item, not the window.
	auto* input = GET(InputMgr);
	if (input->GetButtonDown(KeyType::LeftMouse))
	{
		auto* player = GET(SceneMgr)->GetMyPlayer();
		const int slot = HoveredSlot();
		if (player && slot >= 0 && slot < player->GetInventory().size())
			_isClick = false;
	}
	if (input->GetButtonDown(KeyType::RightMouse))
		UseItem(HoveredSlot());
}

void Inven::UseItem(int slot)
{
	// Do not use items while the shop is open.
	if (GameScene* scene = GET(SceneMgr)->GetGameScene())
	{
		UI* shop = scene->GetUIByName("ShopUI");
		if (shop && shop->IsVisible())
			return;
	}

	MyPlayer* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || !player->CanUseQuickSlots())
		return;

	if (slot < 0 || slot >= player->GetInventory().size())
		return;

	const auto type = player->GetInventory()[slot].item_type();
	if (!IsConsumable(type))
		return;

	// Skip the request while the item is on cooldown (the server checks it as well).
	const ULONGLONG now = ::GetTickCount64();
	ULONGLONG& readyTick = _useReadyTick[type];
	if (now < readyTick)
		return;
	readyTick = now + USE_ITEM_COOLDOWN_MS;

	// The server validates and consumes the item, then replies with S_UseItem.
	GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_UseItem(static_cast<uint32>(slot)));
}

void Inven::RenderCooldown(HDC dc, Protocol::ITEM_TYPE item, int x, int y) const
{
	const auto cooldown = _useReadyTick.find(item);
	const auto now = ::GetTickCount64();
	if (cooldown != _useReadyTick.end() && cooldown->second > now)
		DrawCooldownShade(dc, x, y, float(cooldown->second - now) / USE_ITEM_COOLDOWN_MS);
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

			if (item.item_type() == Protocol::ITEM_TYPE_ROD)
				continue; // A permanent tool needs no stack badge.
			if (item.mature_count())
			{
				// A little gold diamond identifies a stack containing premium fish.
				const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
				const auto oldColor = ::GetDCBrushColor(hdc);
				for (int k=-4; k<=4; ++k)
				{
					const int r = 4-abs(k);
					RECT line{ x+6-r, y+6+k, x+7+r, y+7+k };
					::SetDCBrushColor(hdc, RGB(80,51,56));
					::FillRect(hdc,&line,brush);
					if (r == 0) continue;
					++line.left; --line.right;
					::SetDCBrushColor(hdc, k < 0 ? RGB(255,246,227) : RGB(255,183,68));
					::FillRect(hdc,&line,brush);
				}
				::SetDCBrushColor(hdc,oldColor);
			}
			RenderCooldown(hdc, item.item_type(), x, y);

			const wstring count = std::to_wstring(item.count());
			const int width = 5 + 7 * static_cast<int>(count.size());
			const RECT badge{ x + 31 - width, y + 18, x + 31, y + 31 };
			const COLORREF old = ::SetDCBrushColor(hdc, RGB(76, 41, 29));
			::FillRect(hdc, &badge, (HBRUSH)::GetStockObject(DC_BRUSH));
			::SetDCBrushColor(hdc, old);
			Utils::DrawText(hdc, { float(x + 29), float(y + 16) }, count, true, 12, RGB(255, 244, 214), true);
		}

		const int hovered = HoveredSlot();
		if (hovered >= 0 && hovered < items.size())
		{
			const auto type = items[hovered].item_type();
			if (Fishing::IsSupply(type) || Fishing::IsFish(type))
			{
				const auto pos = GetSlotPos(panel, hovered);
				const LONG x = std::clamp(pos.x - 120, panel.left + 10, panel.right - 290);
				const LONG y = pos.y + 62 < panel.bottom - 40 ? pos.y + 34 : pos.y - 30;
				const RECT tip{ x, y, x + 280, y + 28 };
				const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
				const auto old = ::SetDCBrushColor(hdc, RGB(31, 69, 63));
				::FillRect(hdc, &tip, brush);
				::SetDCBrushColor(hdc, RGB(38, 31, 41));
				::FrameRect(hdc, &tip, brush);
				::SetDCBrushColor(hdc, old);
				Utils::DrawText(hdc, { float(x + 9), float(y + 4) }, Fishing::Name(type), true, 14, RGB(255, 240, 191));
				const auto grown = items[hovered].mature_count();
				const auto hint = type == Protocol::ITEM_TYPE_ROD ? L"물가에서 F로 미끼 선택" :
					type == Protocol::ITEM_TYPE_FISH_FOOD ? L"옥탑방 어항에서 F로 먹이 주기" :
					Fishing::IsBait(type) ? Fishing::Description(type) :
					grown ? std::format(L"다 자란 {}마리 · 각 {}원", grown, Fishing::SalePrice(type,true)) :
					std::format(L"낚시용품 매입가 {}원", Fishing::Price(type));
				Utils::DrawText(hdc, { float(x + 271), float(y + 4) }, hint, false, 13, RGB(255, 246, 227), true);
			}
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