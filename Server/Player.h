#pragma once
#include "GameObject.h"

class Player : public GameObject
{
public:
	Player();
	virtual ~Player();

public:
	bool TryBuy(Protocol::ITEM_TYPE itemType);
	bool TryUseItem(uint32 slotIndex, Protocol::ITEM_TYPE& outItemType);
	const auto& GetInventory() const { return _inventory; }

	GameSessionRef session;

private:
	google::protobuf::RepeatedPtrField<Protocol::InventoryItem> _inventory;

	// Next time (ms, GetTickCount64) each item type can be used again.
	unordered_map<int32, uint64> _useItemReadyTick;
};

