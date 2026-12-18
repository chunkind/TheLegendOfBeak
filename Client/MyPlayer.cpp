#include "pch.h"
#include "MyPlayer.h"
#include "InputMgr.h"
#include "TimeMgr.h"
#include "ResMgr.h"
#include "Flipbook.h"
#include "CameraComponent.h"
#include "SceneMgr.h"
#include "GameScene.h"
#include "Arrow.h"
#include "HitEffect.h"
#include "EventTrigger.h"
#include "Texture.h"

MyPlayer::MyPlayer()
{
	CameraComponent* camera = new CameraComponent();
	AddComponent(camera);
}

MyPlayer::~MyPlayer()
{

}

void MyPlayer::BeginPlay()
{
	Super::BeginPlay();

}

void MyPlayer::Tick()
{
	Super::Tick();

	// The punch was interrupted (event, death...) before it landed.
	if (info.state() != SKILL)
		_punchPending = false;

	if (info.state() == Protocol::OBJECT_STATE_TYPE_DEAD || info.hp() <= 0) {
		SendBufferRef send = ClientPacketHandler::Make_C_RemoveObject();
		GET(NetMgr)->RegisterPacket(send);
	}
}

void MyPlayer::Render(HDC hdc)
{
	//Super::Render(hdc);

	if (_flipbook == nullptr)
		return;

	const FlipbookInfo& info = _flipbook->GetInfo();
	Vec2 cameraPos = GET(SceneMgr)->GetCameraPos();

	BLENDFUNCTION bf = {};                    // 전부 0으로 초기화
	bf.BlendOp = AC_SRC_OVER;                 // 합성 방식: 원본을 대상 위에 올린다 (이 값만 허용됨)
	bf.BlendFlags = 0;                        // 예약된 값, 항상 0
	bf.SourceConstantAlpha = 255;          // 이미지 전체에 곱하는 투명도 (0~255)
	bf.AlphaFormat = AC_SRC_ALPHA;            // 이미지 자체의 픽셀별 알파 채널을 사용한다

	::SetStretchBltMode(hdc, COLORONCOLOR);	  // 이미지를 축소하거나 확대해서 그릴 때 픽셀을 어떻게 처리할지 정하는 설정입니다. COLORONCOLOR는 그 방식 중 하나입니다.

	::AlphaBlend(hdc,
		(int32)_pos.x - info.size.x / 2 - ((int32)cameraPos.x - GWinSizeX / 2),
		(int32)_pos.y - info.size.y + GPixcelHeight / 2 - ((int32)cameraPos.y - GWinSizeY / 2),
		info.size.x,
		info.size.y,
		info.texture->GetDC(),
		(info.start + _idx) * info.size.x,
		info.line * info.size.y,
		info.size.x,
		info.size.y,
		bf);
}

void MyPlayer::TickInput()
{
	GameScene* scene = dynamic_cast<GameScene*>(GET(SceneMgr)->GetCurrentScene());
	if (scene == nullptr)
	{
		_keyPressed = false;
		return;
	}

	_keyPressed = true;

	if (GET(InputMgr)->GetButton(KeyType::W))
	{
		SetDir(DIR_UP);
	}
	else if (GET(InputMgr)->GetButton(KeyType::S))
	{
		SetDir(DIR_DOWN);
	}
	else if (GET(InputMgr)->GetButton(KeyType::A))
	{
		SetDir(DIR_LEFT);
	}
	else if (GET(InputMgr)->GetButton(KeyType::D))
	{
		SetDir(DIR_RIGHT);
	}
	else
	{
		_keyPressed = false;
	}

	if (GET(InputMgr)->GetButtonDown(KeyType::KEY_1))
	{
		SetWeaponType(WeaponType::OBJECT_WEAPON_TYPE_SWORD);
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_ObjectWeaponChange(info.objectid(), WeaponType::OBJECT_WEAPON_TYPE_SWORD));
	}
	else if (GET(InputMgr)->GetButtonDown(KeyType::KEY_2))
	{
		SetWeaponType(WeaponType::OBJECT_WEAPON_TYPE_BOW);
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_ObjectWeaponChange(info.objectid(), WeaponType::OBJECT_WEAPON_TYPE_BOW));
	}

	// 디버그 모드
	if (GET(InputMgr)->GetButtonUp(KeyType::P)) {
		scene->ToggleDebugger();
	}

	if (GET(InputMgr)->GetButtonDown(KeyType::I))
	{
		Scene* scene = GET(SceneMgr)->GetCurrentScene();
		UI* ui = scene->GetUIByName("Inven");
		if (ui != nullptr) {
			bool isVisible = ui->IsVisible();
			if (isVisible)
				ui->SetVisible(false);
			else
				ui->SetVisible(true);
		}
		
	}

	if (GET(InputMgr)->GetButtonDown(KeyType::SpaceBar))
	{
		// 이벤트인지 확인
		EventTrigger* event = scene->GetEventAt(GetCellPos());
		if (event != nullptr) {
			// 이벤트
			vector<Actor*> events = scene->_actors[LAYER_EVENT];
			for (int i = 0; i < events.size(); i++)
			{
				EventTrigger* event = static_cast<EventTrigger*>(events[i]);
				Vec2 pos = event->GetPos();
				int posCellPosX = pos.x / 32;
				int posCellPosY = pos.y / 32;
				Vec2Int myPos = GetCellPos();
				if (posCellPosX == myPos.x && posCellPosY == myPos.y) {
					event->StartEvent();
					this->SetState(EVENT);
					event->SetOpener(this);
				}
			}
			return;
		}

		if (_weaponType == WeaponType::OBJECT_WEAPON_TYPE_SWORD)
		{
			// The hit is sent from TickSkill when the punch animation reaches its impact frame.
			SetState(SKILL);
			_punchPending = true;
		}
		else if (_weaponType == WeaponType::OBJECT_WEAPON_TYPE_BOW)
		{
			Creature* target = scene->GetCreatureAt(GetLineCellPos());
			SetState(SKILL);
			GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Attack_Arrow(target));
		}
		
	}
}

bool MyPlayer::TryMove()
{
	TickInput();
	if (info.state() != IDLE && info.state() != MOVE)
		return false;

	if (!_keyPressed || _stat.speed <= 0.f)
	{
		SetState(IDLE);
		return false;
	}

	const Vec2Int nextPos = GetFrontCellPos();
	if (CanGo(nextPos))
	{
		SetCellPos(nextPos);
		SetState(MOVE);
	}
	else
	{
		SetState(IDLE);
	}

	if (_dirtyFlag)
	{
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Move());
		_dirtyFlag = false;
	}

	return info.state() == MOVE;
}

void MyPlayer::TickIdle()
{
	TryMove();
}

void MyPlayer::TickSkill()
{
	// Frame 3 of the punch sheet is where the fist lands (hit flash).
	constexpr int32 PUNCH_IMPACT_FRAME = 3;

	if (_punchPending && _idx >= PUNCH_IMPACT_FRAME)
	{
		_punchPending = false;

		// Look at the front cell now, so the target is whoever stands there when the fist lands.
		if (GameScene* scene = GET(SceneMgr)->GetGameScene())
		{
			const Vec2Int frontPos = GetFrontCellPos();
			if (scene->GetCreatureAt(frontPos))
			{
				// Golden punch effect at the hit cell (the monster's own hit effect stays red).
				if (HitEffect* effect = scene->SpawnObject<HitEffect>(frontPos))
					effect->SetPunchStyle();

				if (GameObject* target = scene->GetGameObjectAt(frontPos))
					GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Attack(target));
			}
		}
	}

	Super::TickSkill();
}

void MyPlayer::TickEvent()
{
	Super::TickEvent();
}

void MyPlayer::TickDead()
{
	Super::TickDead();
}
