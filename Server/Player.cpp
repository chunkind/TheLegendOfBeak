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

	// Items that can be used with right click.
	bool IsUsableItem(Protocol::ITEM_TYPE itemType)
	{
		return itemType == Protocol::ITEM_TYPE_HP_POTION
			|| itemType == Protocol::ITEM_TYPE_MP_POTION;
	}

	// Cooldown per item type in ms. Keep in sync with Inven.cpp on the client.
	constexpr uint64 USE_ITEM_COOLDOWN_MS = 1000;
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

bool Player::TryUseItem(uint32 slotIndex, Protocol::ITEM_TYPE& outItemType)
{
	if (slotIndex >= static_cast<uint32>(_inventory.size()))
		return false;

	Protocol::InventoryItem& slot = *_inventory.Mutable(static_cast<int>(slotIndex));
	if (slot.count() == 0 || !IsUsableItem(slot.item_type()))
		return false;

	const uint64 now = ::GetTickCount64();
	uint64& readyTick = _useItemReadyTick[slot.item_type()];
	if (now < readyTick)
		return false;
	readyTick = now + USE_ITEM_COOLDOWN_MS;

	outItemType = slot.item_type();
	slot.set_count(slot.count() - 1);
	if (slot.count() == 0)
		_inventory.DeleteSubrange(static_cast<int>(slotIndex), 1);

	return true;
}
