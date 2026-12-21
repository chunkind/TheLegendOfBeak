#pragma once

#include "UI.h"

struct ShopItem
{
	Protocol::ITEM_TYPE itemType = Protocol::ITEM_TYPE_NONE;
	wstring name;
	int32 price = 0;
	wstring desc;
};

class ShopUI : public UI
{
	using Super = UI;
public:
	ShopUI();
	virtual ~ShopUI() override;

	virtual void Tick() override;
	virtual void Render(HDC hdc) override;

	void Open(const wstring& title, const vector<ShopItem>& items);
	void OpenFishing();
	void Close();
	bool IsOpen() { return IsVisible(); }

	// 서버의 거래 결과(S_Buy) 반영
	void OnBuyResult(bool success, Protocol::ITEM_TYPE itemType, int32 salePrice);

private:
	const ShopItem* FindItem(Protocol::ITEM_TYPE itemType);
	void ShowFishingTab(bool selling);
	void Select(int index);
	void TradeSelected();
	bool CanTrade() const;
	int VisibleRows() const;
	RECT ItemRect(int row) const;

private:
	bool _fishing = false;
	bool _selling = false;
	wstring _resultMsg;
	COLORREF _resultColor = RGB(255, 255, 255);
	bool _waitingTrade = false;			// 응답 대기 중 중복 요청 방지

	wstring _title;
	vector<ShopItem> _items;
	int32 _selectedIdx = 0;
	int32 _firstRow = 0;
	enum class Control { None, Close, Trade };
	Control _pressed = Control::None;
	bool _inventoryWasVisible = false;
	Vec2 _inventoryPos = {};

	// 상점을 연 Space 입력이 같은 프레임에 상점 입력으로 처리되지 않도록 한 프레임 무시
	bool _skipInputOnce = false;
};
