#include "pch.h"
#include "Monster.h"
#include "TimeMgr.h"
#include "ResMgr.h"
#include "Flipbook.h"
#include "SceneMgr.h"
#include "GameScene.h"
#include "Player.h"
#include "HitEffect.h"

Monster::Monster()
{
	for (int32 row = 0; row < 4; ++row)
	{
		const wstring suffix = std::to_wstring(row);
		_idle[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_idle_" + suffix);
		_move[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_move_" + suffix);
		_peck[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_peck_" + suffix);
		_hurt[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_hurt_" + suffix);
		_death[row] = GET(ResMgr)->GetFlipbook(L"FB_chicken_death_" + suffix);
	}
}

void Monster::Tick()
{
	Super::Tick();

	if (info.state() == DEAD && IsAnimationEnded())
	{
		if (GameScene* scene = GET(SceneMgr)->GetGameScene())
			scene->RemoveActor(this);
		return;
	}

	// A hit temporarily overrides the pose, not the server's movement or skill clock.
	if (_hurting && IsAnimationEnded())
	{
		_hurting = false;
		UpdateAnimation();
		if (info.state() == SKILL)
			SetClipTime(_peckTime);
	}
}

void Monster::RenderOverlay(HDC hdc)
{
	if (info.state() == DEAD || info.maxhp() <= 0)
		return;

	Vec2 cameraPos = GET(SceneMgr)->GetCameraPos();
	string name = info.name();
	float hp = info.hp();
	float maxHp = info.maxhp();
	float hpRt = (hp / maxHp) * 100;
	Utils::DrawTextW(hdc
		, Vec2(static_cast<float>(_pos.x - 35 - ((int32)cameraPos.x - GWinSizeX / 2)), static_cast<float>(_pos.y - 90 - ((int32)cameraPos.y - GWinSizeY / 2)))
		, CoreUtil::TrnWstr(name));
	Utils::DrawRectColored(hdc
		, Vec2(static_cast<float>(_pos.x - ((int32)cameraPos.x - GWinSizeX / 2)), static_cast<float>(_pos.y - 60 - ((int32)cameraPos.y - GWinSizeY / 2)))
		, hpRt
		, 13
		, RGB(255, 0, 0), false);
}

void Monster::TickMove()
{
	Vec2 delta = _destPos - _pos;
	const float remaining = delta.Length();
	const float travel = 50.f * DT;
	if (remaining <= travel)
	{
		_pos = _destPos;
		SetState(IDLE);
		return;
	}

	_pos += delta * (travel / remaining);
}

void Monster::StartPeck()
{
	// The server can send consecutive SKILL updates without an intervening IDLE.
	_peckTime = 0.f;
	SetState(SKILL);
	if (!_hurting)
		Reset();
}

void Monster::PlayHurt()
{
	if (info.state() == DEAD)
		return;

	_hurting = true;
	UpdateAnimation();
	Reset();
}

void Monster::TickSkill()
{
	const FlipbookInfo& peck = _peck[info.dir()]->GetInfo();
	const float impact = peck.frameEnds[3]; // Start of the fifth frame
	const float previous = _peckTime;
	_peckTime += DT;
	if (previous < impact && _peckTime >= impact)
	{
		GameScene* scene = GET(SceneMgr)->GetGameScene();
		if (scene)
		{
			const Vec2Int cell = GetFrontCellPos();
			if (Player* target = dynamic_cast<Player*>(scene->GetCreatureAt(cell)))
			{
				scene->SpawnObject<HitEffect>(cell);
				target->OnDamaged(this);
			}
		}
	}

	if (_peckTime >= peck.duration)
	{
		_peckTime = 0.f;
		SetState(IDLE);
	}
}

void Monster::UpdateAnimation()
{
	const Dir dir = info.dir();
	if (info.state() == DEAD)
	{
		_hurting = false;
		SetFlipbook(_death[dir]);
	}
	else if (_hurting)
		SetFlipbook(_hurt[dir]);
	else if (info.state() == SKILL)
		SetFlipbook(_peck[dir]);
	else if (info.state() == MOVE)
		SetFlipbook(_move[dir]);
	else
		SetFlipbook(_idle[dir]);
}
