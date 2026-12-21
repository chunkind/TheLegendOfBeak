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
#include <algorithm>

namespace
{
	constexpr int ROW_COUNT = 2;
	constexpr int ROW_STEP = 88;
	constexpr int SHOP_WIDTH = 432;
	constexpr int SHOP_HEIGHT = 384;
	constexpr int WINDOW_GAP = 16;
	constexpr RECT TRADE_RECT{ 254, 311, 398, 355 };
	constexpr RECT CLOSE_RECT{ 380, 12, 412, 44 };
	constexpr RECT SUPPLIES_TAB{ 24, 60, 215, 86 };
	constexpr RECT SALES_TAB{ 217, 60, SHOP_WIDTH - 24, 86 };
	constexpr COLORREF INK = RGB(59, 32, 24);
	constexpr COLORREF MUTED_INK = RGB(105, 64, 43);
	constexpr COLORREF VERMILION = RGB(159, 47, 31);
	constexpr COLORREF JADE = RGB(31, 69, 63);

	struct Stock
	{
		uint32 total, mature;
	};

	Stock InBag(const MyPlayer* player, Protocol::ITEM_TYPE type)
	{
		if (!player) return {};
		for (const auto& stack : player->GetInventory())
			if (stack.item_type() == type)
				return { stack.count(), stack.mature_count() };
		return {};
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
	_selling = false;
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

	Open(L"낚시용품", {});
	_fishing = true;
	player->SetState(EVENT);
	const bool rod = InBag(player, Protocol::ITEM_TYPE_ROD).total > 0;
	const bool fish = std::any_of(std::begin(Fishing::Species), std::end(Fishing::Species),
		[player](auto type) { return InBag(player, type).total > 0; });
	ShowFishingTab(rod && fish);
}

void ShopUI::ShowFishingTab(bool selling)
{
	_selling = selling;
	_items.clear();
	auto* player = GET(SceneMgr)->GetMyPlayer();
	int first = 0;
	if (selling)
	{
		for (auto type : Fishing::Species)
			_items.push_back({ type, Fishing::Name(type), Fishing::Price(type), {} });
		for (int i = 0; i < static_cast<int>(_items.size()); ++i)
			if (InBag(player, _items[i].itemType).total)
			{
				first = i;
				break;
			}
	}
	else
	{
		for (auto type : Fishing::Supplies)
			_items.push_back({ type, Fishing::Name(type), Fishing::Price(type), Fishing::Description(type) });
		if (InBag(player, Protocol::ITEM_TYPE_ROD).total) first = 1;
	}
	Select(first);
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
		_selling = false;
	}
	_pressed = Control::None;
	if (Inven* inventory = Inventory())
	{
		inventory->SetPos(_inventoryPos);
		inventory->SetDraggable(true);
		inventory->SetVisible(_inventoryWasVisible);
	}
}

void ShopUI::OnBuyResult(bool success, Protocol::ITEM_TYPE itemType, int32 salePrice)
{
	_waitingTrade = false;
	if (!IsOpen())
		return;

	const ShopItem* item = FindItem(itemType);
	if (!item) return;
	if (success)
	{
		if (Fishing::IsFish(itemType))
		{
			// The updated bag may already be out of mature fish.
			_resultMsg = std::format(L"{}{} 한 마리 판매  +{}원",
				salePrice > item->price ? L"다 자란 " : L"", item->name, salePrice);
		}
		else if (Fishing::IsBait(itemType))
			_resultMsg = std::format(L"{} {}개 구매  -{}원", item->name, Fishing::Bundle(itemType), item->price);
		else
			_resultMsg = std::format(L"{} 구매 완료", item->name);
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
		const int height = 150 / VisibleRows();
		const int y = 106 + row * height;
		return { 24, y, SHOP_WIDTH - 24, y + height };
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
	const auto stock = InBag(player, item.itemType);
	if (_selling) return stock.total > 0;
	if (item.itemType == Protocol::ITEM_TYPE_ROD && stock.total) return false;
	return player->info.money() >= item.price;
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
			if (_fishing && (::PtInRect(&SUPPLIES_TAB, mouse) || ::PtInRect(&SALES_TAB, mouse)))
			{
				const bool sales = ::PtInRect(&SALES_TAB, mouse) != FALSE;
				if (_selling != sales) ShowFishingTab(sales);
				return;
			}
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

	if (_selling && (input->GetButtonDown(KeyType::A) || input->GetButtonDown(KeyType::Left)))
		ShowFishingTab(false);
	else if (_fishing && !_selling && (input->GetButtonDown(KeyType::D) || input->GetButtonDown(KeyType::Right)))
		ShowFishingTab(true);
	else if (input->GetButtonDown(KeyType::W) || input->GetButtonDown(KeyType::Up))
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
		constexpr auto tan = RGB(239, 202, 147);
		label(338, 18, L"←→ 전환", 13, MUTED_INK, false, TA_CENTER);
		auto tab = [&](RECT rect, const wchar_t* text, bool active)
		{
			band(rect, active ? JADE : tan, false);
			label((rect.left + rect.right) / 2, rect.top + 2, text, 15, active ? paper : MUTED_INK, true, TA_CENTER);
		};
		tab(SUPPLIES_TAB, L"용품 구매", !_selling);
		tab(SALES_TAB, L"물고기 판매", _selling);
		label(40, 87, _selling ? L"어종" : L"상품", 13, MUTED_INK);
		label(_selling ? 218 : 286, 87, _selling ? L"총 마릿수" : L"보유량", 13, MUTED_INK, true, TA_RIGHT);
		if (_selling) label(299, 87, L"다 자람", 13, MUTED_INK, true, TA_RIGHT);
		label(391, 87, _selling ? L"한 마리 가격" : L"구매가", 13, MUTED_INK, true, TA_RIGHT);
	}

	for (int row = 0; row < VisibleRows() && _firstRow + row < count; ++row)
	{
		const int index = _firstRow + row;
		const ShopItem& item = _items[index];
		const RECT rect = ItemRect(row);
		if (_fishing)
		{
			const bool selected = index == _selectedIdx;
			const auto stock = InBag(player, item.itemType);
			const int center = (rect.top + rect.bottom) / 2;
			if (selected)
				band(rect, RGB(255, 213, 123), true);
			DrawItemIcon(hdc, item.itemType, left + 34, top + center - (_selling ? 14 : 16));
			const auto color = selected || !_selling || stock.total ? INK : MUTED_INK;
			const auto name = Fishing::IsBait(item.itemType) ?
				std::format(L"{}  ×{}", item.name, Fishing::Bundle(item.itemType)) : item.name;
			label(74, center - 11, name, 16, color, selected || !_selling || stock.total);
			const int qtySize = stock.total >= 1000000 ? 12 : 15;
			const auto stockText = item.itemType == Protocol::ITEM_TYPE_ROD && stock.total ?
				L"보유 중" : std::to_wstring(stock.total);
			label(_selling ? 218 : 286, center - 10, stockText, qtySize, stock.total ? JADE : color, true, TA_RIGHT);
			if (_selling)
				label(299, center - 10, std::to_wstring(stock.mature), qtySize,
					stock.mature ? VERMILION : MUTED_INK, stock.mature > 0, TA_RIGHT);
			const int price = _selling ? Fishing::SalePrice(item.itemType, stock.mature > 0) : item.price;
			label(391, center - 11, std::format(L"{}원", price), 16, stock.mature ? VERMILION : color, true, TA_RIGHT);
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

	const bool haveRod = _fishing && _items[_selectedIdx].itemType == Protocol::ITEM_TYPE_ROD &&
		InBag(player, Protocol::ITEM_TYPE_ROD).total;
	const bool enabled = CanTrade();
	const int messageY = _fishing ? 266 : 273;
	if (_waitingTrade)
		label(SHOP_WIDTH / 2, messageY, L"거래 확인 중…", 15, MUTED_INK, true, TA_CENTER);
	else if (!_resultMsg.empty())
		label(SHOP_WIDTH / 2, messageY, _resultMsg, 15, _resultColor, true, TA_CENTER);
	else if (_fishing)
	{
		const auto& item = _items[_selectedIdx];
		wstring hint = haveRod ? L"낚싯대를 이미 가지고 있어요." : item.desc;
		if (_selling)
		{
			if (!enabled)
				hint = L"가방에 이 물고기가 없어요.";
			else if (InBag(player, item.itemType).mature)
				hint = L"다 자란 물고기부터 두 배 가격에 팔아요.";
			else
				hint = std::format(L"어항에서 다 키우면 {}원에 팔 수 있어요.", Fishing::SalePrice(item.itemType, true));
		}
		label(SHOP_WIDTH / 2, messageY, hint, 14, JADE, true, TA_CENTER);
	}
	else
		label(SHOP_WIDTH / 2, 273, L"W/S 또는 ↑↓ 선택     Space 구매     Esc 닫기", 14, MUTED_INK, false, TA_CENTER);
	if (_fishing)
	{
		const bool shortFunds = !_selling && player && !haveRod && player->info.money() < _items[_selectedIdx].price;
		label(SHOP_WIDTH / 2, 286, shortFunds ? L"소지금이 부족해요." :
			_selling ? L"↑↓ 선택     Space 한 마리 판매     Esc 닫기" : L"↑↓ 선택     Space 구매     Esc 닫기",
			13, shortFunds ? VERMILION : MUTED_INK, false, TA_CENTER);
	}

	DrawSprite(hdc, L"ShopCoin", left + 30, top + 321);
	label(60, 320, _fishing ? L"소지금" : L"보유 골드", 17, INK);
	const auto money = std::to_wstring(player ? player->info.money() : 0);
	label(208, 318, _fishing ? money + L"원" : money, 19, INK, true, TA_RIGHT);

	const bool down = _pressed == Control::Trade;
	const wchar_t* key = !enabled ? L"ShopBuyDisabled" : down ? L"ShopBuyPressed" : L"ShopBuy";
	DrawSprite(hdc, key, left + TRADE_RECT.left, top + TRADE_RECT.top);
	const int y = TRADE_RECT.top + (down ? 1 : 0);
	label(TRADE_RECT.left + 40, y + 7, _selling ? L"판매" : haveRod ? L"보유" : L"구매", 20, RGB(255, 244, 222), true, TA_CENTER);
	label(TRADE_RECT.left + 104, y + 11, L"Space", 13, INK, true, TA_CENTER);
}
