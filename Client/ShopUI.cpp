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
#include "../Common/Fishing.h"

namespace
{
	constexpr int ROW_COUNT = 2;
	constexpr int ROW_STEP = 88;
	constexpr int SHOP_WIDTH = 432;
	constexpr int SHOP_HEIGHT = 384;
	constexpr int WINDOW_GAP = 16;
	constexpr RECT TRADE_RECT{ 254, 311, 398, 355 };
	constexpr RECT CLOSE_RECT{ 380, 12, 412, 44 };
	constexpr COLORREF INK = RGB(59, 32, 24);
	constexpr COLORREF MUTED_INK = RGB(105, 64, 43);
	constexpr COLORREF VERMILION = RGB(159, 47, 31);
	constexpr COLORREF JADE = RGB(31, 69, 63);

	uint32 InBag(const MyPlayer& player, Protocol::ITEM_TYPE type)
	{
		for (const auto& stack : player.GetInventory())
			if (stack.item_type() == type) return stack.count();
		return 0;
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
	_fishing = false;
	_title = title;
	_items = items;
	_selectedIdx = 0;
	_firstRow = 0;
	_pressed = Control::None;
	_skipInputOnce = true;
	_resultMsg.clear();
	SetVisible(true);
}

void ShopUI::OpenFishing()
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player) return;

	vector<ShopItem> items;
	for (auto type : { Protocol::ITEM_TYPE_ROD, Protocol::ITEM_TYPE_CRUCIAN, Protocol::ITEM_TYPE_CARP,
		Protocol::ITEM_TYPE_CATFISH, Protocol::ITEM_TYPE_SMELT, Protocol::ITEM_TYPE_MANDARIN })
		items.push_back({ type, Fishing::Name(type), Fishing::Price(type), {} });

	Open(L"낚시용품", items);
	_fishing = true;
	player->SetState(EVENT);
	if (InBag(*player, Protocol::ITEM_TYPE_ROD))
	{
		for (int i = 1; i < static_cast<int>(_items.size()); ++i)
			if (InBag(*player, _items[i].itemType))
			{
				Select(i);
				break;
			}
	}
}

void ShopUI::Close()
{
	if (!IsOpen())
		return;

	SetVisible(false);
	if (_fishing)
	{
		if (auto* player = GET(SceneMgr)->GetMyPlayer(); player && player->info.state() == EVENT)
			player->SetState(IDLE);
		_fishing = false;
	}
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
	_waitingTrade = false;
	if (!IsOpen())
		return;

	const ShopItem* item = FindItem(itemType);
	if (!item) return;
	if (success)
	{
		_resultMsg = Fishing::IsFish(itemType)
			? std::format(L"{} 한 마리 판매  +{}원", item->name, item->price)
			: std::format(L"{} 구매 완료", item->name);
		_resultColor = RGB(26, 91, 64);
	}
	else
	{
		_resultMsg = _fishing ? L"거래할 수 없습니다. 가방과 소지금을 확인하세요." : L"골드가 부족합니다.";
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

int ShopUI::VisibleRows() const
{
	return _fishing ? static_cast<int>(_items.size()) : ROW_COUNT;
}

RECT ShopUI::ItemRect(int row) const
{
	if (_fishing)
	{
		if (row == 0) return { 24, 60, SHOP_WIDTH - 24, 94 };
		const int y = 116 + (row - 1) * 28;
		return { 24, y, SHOP_WIDTH - 24, y + 28 };
	}
	const int y = 78 + row * ROW_STEP;
	return { 24, y, SHOP_WIDTH - 24, y + 72 };
}

void ShopUI::Select(int index)
{
	_selectedIdx = index;
	if (index < _firstRow)
		_firstRow = index;
	else if (index >= _firstRow + VisibleRows())
		_firstRow = index - VisibleRows() + 1;
	_resultMsg.clear();
}

bool ShopUI::CanTrade() const
{
	if (_items.empty() || _waitingTrade) return false;
	if (!_fishing) return true;
	const auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player) return false;
	const auto& item = _items[_selectedIdx];
	const auto count = InBag(*player, item.itemType);
	return Fishing::IsFish(item.itemType) ? count > 0 : count == 0 && player->info.money() >= item.price;
}

void ShopUI::TradeSelected()
{
	if (!CanTrade()) return;

	// Only S_Buy confirms the trade and updates the balance.
	const auto type = _items[_selectedIdx].itemType;
	GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Buy(type, Fishing::IsFish(type)));
	_waitingTrade = true;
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
		else if (inside && !_waitingTrade && count > 0)
		{
			if (CanTrade() && ::PtInRect(&TRADE_RECT, mouse))
				_pressed = Control::Trade;
			for (int row = 0; row < VisibleRows() && _firstRow + row < count; ++row)
			{
				const RECT rect = ItemRect(row);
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
		else if (inside && clicked == Control::Trade && ::PtInRect(&TRADE_RECT, mouse))
			TradeSelected();
		return;
	}

	if (count == 0 || _waitingTrade || _pressed != Control::None)
		return;

	if (input->GetButtonDown(KeyType::W) || input->GetButtonDown(KeyType::Up))
		Select((_selectedIdx + count - 1) % count);
	else if (input->GetButtonDown(KeyType::S) || input->GetButtonDown(KeyType::Down))
		Select((_selectedIdx + 1) % count);
	else if (input->GetButtonDown(KeyType::SpaceBar))
		TradeSelected();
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

	const MyPlayer* player = GET(SceneMgr)->GetMyPlayer();
	const int count = static_cast<int>(_items.size());
	auto band = [&](RECT area, COLORREF color, bool outlined)
	{
		::OffsetRect(&area, left, top);
		const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
		const auto old = ::SetDCBrushColor(hdc, color);
		::FillRect(hdc, &area, brush);
		if (outlined)
		{
			::SetDCBrushColor(hdc, VERMILION);
			::FrameRect(hdc, &area, brush);
		}
		::SetDCBrushColor(hdc, old);
	};
	if (_fishing)
	{
		constexpr auto paper = RGB(255, 240, 191);
		label(337, 18, L"↑↓ 선택", 13, MUTED_INK, false, TA_CENTER);
		band({ 24, 95, SHOP_WIDTH - 24, 115 }, JADE, false);
		label(42, 96, L"물고기 매입", 13, paper);
		label(264, 96, L"보유량", 13, paper, true, TA_RIGHT);
		label(388, 96, L"한 마리 가격", 13, paper, true, TA_RIGHT);
	}

	for (int row = 0; row < VisibleRows() && _firstRow + row < count; ++row)
	{
		const int index = _firstRow + row;
		const ShopItem& item = _items[index];
		const RECT rect = ItemRect(row);
		if (_fishing)
		{
			const bool selected = index == _selectedIdx;
			const auto owned = player ? InBag(*player, item.itemType) : 0;
			const bool rod = item.itemType == Protocol::ITEM_TYPE_ROD;
			const int center = (rect.top + rect.bottom) / 2;
			if (selected)
				band(rect, RGB(255, 213, 123), true);
			DrawItemIcon(hdc, item.itemType, left + 41, top + center - 16);
			const auto color = selected || rod || owned ? INK : MUTED_INK;
			label(83, center - 11, item.name, 16, color, rod || selected || owned);
			const wstring stock = rod ? (owned ? L"보유 중" : L"구매") : std::format(L"{}마리", owned);
			label(264, center - 10, stock, 15, owned ? JADE : color, true, TA_RIGHT);
			label(388, center - 11, std::format(L"{}원", item.price), 16, color, true, TA_RIGHT);
			continue;
		}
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
	if (count > VisibleRows())
		label(340, 18, std::format(L"{} / {}", _selectedIdx + 1, count), 14, MUTED_INK, false, TA_CENTER);

	const bool sell = _fishing && Fishing::IsFish(_items[_selectedIdx].itemType);
	const bool haveRod = _fishing && player && InBag(*player, Protocol::ITEM_TYPE_ROD);
	const bool enabled = CanTrade();
	const int messageY = _fishing ? 266 : 273;
	if (_waitingTrade)
		label(SHOP_WIDTH / 2, messageY, L"거래 확인 중…", 15, MUTED_INK, true, TA_CENTER);
	else if (!_resultMsg.empty())
		label(SHOP_WIDTH / 2, messageY, _resultMsg, 15, _resultColor, true, TA_CENTER);
	else if (_fishing)
	{
		const auto* hint = sell ? (enabled ? L"한 번에 한 마리씩 팔 수 있어요." : L"가방에 이 물고기가 없어요.") :
			haveRod ? L"낚싯대를 이미 가지고 있어요." :
			enabled ? L"낚싯대는 한 번 사면 계속 쓸 수 있어요." : L"낚싯대를 사려면 돈이 더 필요해요.";
		label(SHOP_WIDTH / 2, messageY, hint, 14, JADE, true, TA_CENTER);
	}
	else
		label(SHOP_WIDTH / 2, 273, L"W/S 또는 ↑↓ 선택     Space 구매     Esc 닫기", 14, MUTED_INK, false, TA_CENTER);
	if (_fishing)
		label(SHOP_WIDTH / 2, 286, L"물가에서 F 던지기    ! 뜨면 Space 낚기    Esc 취소", 13, MUTED_INK, false, TA_CENTER);

	DrawSprite(hdc, L"ShopCoin", left + 30, top + 321);
	label(60, 320, _fishing ? L"소지금" : L"보유 골드", 17, INK);
	const auto money = std::to_wstring(player ? player->info.money() : 0);
	label(208, 318, _fishing ? money + L"원" : money, 19, INK, true, TA_RIGHT);

	const bool down = _pressed == Control::Trade;
	const wchar_t* key = !enabled ? L"ShopBuyDisabled" : down ? L"ShopBuyPressed" : L"ShopBuy";
	DrawSprite(hdc, key, left + TRADE_RECT.left, top + TRADE_RECT.top);
	const int y = TRADE_RECT.top + (down ? 1 : 0);
	label(TRADE_RECT.left + 40, y + 7, sell ? L"판매" : haveRod ? L"보유" : L"구매", 20, RGB(255, 244, 222), true, TA_CENTER);
	label(TRADE_RECT.left + 104, y + 11, L"Space", 13, INK, true, TA_CENTER);
}
