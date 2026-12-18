#include "pch.h"
#include "Player.h"

Player::Player()
{

}

Player::~Player()
{

}

namespace
{
	// 상점 판매 가격 (서버가 기준). 0 이하면 판매하지 않는 아이템
	int32 GetItemPrice(Protocol::ITEM_TYPE itemType)
	{
		switch (itemType)
		{
		case Protocol::ITEM_TYPE_HP_POTION:	return 50;
		case Protocol::ITEM_TYPE_MP_POTION:	return 50;
		default:							return 0;
		}
	}
}

bool Player::TryBuy(Protocol::ITEM_TYPE itemType)
{
	const int32 price = GetItemPrice(itemType);
	if (price <= 0 || info.money() < price)
		return false;

	Protocol::InventoryItem* stack = nullptr;
	for (auto& item : _inventory)
	{
		if (item.item_type() == itemType)
		{
			stack = &item;
			break;
		}
	}

	if (!stack)
	{
		constexpr int capacity = 8 * 8;
		if (_inventory.size() >= capacity)
			return false;

		stack = _inventory.Add();
		stack->set_item_type(itemType);
	}

	stack->set_count(stack->count() + 1);
	info.set_money(info.money() - price);
	return true;
}
