#include "pch.h"
#include "ShopUI.h"
#include "InputMgr.h"
#include "SceneMgr.h"
#include "Scene.h"
#include "Inven.h"
#include "MyPlayer.h"
#include "NetMgr.h"
#include "ClientPacketHandler.h"
#include "ResMgr.h"
#include "Sprite.h"

namespace
{
	constexpr int ROW_COUNT = 2;
	constexpr int ROW_STEP = 88;
	constexpr int SHOP_WIDTH = 432;
	constexpr int SHOP_HEIGHT = 384;
	constexpr int WINDOW_GAP = 16;
	constexpr RECT BUY_RECT{ 254, 311, 398, 355 };
	constexpr RECT CLOSE_RECT{ 380, 12, 412, 44 };
	constexpr COLORREF INK = RGB(59, 32, 24);
	constexpr COLORREF MUTED_INK = RGB(105, 64, 43);
	constexpr COLORREF VERMILION = RGB(159, 47, 31);

	RECT RowRect(int row)
	{
		const int y = 78 + row * ROW_STEP;
		return { 24, y, SHOP_WIDTH - 24, y + 72 };
	}

	Inven* Inventory()
	{
		Scene* scene = GET(SceneMgr)->GetCurrentScene();
		return scene ? dynamic_cast<Inven*>(scene->GetUIByName("Inven")) : nullptr;
	}

	// Keep the border, blossoms, seal and binding at 1:1. Only the blank paper
	// between them is shortened horizontally or repeated vertically.
	void DrawPaper(HDC dc, Sprite* sprite, const RECT& target)
	{
		if (!sprite)
			return;

		const Vec2Int origin = sprite->GetPos();
		const Vec2Int size = sprite->GetSize();
		const int width = target.right - target.left;
		const int height = target.bottom - target.top;
		const int trim = (size.x - width) / 2;
		const int extra = height - size.y;
		const int split = extra ? 128 : height;
		const BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
		auto strip = [&](int x, int sourceX, int w)
		{
			::AlphaBlend(dc, target.left + x, target.top, w, split,
				sprite->GetDC(), origin.x + sourceX, origin.y, w, split, blend);
			if (extra)
				::AlphaBlend(dc, target.left + x, target.top + split, w, height - split,
					sprite->GetDC(), origin.x + sourceX, origin.y + split - extra, w, height - split, blend);
		};
		strip(0, 0, 156);
		strip(156, 156 + trim, 156);
		strip(312, 312 + 2 * trim, width - 312);
	}

}

ShopUI::ShopUI()
{
	_size = { SHOP_WIDTH, SHOP_HEIGHT };
	SetPos({ WINDOW_GAP + SHOP_WIDTH / 2.f, GWinSizeY * 0.5f });
	SetVisible(false);
}

ShopUI::~ShopUI() = default;

void ShopUI::Open(const wstring& title, const vector<ShopItem>& items)
{
	if (Inven* inventory = Inventory())
	{
		if (!IsOpen())
		{
			_inventoryWasVisible = inventory->IsVisible();
			_inventoryPos = inventory->GetPos();
		}

		const float invX = _pos.x + _size.x * 0.5f + WINDOW_GAP + inventory->GetSize().x * 0.5f;
		inventory->SetDraggable(false);
		inventory->SetPos({ invX, _pos.y });
		inventory->SetVisible(true);
	}
	_title = title;
	_items = items;
	_selectedIdx = 0;
	_firstRow = 0;
	_pressed = Control::None;
	_skipInputOnce = true;
	_resultMsg.clear();
	SetVisible(true);
}

void ShopUI::Close()
{
	if (!IsOpen())
		return;

	SetVisible(false);
	_pressed = Control::None;
	if (Inven* inventory = Inventory())
	{
		inventory->SetPos(_inventoryPos);
		inventory->SetDraggable(true);
		inventory->SetVisible(_inventoryWasVisible);
	}
}

void ShopUI::OnBuyResult(bool success, Protocol::ITEM_TYPE itemType)
{
	_waitingBuy = false;
	if (!IsOpen())
		return;

	const ShopItem* item = FindItem(itemType);
	if (success)
	{
		_resultMsg = std::format(L"{} 구매 완료", item ? item->name : L"아이템");
		_resultColor = RGB(26, 91, 64);
	}
	else
	{
		_resultMsg = L"골드가 부족합니다.";
		_resultColor = VERMILION;
	}
}

const ShopItem* ShopUI::FindItem(Protocol::ITEM_TYPE itemType)
{
	for (const ShopItem& item : _items)
		if (item.itemType == itemType)
			return &item;
	return nullptr;
}

void ShopUI::Select(int index)
{
	_selectedIdx = index;
	if (index < _firstRow)
		_firstRow = index;
	else if (index >= _firstRow + ROW_COUNT)
		_firstRow = index - ROW_COUNT + 1;
	_resultMsg.clear();
}

void ShopUI::BuySelected()
{
	if (_items.empty() || _waitingBuy)
		return;

	// Only S_Buy confirms the purchase and updates the balance.
	GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Buy(_items[_selectedIdx].itemType));
	_waitingBuy = true;
	_resultMsg.clear();
}

void ShopUI::Tick()
{
	if (!IsOpen())
		return;

	if (_skipInputOnce)
	{
		_skipInputOnce = false;
		return;
	}

	auto* input = GET(InputMgr);
	if (input->GetButtonDown(KeyType::Esc))
	{
		Close();
		return;
	}

	if (input->GetButtonDown(KeyType::I))
	{
		if (Inven* inventory = Inventory())
			inventory->SetVisible(!inventory->IsVisible());
		return;
	}

	const int count = static_cast<int>(_items.size());
	const RECT panel = GetRect();
	POINT mouse = input->GetMousePos();
	mouse.x -= panel.left;
	mouse.y -= panel.top;
	const bool inside = IsMouseInRect();

	if (input->GetButtonDown(KeyType::LeftMouse))
	{
		_pressed = Control::None;
		if (inside && ::PtInRect(&CLOSE_RECT, mouse))
			_pressed = Control::Close;
		else if (inside && !_waitingBuy && count > 0)
		{
			if (::PtInRect(&BUY_RECT, mouse))
				_pressed = Control::Buy;
			for (int row = 0; row < ROW_COUNT && _firstRow + row < count; ++row)
			{
				const RECT rect = RowRect(row);
				if (::PtInRect(&rect, mouse))
					Select(_firstRow + row);
			}
		}
		return;
	}

	if (input->GetButtonUp(KeyType::LeftMouse))
	{
		const Control clicked = _pressed;
		_pressed = Control::None;
		if (inside && clicked == Control::Close && ::PtInRect(&CLOSE_RECT, mouse))
			Close();
		else if (inside && clicked == Control::Buy && ::PtInRect(&BUY_RECT, mouse))
			BuySelected();
		return;
	}

	if (count == 0 || _waitingBuy || _pressed != Control::None)
		return;

	if (input->GetButtonDown(KeyType::W) || input->GetButtonDown(KeyType::Up))
		Select((_selectedIdx + count - 1) % count);
	else if (input->GetButtonDown(KeyType::S) || input->GetButtonDown(KeyType::Down))
		Select((_selectedIdx + 1) % count);
	else if (input->GetButtonDown(KeyType::SpaceBar))
		BuySelected();
}

void ShopUI::Render(HDC hdc)
{
	if (!IsOpen())
		return;

	const RECT panel = GetRect();
	DrawPaper(hdc, GetSprite(), panel);
	const int left = panel.left;
	const int top = panel.top;
	auto label = [&](int x, int y, const wstring& text, int size, COLORREF color, bool bold = true, UINT align = TA_LEFT)
	{
		const UINT old = ::SetTextAlign(hdc, align | TA_TOP);
		Utils::DrawText(hdc, { float(left + x), float(top + y) }, text, bold, size, color);
		::SetTextAlign(hdc, old);
	};

	label(SHOP_WIDTH / 2, 11, _title, 24, INK, true, TA_CENTER);
	DrawSprite(hdc, _pressed == Control::Close ? L"UI_X_Press" : L"Ui_X", left + CLOSE_RECT.left, top + CLOSE_RECT.top);

	const int count = static_cast<int>(_items.size());
	for (int row = 0; row < ROW_COUNT && _firstRow + row < count; ++row)
	{
		const int index = _firstRow + row;
		const ShopItem& item = _items[index];
		const RECT rect = RowRect(row);
		if (index == _selectedIdx)
			DrawPaper(hdc, GET(ResMgr)->GetSprite(L"ShopSelection"),
				{ left + rect.left, top + rect.top, left + rect.right, top + rect.bottom });

		DrawItemIcon(hdc, item.itemType, left + 48, top + rect.top + 4, 2);
		label(122, rect.top + 8, item.name, 19, INK);
		label(122, rect.top + 37, item.desc, 15, MUTED_INK, false);
		DrawSprite(hdc, L"ShopCoin", left + 320, top + rect.top + 24);
		label(388, rect.top + 21, std::to_wstring(item.price), 20, INK, true, TA_RIGHT);
	}

	if (_items.empty())
		label(SHOP_WIDTH / 2, 144, L"판매 중인 상품이 없습니다.", 17, MUTED_INK, true, TA_CENTER);
	if (count > ROW_COUNT)
		label(340, 18, std::format(L"{} / {}", _selectedIdx + 1, count), 14, MUTED_INK, false, TA_CENTER);

	if (_waitingBuy)
		label(SHOP_WIDTH / 2, 273, L"구매 확인 중…", 15, MUTED_INK, true, TA_CENTER);
	else if (!_resultMsg.empty())
		label(SHOP_WIDTH / 2, 273, _resultMsg, 15, _resultColor, true, TA_CENTER);
	else
		label(SHOP_WIDTH / 2, 273, L"W/S 또는 ↑↓ 선택     Space 구매     Esc 닫기", 14, MUTED_INK, false, TA_CENTER);

	const MyPlayer* player = GET(SceneMgr)->GetMyPlayer();
	DrawSprite(hdc, L"ShopCoin", left + 30, top + 321);
	label(60, 320, L"보유 골드", 17, INK);
	label(208, 318, std::to_wstring(player ? player->info.money() : 0), 19, INK, true, TA_RIGHT);

	const bool down = _pressed == Control::Buy;
	const wchar_t* key = (_waitingBuy || count == 0) ? L"ShopBuyDisabled" : down ? L"ShopBuyPressed" : L"ShopBuy";
	DrawSprite(hdc, key, left + BUY_RECT.left, top + BUY_RECT.top);
	const int y = BUY_RECT.top + (down ? 1 : 0);
	label(BUY_RECT.left + 40, y + 7, L"구매", 20, RGB(255, 244, 222), true, TA_CENTER);
	label(BUY_RECT.left + 104, y + 11, L"Space", 13, INK, true, TA_CENTER);
}
