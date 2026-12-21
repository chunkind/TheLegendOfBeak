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

MyPlayer::MyPlayer(Protocol::PlayerCharacter character) : Player(character)
{
	CameraComponent* camera = new CameraComponent();
	AddComponent(camera);
	for (int i = 1; i < Skills::Count; ++i)
		_skillRanks[i] = Skills::InitialRank(static_cast<Skills::Id>(i));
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
	// TryMove only polls input at cell boundaries. Keep a brief tap during a step.
	if (info.state() == MOVE && GET(InputMgr)->GetButtonDown(KeyType::SpaceBar))
		_queuedTalk = true;
	// Preserve a queued skill until the end of the current step, never across a modal or portal.
	if (GET(InputMgr)->IsCaptured() || !CanUseQuickSlots())
		_queuedSkill = Skills::None;
	Super::Tick();
	if (info.state() != MOVE)
	{
		_queuedTalk = false;
		_queuedSkill = Skills::None;
	}

	// The punch was interrupted (event, death...) before it landed.
	if (info.state() != SKILL)
		_punchPending = false;
}

void MyPlayer::ApplyServerPosition(Vec2Int pos)
{
	// The two school staircases share coordinates, even though the map changed.
	_stopAtLanding = _waitingForTransfer && VillageMap::IsSharedLanding(info.map_id(), pos.x, pos.y);
	_waitingForTransfer = false;
	_queuedTalk = false;
	_keyPressed = false;
	_punchPending = false;
	_queuedSkill = Skills::None;
	SetCellPos(pos, true);
	SetState(IDLE);
	_dirtyFlag = false;
	// Snap the camera before the first draw of the destination.
	Actor::Tick();
}

void MyPlayer::RecoverMp(int32 amount)
{
	if (amount <= 0 || info.hp() <= 0 || info.state() == DEAD || _stat.mp >= _stat.maxMp)
		return;

	_stat.mp += (std::min)(amount, _stat.maxMp - _stat.mp);
}

void MyPlayer::SyncSkills(const Protocol::S_SkillState& state)
{
	if (state.ranks_size() != Skills::Count || state.remaining_ms_size() != Skills::Count)
		return;
	const auto now = ::GetTickCount64();
	for (int i = 1; i < Skills::Count; ++i)
	{
		const auto id = static_cast<Skills::Id>(i);
		_skillRanks[i] = (std::min)(state.ranks(i), uint32(Skills::MaxRank(id)));
		_skillReady[i] = now + (std::min)(state.remaining_ms(i), uint32(Skills::CooldownMs(id)));
	}
	_skillPoints = (std::max)(0, state.points());
	_stat.mp = std::clamp(state.mp(), 0, _stat.maxMp);
}

int MyPlayer::CooldownMs(Skills::Id id) const
{
	const auto now = ::GetTickCount64();
	return _skillReady[id] > now ? int(_skillReady[id] - now) : 0;
}

void MyPlayer::QueueSkill(Skills::Id id)
{
	if (CanUseQuickSlots() && info.state() != SKILL && SkillRank(id) > 0 &&
		Skills::Compatible(id, info.weapon()) && _stat.mp >= Skills::Mana(id) &&
		!CooldownMs(id) && (id != Skills::Heal || info.hp() < info.maxhp()))
		_queuedSkill = id;
}

bool MyPlayer::CanUpgrade(Skills::Id id) const
{
	return CanUseQuickSlots() && SkillPoints() > 0 && SkillRank(id) < Skills::MaxRank(id);
}

void MyPlayer::UpgradeSkill(Skills::Id id)
{
	if (CanUpgrade(id)) RequestSkill(id, true);
}

void MyPlayer::RequestSkill(Skills::Id id, bool upgrade)
{
	Protocol::C_Skill request;
	request.set_skill(id);
	request.set_upgrade(upgrade);
	request.set_dir(info.dir());
	GET(NetMgr)->RegisterPacket(ClientPacketHandler::MakeSendBuffer(request, C_Skill));
}

void MyPlayer::TickInput()
{
	GameScene* scene = dynamic_cast<GameScene*>(GET(SceneMgr)->GetCurrentScene());
	if (scene == nullptr)
	{
		_keyPressed = false;
		return;
	}

	const Dir previousDir = info.dir();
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

	const bool space = GET(InputMgr)->GetButtonDown(KeyType::SpaceBar);
	if (space || _queuedTalk)
	{
		_queuedTalk = false;
		if (scene->TryInteract(*this))
		{
			_keyPressed = false;
			_dirtyFlag = false;
			return;
		}
	}

	// Only Space can start a conversation. Quick attacks use the same impact and arrow logic.
	const auto skill = _queuedSkill;
	_queuedSkill = Skills::None;
	if (!space && skill > Skills::Basic)
	{
		// Send the facing at the cell boundary. Only the server resolves the hit.
		RequestSkill(skill, false);
		if (Skills::Range(skill) > 0)
		{
			_punchPending = false;
			SetState(SKILL);
		}
		return;
	}
	if (space || skill == Skills::Basic)
	{
		if (!UsesBow())
		{
			// A stationary SKILL announces the swing even when the front cell is empty.
			SetState(SKILL);
			GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Move(GetCellPos()));
			_punchPending = true; // Only the impact frame may send damage.
		}
		else
		{
			// The arrow packet refers to the shooter's current cell and facing.
			if (previousDir != info.dir())
			{
				SetState(IDLE);
				GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Move(GetCellPos()));
			}
			SetState(SKILL);
			Arrow::Launch(*scene, *this);
			GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Attack_Arrow());
		}
		
	}
}

bool MyPlayer::TryMove()
{
	if (_waitingForTransfer)
		return false;

	const auto from = GetCellPos();
	auto* input = GET(InputMgr);
	const bool interact = input->GetButtonDown(KeyType::SpaceBar);
	if (info.resting() || (interact && VillageMap::IsBedside(info.map_id(), from.x, from.y)))
	{
		// A same-cell request asks the server to take or release the bed.
		SetState(IDLE);
		if (interact || input->GetButtonDown(KeyType::W) || input->GetButtonDown(KeyType::A) ||
			input->GetButtonDown(KeyType::S) || input->GetButtonDown(KeyType::D))
		{
			_waitingForTransfer = true;
			GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Move(from, !info.resting()));
			_dirtyFlag = false;
		}
		return false;
	}

	const Dir arrivalDir = info.dir();
	TickInput();
	if (_stopAtLanding)
	{
		// Holding the key across a transfer must not send us straight back.
		_stopAtLanding = _keyPressed && info.dir() == arrivalDir;
		if (_stopAtLanding)
			return false;
	}
	if (info.state() != IDLE && info.state() != MOVE)
		return false;

	if (!_keyPressed || _stat.speed <= 0.f)
	{
		SetState(IDLE);
		return false;
	}

	const Vec2Int nextPos = GetFrontCellPos();
	if (VillageMap::IsExit(info.map_id(), from.x, from.y, nextPos.x, nextPos.y))
	{
		// The server resolves the portal destination and checks occupancy.
		SetState(IDLE);
		_waitingForTransfer = true;
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Move(nextPos));
		_dirtyFlag = false;
		return false;
	}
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
		GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Move(GetCellPos()));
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
	// Pressing a direction key cancels the attack right away and starts walking.
	// Only a new key press counts, so attacking while holding a direction key still works.
	InputMgr* input = GET(InputMgr);
	if (input->GetButtonDown(KeyType::W) || input->GetButtonDown(KeyType::A) ||
		input->GetButtonDown(KeyType::S) || input->GetButtonDown(KeyType::D))
	{
		_punchPending = false; // A punch canceled before it lands does no damage.
		SetState(IDLE);
		TryMove();
		// A brief direction tap can cancel without producing a movement packet.
		if (info.state() == IDLE && _dirtyFlag)
		{
			GET(NetMgr)->RegisterPacket(ClientPacketHandler::Make_C_Move(GetCellPos()));
			_dirtyFlag = false;
		}
		return;
	}

	// Frame 3 of the punch sheet is where the fist lands (hit flash).
	constexpr int32 PUNCH_IMPACT_FRAME = 3;

	if (_punchPending && _idx >= PUNCH_IMPACT_FRAME)
	{
		_punchPending = false;

		// Look at the front cell now, so the target is whoever stands there when the fist lands.
		if (GameScene* scene = GET(SceneMgr)->GetGameScene())
		{
			const Vec2Int frontPos = GetFrontCellPos();
			if (Creature* target = scene->GetCreatureAt(frontPos))
			{
				// Golden punch effect at the hit cell (the monster's own hit effect stays red).
				if (HitEffect* effect = scene->SpawnObject<HitEffect>(frontPos))
					effect->SetPunchStyle();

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
