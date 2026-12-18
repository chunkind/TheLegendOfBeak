#pragma once
#include "GameObject.h"

class Player : public GameObject
{
public:
	Player();
	virtual ~Player();

public:
	bool TryBuy(Protocol::ITEM_TYPE itemType);
	const auto& GetInventory() const { return _inventory; }

	GameSessionRef session;

private:
	google::protobuf::RepeatedPtrField<Protocol::InventoryItem> _inventory;
};

