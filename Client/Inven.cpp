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

	// Cooldown per item type in ms. Keep in sync with Player.cpp on the server.
	constexpr ULONGLONG USE_ITEM_COOLDOWN_MS = 1000;

	POINT GetSlotPos(const RECT& panel, int index)
	{
		return { panel.left + ORIGIN_X + (index % COLUMNS) * STRIDE,
				 panel.top + ORIGIN_Y + (index / COLUMNS) * STRIDE };
	}

	// Draws a translucent dark wedge over the slot icon. The wedge starts at 12 o'clock and shrinks
	// clockwise as the cooldown runs out. ratio: remaining cooldown, 1.0 (just used) -> 0.0 (ready).
	void DrawCooldownShade(HDC hdc, int x, int y, float ratio)
	{
		ratio = std::clamp(ratio, 0.f, 1.f);
		if (ratio <= 0.f)
			return;

		constexpr float PI = 3.14159265f;
		constexpr float RADIUS = SLOT_SIZE * 1.0f; // larger than the half diagonal, so the corners are covered
		constexpr int STEPS = 24;
		const float cx = x + SLOT_SIZE * 0.5f;
		const float cy = y + SLOT_SIZE * 0.5f;
		const float startAngle = (1.f - ratio) * 2.f * PI;
		const float endAngle = 2.f * PI;

		POINT points[STEPS + 2];
		points[0] = { static_cast<LONG>(cx), static_cast<LONG>(cy) };
		for (int i = 0; i <= STEPS; ++i)
		{
			const float angle = startAngle + (endAngle - startAngle) * i / STEPS;
			points[i + 1] = { static_cast<LONG>(cx + RADIUS * ::sinf(angle)),
							  static_cast<LONG>(cy - RADIUS * ::cosf(angle)) };
		}

		HRGN wedge = ::CreatePolygonRgn(points, STEPS + 2, WINDING);
		HDC srcDc = ::CreateCompatibleDC(hdc);
		HBITMAP srcBmp = ::CreateCompatibleBitmap(hdc, 1, 1);
		if (wedge && srcDc && srcBmp)
		{
			HGDIOBJ oldBmp = ::SelectObject(srcDc, srcBmp);
			::SetPixel(srcDc, 0, 0, RGB(0, 0, 0));

			const int saved = ::SaveDC(hdc);
			::IntersectClipRect(hdc, x, y, x + SLOT_SIZE, y + SLOT_SIZE);
			::ExtSelectClipRgn(hdc, wedge, RGN_AND);
			const BLENDFUNCTION blend = { AC_SRC_OVER, 0, 130, 0 };
			::AlphaBlend(hdc, x, y, SLOT_SIZE, SLOT_SIZE, srcDc, 0, 0, 1, 1, blend);
			::RestoreDC(hdc, saved);

			::SelectObject(srcDc, oldBmp);
		}
		if (srcBmp) ::DeleteObject(srcBmp);
		if (srcDc) ::DeleteDC(srcDc);
		if (wedge) ::DeleteObject(wedge);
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

	// Skip the request while the item is on cooldown (the server checks it as well).
	const ULONGLONG now = ::GetTickCount64();
	ULONGLONG& readyTick = _useReadyTick[player->GetInventory()[slot].item_type()];
	if (now < readyTick)
		return;
	readyTick = now + USE_ITEM_COOLDOWN_MS;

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

			// Cooldown shade on top of the icon.
			const auto cooldown = _useReadyTick.find(item.item_type());
			if (cooldown != _useReadyTick.end() && cooldown->second > ::GetTickCount64())
			{
				const float remain = static_cast<float>(cooldown->second - ::GetTickCount64());
				DrawCooldownShade(hdc, x, y, remain / USE_ITEM_COOLDOWN_MS);
			}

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