#include "pch.h"
#include "Monster.h"
#include "GameRoom.h"
#include "Player.h"

Monster::Monster()
{
	info.set_name("MonsterName");
	info.set_hp(50);
	info.set_maxhp(50);
	info.set_attack(10); // Match the damage previously applied by the client.
	info.set_defence(0);
}

Monster::~Monster()
{

}

void Monster::Update()
{
	//Super::Update();

	switch (info.state())
	{
	case IDLE:
		UpdateIdle();
		break;
	case MOVE:
		UpdateMove();
		break;
	case SKILL:
		UpdateSkill();
		break;
	}
}

void Monster::UpdateIdle()
{
	auto currentRoom = room.lock();
	if (!currentRoom)
		return;

	PlayerRef target = _target.lock();
	if (!target || target->room.lock() != currentRoom)
	{
		target = currentRoom->FindClosestPlayer(GetCellPos());
		_target = target;
	}
	if (target)
	{
		Vec2Int dir = target->GetCellPos() - GetCellPos();
		int32 dist = abs(dir.x) + abs(dir.y);
		if (dist == 1)
		{
			SetDir(GetLookAtDir(target->GetCellPos()));
			const uint64 now = GetTickCount64();
			_impactAt = now + 500; // Start of peck frame 5 (100 + 130 + 210 + 60 ms).
			_waitUntil = now + 1000;
			SetState(SKILL, true);
		}
		else if (dist >= 10)
		{
			_target.reset();
		}
		else
		{
			vector<Vec2Int> path;
			if (currentRoom->FindPath(GetCellPos(), target->GetCellPos(), OUT path))
			{
				if (path.size() > 1)
				{
					Vec2Int nextPos = path[1];
					if (currentRoom->CanGo(nextPos))
					{
						SetDir(GetLookAtDir(nextPos));
						SetCellPos(nextPos);
						_waitUntil = GetTickCount64() + 1000;
						SetState(MOVE, true);
					}
				}
				else
					SetCellPos(path[0]);
			}
		}
	}
}

void Monster::UpdateMove()
{
	uint64 now = GetTickCount64();

	if (_waitUntil > now)
		return;

	SetState(IDLE);
}

void Monster::UpdateSkill()
{
	const uint64 now = GetTickCount64();
	if (_impactAt && now >= _impactAt)
	{
		_impactAt = 0;
		if (auto currentRoom = room.lock())
			currentRoom->ResolveAttack(*this, currentRoom->GetGameObjectAt(GetFrontCellPos()));
	}

	if (_waitUntil > now)
		return;

	SetState(IDLE);
}
