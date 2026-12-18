#include "pch.h"
#include "Player.h"
#include "InputMgr.h"
#include "TimeMgr.h"
#include "ResMgr.h"
#include "Flipbook.h"
#include "CameraComponent.h"
#include "SceneMgr.h"
#include "GameScene.h"
#include "Arrow.h"
#include "HitEffect.h"

Player::Player()
{
	_stat.speed = 200.f;

	_flipbookIdle[DIR_UP] = GET(ResMgr)->GetFlipbook(L"FB_IdleUp");
	_flipbookIdle[DIR_DOWN] = GET(ResMgr)->GetFlipbook(L"FB_IdleDown");
	_flipbookIdle[DIR_LEFT] = GET(ResMgr)->GetFlipbook(L"FB_IdleLeft");
	_flipbookIdle[DIR_RIGHT] = GET(ResMgr)->GetFlipbook(L"FB_IdleRight");

	_flipbookMove[DIR_UP] = GET(ResMgr)->GetFlipbook(L"FB_MoveUp");
	_flipbookMove[DIR_DOWN] = GET(ResMgr)->GetFlipbook(L"FB_MoveDown");
	_flipbookMove[DIR_LEFT] = GET(ResMgr)->GetFlipbook(L"FB_MoveLeft");
	_flipbookMove[DIR_RIGHT] = GET(ResMgr)->GetFlipbook(L"FB_MoveRight");

	_flipbookAttack[DIR_UP] = GET(ResMgr)->GetFlipbook(L"FB_AttackUp");
	_flipbookAttack[DIR_DOWN] = GET(ResMgr)->GetFlipbook(L"FB_AttackDown");
	_flipbookAttack[DIR_LEFT] = GET(ResMgr)->GetFlipbook(L"FB_AttackLeft");
	_flipbookAttack[DIR_RIGHT] = GET(ResMgr)->GetFlipbook(L"FB_AttackRight");

	_flipbookBow[DIR_UP] = GET(ResMgr)->GetFlipbook(L"FB_BowUp");
	_flipbookBow[DIR_DOWN] = GET(ResMgr)->GetFlipbook(L"FB_BowDown");
	_flipbookBow[DIR_LEFT] = GET(ResMgr)->GetFlipbook(L"FB_BowLeft");
	_flipbookBow[DIR_RIGHT] = GET(ResMgr)->GetFlipbook(L"FB_BowRight");

	_flipbookStaff[DIR_UP] = GET(ResMgr)->GetFlipbook(L"FB_StaffUp");
	_flipbookStaff[DIR_DOWN] = GET(ResMgr)->GetFlipbook(L"FB_StaffDown");
	_flipbookStaff[DIR_LEFT] = GET(ResMgr)->GetFlipbook(L"FB_StaffLeft");
	_flipbookStaff[DIR_RIGHT] = GET(ResMgr)->GetFlipbook(L"FB_StaffRight");
}

Player::~Player()
{

}

void Player::BeginPlay()
{
	Super::BeginPlay();

	SetState(MOVE);
	SetState(IDLE);
}

void Player::Tick()
{
	Super::Tick();
}

void Player::Render(HDC hdc)
{
	Super::Render(hdc);

}

void Player::TickIdle()
{

}

void Player::TickMove()
{
	// 한 틱에 최대 한 칸만 이동하고, 경계에서 남은 거리는 다음 칸에 사용한다.
	float travel = (std::min)(_stat.speed * DT, static_cast<float>(GPixcelWidth));
	while (travel > 0.f)
	{
		Vec2 delta = _destPos - _pos;
		const float remaining = delta.Length();
		if (remaining == 0.f || remaining > GPixcelWidth)
		{
			// 새 목적지가 없거나 위치 보정이 필요한 경우 걷기를 종료한다.
			_pos = _destPos;
			SetState(IDLE);
			return;
		}

		const Vec2 previous = _pos;
		if (travel < remaining)
			_pos += delta * (travel / remaining);
		else
			_pos = _destPos;

		_walkDistance += (_pos - previous).Length();
		if ((_destPos - _pos).LengthSquared() > 0.f)
			return;

		travel -= remaining;
		if (!TryMove())
			return;
	}
}

bool Player::TryMove()
{
	// 다른 플레이어는 다음 틱까지 서버에서 새 목적지를 받으면 걷기를 이어간다.
	return false;
}

void Player::TickAnimation()
{
	if (info.state() != MOVE)
	{
		_walkDistance = 0.f;
		Super::TickAnimation();
		return;
	}

	// 세 칸을 걸으면 양발이 한 주기를 완성한다.
	constexpr float cycleDistance = 3.f * GPixcelWidth;
	_walkDistance = std::fmod(_walkDistance, cycleDistance);
	const FlipbookInfo& walk = _flipbook->GetInfo();
	const int32 frameCount = walk.end - walk.start + 1;
	_idx = static_cast<int32>(_walkDistance * frameCount / cycleDistance);
}

void Player::TickSkill()
{
	if (_flipbook == nullptr)
		return;

	if (IsAnimationEnded())
	{
		GameScene* scene = dynamic_cast<GameScene*>(GET(SceneMgr)->GetCurrentScene());
		if (scene == nullptr)
			return;

		if (_weaponType == WeaponType::OBJECT_WEAPON_TYPE_SWORD)
		{
			/*scene->SpawnObject<HitEffect>(GetFrontCellPos());
				creature->OnDamaged(this);*/
		}
		else if (_weaponType == WeaponType::OBJECT_WEAPON_TYPE_BOW)
		{
			/*Arrow* arrow = scene->SpawnObject<Arrow>(GetCellPos());
			arrow->SetDir(info.dir());*/
		}

		SetState(IDLE);
	}
}

void Player::UpdateAnimation()
{
	switch (info.state())
	{
	case IDLE:
		SetFlipbook(_flipbookIdle[info.dir()]);
		break;
	case MOVE:
		SetFlipbook(_flipbookMove[info.dir()]);
		break;
	case SKILL:
		if (_weaponType == WeaponType::OBJECT_WEAPON_TYPE_SWORD)
			SetFlipbook(_flipbookAttack[info.dir()]);
		else if (_weaponType == WeaponType::OBJECT_WEAPON_TYPE_BOW)
			SetFlipbook(_flipbookBow[info.dir()]);
		break;
	}
}