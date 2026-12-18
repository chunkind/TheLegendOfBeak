#pragma once
#include "Player.h"

class MyPlayer : public Player
{
	using Super = Player;
public:
	MyPlayer();
	virtual ~MyPlayer() override;

	virtual void BeginPlay() override;
	virtual void Tick() override;
	virtual void Render(HDC hdc) override;

	using Inventory = google::protobuf::RepeatedPtrField<Protocol::InventoryItem>;
	const Inventory& GetInventory() const { return _inventory; }
	void SetInventory(const Inventory& items) { _inventory = items; }

private:
	void TickInput();
	virtual bool TryMove() override;

	virtual void TickIdle() override;
	virtual void TickSkill() override;
	virtual void TickEvent() override;
	virtual void TickDead() override;

private:
	Inventory _inventory;
	bool _keyPressed = false;

	// A punch was started and the hit has not been sent yet. It is sent on the impact frame.
	bool _punchPending = false;
};
