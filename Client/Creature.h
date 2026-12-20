#pragma once

#include "GameObject.h"
#include "../Common/PlayerStats.h"

class Flipbook;
class Collider;
class BoxCollider;

struct Stat
{
	int32 hp = 100;
	int32 mp = PlayerStats::Base.maxMp;
	int32 maxHp = 100;
	int32 maxMp = PlayerStats::Base.maxMp;
	int32 attack = 10;
	int32 defence = 0;
	float speed = 0;
};

class Creature : public GameObject
{
	using Super = GameObject;
public:
	Creature();
	virtual ~Creature() override;

	virtual void BeginPlay() override;
	virtual void Tick() override;
	virtual void Render(HDC hdc);

	virtual void TickIdle() override {}
	virtual void TickMove() override {}
	virtual void TickSkill() override {}
	virtual void TickDead() override {}
	virtual void TickEvent() override {}
	virtual void UpdateAnimation() override {}

	virtual void OnDamaged(Creature* attacker);

	void RecoverHp(int32 amount)
	{
		if (amount <= 0 || info.hp() <= 0 || info.state() == DEAD || info.hp() >= info.maxhp())
			return;

		info.set_hp(info.hp() + (std::min)(amount, info.maxhp() - info.hp()));
		_stat.hp = info.hp();
	}

	bool IsDead() { return _stat.hp <= 0; }

	void SetStat(Stat stat) { _stat = stat; }
	Stat& GetStat() { return _stat; }

protected:
	Stat _stat;
};

