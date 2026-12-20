#include "pch.h"
#include "Arrow.h"
#include "TimeMgr.h"
#include "ResMgr.h"
#include "SceneMgr.h"
#include "GameScene.h"
#include "Player.h"
#include "HitEffect.h"
#include "TilemapActor.h"
#include "FlipbookActor.h"
#include "Flipbook.h"
#include "Texture.h"

Arrow::Arrow()
{
	_flipbookMove[DIR_UP] = GET(ResMgr)->GetFlipbook(L"FB_ArrowUp");
	_flipbookMove[DIR_DOWN] = GET(ResMgr)->GetFlipbook(L"FB_ArrowDown");
	_flipbookMove[DIR_LEFT] = GET(ResMgr)->GetFlipbook(L"FB_ArrowLeft");
	_flipbookMove[DIR_RIGHT] = GET(ResMgr)->GetFlipbook(L"FB_ArrowRight");

}

Arrow::~Arrow()
{

}

void Arrow::Launch(GameScene& scene, Player& shooter)
{
	auto* arrow = scene.SpawnObject<Arrow>(shooter.GetCellPos());
	arrow->_shooterId = shooter.info.objectid();
	arrow->SetDir(shooter.info.dir());
}

void Arrow::ShowSkillShot(GameScene& scene, Player& shooter, Dir dir, int range)
{
	auto* arrow = scene.SpawnObject<Arrow>(shooter.GetCellPos());
	arrow->_shooterId = shooter.info.objectid();
	arrow->_visualCells = range;
	arrow->SetDir(dir);
}

void Arrow::BeginPlay()
{
	Super::BeginPlay();
	UpdateAnimation();
}

void Arrow::Tick()
{
	Super::Tick();

}

void Arrow::Render(HDC hdc)
{
	//Super::Render(hdc);

	if (_flipbook == nullptr)
		return;

	const FlipbookInfo& info = _flipbook->GetInfo();
	Vec2 cameraPos = GET(SceneMgr)->GetCameraPos();

	::TransparentBlt(hdc,
		(int32)_pos.x - info.size.x / 2 - ((int32)cameraPos.x - GWinSizeX / 2),
		(int32)_pos.y - info.size.y  - ((int32)cameraPos.y - GWinSizeY / 2),
		info.size.x,
		info.size.y,
		info.texture->GetDC(),
		(info.start + _idx) * info.size.x,
		info.line * info.size.y,
		info.size.x,
		info.size.y,
		info.texture->GetTransparent());
}

void Arrow::TickIdle()
{
	GameScene* scene = dynamic_cast<GameScene*>(GET(SceneMgr)->GetCurrentScene());
	if (scene == nullptr)
		return;

	if (_visualCells == 0)
	{
		scene->RemoveActor(this);
		return;
	}
	if (_visualCells > 0) --_visualCells;
	const Vec2Int nextPos = GetFrontCellPos();
	if (CanGo(nextPos))
	{
		SetCellPos(nextPos);
		SetState(MOVE);
		return;
	}

	// Resolve the first occupied cell at impact. Every client animates the shot,
	// but only the shooter may request damage, even after changing weapons.
	Creature* creature = scene->GetCreatureAt(nextPos);
	if (creature && creature->info.hp() > 0 && creature->info.objectid() != _shooterId)
	{
		const uint64 localId = GET(SceneMgr)->GetMyPlayerId();
		// The local victim gets the flash from the confirmed S_Attack.
		if (creature->info.objectid() != localId)
			scene->SpawnObject<HitEffect>(nextPos)->SetPunchStyle();
		if (_visualCells < 0 && _shooterId != 0 && _shooterId == localId)
			GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Attack(creature));
	}
	scene->RemoveActor(this);
}

void Arrow::TickMove()
{
	// Never overshoot a cell, even when a frame takes longer than a step.
	Vec2 delta = _destPos - _pos;
	const float distance = delta.Length();
	const float travel = 600.f * DT;
	if (distance <= travel || distance < 5.f)
	{
		_pos = _destPos;
		SetState(IDLE);
		return;
	}

	_pos += delta * (travel / distance);
}

void Arrow::UpdateAnimation()
{
	SetFlipbook(_flipbookMove[info.dir()]);
}
