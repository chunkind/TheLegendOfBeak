#pragma once
#include "GameObject.h"

class Monster : public GameObject
{
	using Super = GameObject;

public:
	Monster();
	virtual ~Monster() override;

	virtual void Update();
	void Stagger(uint64 durationMs);

private:
	virtual void UpdateIdle();
	virtual void UpdateMove();
	virtual void UpdateSkill();

private:
	uint64 _staggerUntil = 0;
	uint64 _waitUntil = 0;
	uint64 _impactAt = 0;
	weak_ptr<Player> _target;
};

