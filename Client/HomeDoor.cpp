#include "pch.h"
#include "HomeDoor.h"
#include "../Common/VillageMap.h"
#include "GameScene.h"
#include "Player.h"
#include "ResMgr.h"
#include "SceneMgr.h"
#include "TimeMgr.h"
#include <algorithm>

HomeDoor::HomeDoor(Kind kind, Vec2 anchor) : _kind(kind)
{
	const bool inside = kind == Kind::Inside;
	const int width = inside ? 128 : IsGate() ? 96 : 64;
	const int height = inside || IsGate() ? 64 : 96;
	const wstring sheet = inside ? L"hero_door_inner" : IsGate() ? L"hero_gate" :
		kind == Kind::RoofOutside ? L"roof_door_outer" : L"hero_door_outer";
	auto* res = GET(ResMgr);
	auto* texture = res->LoadTexture(sheet, VillageMap::Art::Door(sheet));
	for (int i = 0; i <= Last; ++i)
		_frames[i] = res->CreateSprite(sheet + std::to_wstring(i), texture, i * width, 0, width, height);

	SetPos(anchor);
	SetPivot(inside ? Vec2Int{ 64, 16 } : IsGate() ? Vec2Int{ 48, 48 } : Vec2Int{ 32, 96 });
	SetLayer(inside ? LAYER_BACKGROUND : LAYER_OBJECT);
	SetAlpha(true);
	SetSprite(_frames[0]);
}

void HomeDoor::Sync(uint32 elapsedMs)
{
	_started = ::GetTickCount64() - elapsedMs;
	ShowDoor(elapsedMs);
}

void HomeDoor::ShowDoor(uint64 elapsed)
{
	using namespace VillageMap;
	int frame = Last;
	if (elapsed >= DoorEndMs)
	{
		frame = 0;
		_started = 0;
	}
	else if (elapsed < DoorOpenMs)
		frame = int(elapsed * Last / DoorOpenMs);
	else if (elapsed > DoorCloseMs)
		frame = int((DoorEndMs - elapsed) * Last / (DoorEndMs - DoorCloseMs));
	SetSprite(_frames[frame]);
}

void HomeDoor::Tick()
{
	SpriteActor::Tick();
	if (!IsGate())
	{
		if (_started)
			ShowDoor(::GetTickCount64() - _started);
		return;
	}

	// The gate is walk-through scenery. Start swinging before the player reaches
	// the wall, and keep it open until the last person has cleared the posts.
	bool nearGate = false;
	for (auto* actor : GET(SceneMgr)->GetGameScene()->_actors[LAYER_OBJECT])
	{
		const auto pos = actor->GetPos();
		if (abs(pos.x - _pos.x) <= 48.f && abs(pos.y - _pos.y) <= 57.f && dynamic_cast<Player*>(actor))
		{
			nearGate = true;
			break;
		}
	}
	_gateOpen = std::clamp(_gateOpen + DT * (nearGate ? 5.f : -3.5f), 0.f, 1.f);
	SetSprite(_frames[int(_gateOpen * Last + 0.5f)]);
}
