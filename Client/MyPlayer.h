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

private:
	void TickInput();
	virtual bool TryMove() override;

	virtual void TickIdle() override;
	virtual void TickSkill() override;
	virtual void TickEvent() override;
	virtual void TickDead() override;

private:
	bool _keyPressed = false;
};
