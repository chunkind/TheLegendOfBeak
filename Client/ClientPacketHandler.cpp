#include "pch.h"
#include "ClientPacketHandler.h"
#include "ServerSession.h"
#include "BufferReader.h"
#include "GameScene.h"
#include "MyPlayer.h"
#include "PlayerArt.h"
#include "SceneMgr.h"
#include "GameObject.h"
#include "HitEffect.h"
#include "Scene.h"
#include "Arrow.h"
#include "Player.h"
#include "Monster.h"
#include "ShopUI.h"
#include "../Common/DayClock.h"

/******* Server -> Client *******/

void ClientPacketHandler::HandlePacket(ServerSessionRef session, BYTE* buffer, int32 len)
{
	BufferReader br(buffer, len);

	PacketHeader header;
	br >> header;

	switch (header.id)
	{
	case S_EnterGame:
		Handle_S_EnterGame(session, buffer, len);
		break;
	case S_World:
	{
		Protocol::S_World state;
		constexpr int32 size = sizeof(PacketHeader);
		if (!session || len != header.size || len < size || !state.ParseFromArray(buffer + size, len - size) ||
			!state.capacity() || !state.players() || state.players() > state.capacity() ||
			!Protocol::PlayerCharacter_IsValid(state.host()) || !Protocol::WorldResult_IsValid(state.result()))
			break;
		if (auto* scene = GET(SceneMgr)->GetGameScene())
			scene->OnWorldState(session->World(), state);
		session->ReceiveWorld(state);
		break;
	}
	case S_CharacterPreview:
	{
		Protocol::S_CharacterPreview preview;
		constexpr int32 size = sizeof(PacketHeader);
		if (session && len >= size && preview.ParseFromArray(buffer + size, len - size))
			session->ReceivePreview(preview);
		break;
	}
	case S_MyPlayer:
		Handle_S_MyPlayer(session, buffer, len);
		break;
	case S_AddObject:
		Handle_S_AddObject(session, buffer, len);
		break;
	case S_RemoveObject:
		Handle_S_RemoveObject(session, buffer, len);
		break;
	case S_Move:
		Handle_S_Move(session, buffer, len);
		break;
	case S_Attack:
		Handle_S_Attack(session, buffer, len);
		break;
	case S_Attack_Arrow:
		Handle_S_Attack_Arrow(session, buffer, len);
		break;
	case S_Aquarium:
	{
		Protocol::S_Aquarium pkt;
		constexpr int32 offset = sizeof(PacketHeader);
		if (len == header.size && len >= offset && pkt.ParseFromArray(buffer + offset, len - offset))
			if (auto* scene = GET(SceneMgr)->GetGameScene())
				scene->Handle_S_Aquarium(pkt);
		break;
	}
	case S_Fish:
	{
		Protocol::S_Fish pkt;
		constexpr int32 offset = sizeof(PacketHeader);
		if (len == header.size && len >= offset && pkt.ParseFromArray(buffer + offset, len - offset) &&
			Protocol::DIR_TYPE_IsValid(pkt.dir()) && Protocol::FishPhase_IsValid(pkt.phase()))
			if (auto* scene = GET(SceneMgr)->GetGameScene())
				scene->Handle_S_Fish(pkt);
		break;
	}
	case S_Catch:
	{
		Protocol::S_Catch pkt;
		constexpr int32 offset = sizeof(PacketHeader);
		if (len == header.size && len >= offset && pkt.ParseFromArray(buffer + offset, len - offset))
			if (auto* player = GET(SceneMgr)->GetMyPlayer())
			{
				player->SetInventory(pkt.inventory());
				player->SetJournal(pkt.fish_records());
			}
		break;
	}
	case S_Buy:
		Handle_S_Buy(session, buffer, len);
		break;
	case S_UseItem:
		Handle_S_UseItem(session, buffer, len);
		break;
	case S_PlayerHeal:
		Handle_S_PlayerHeal(session, buffer, len);
		break;
	case S_HomeDoor:
	{
		Protocol::S_HomeDoor pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (scene && len >= size && pkt.ParseFromArray(buffer + size, len - size))
			scene->SyncHomeDoor(pkt.elapsed_ms());
		break;
	}
	case S_SkillState:
	{
		Protocol::S_SkillState pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (scene && session && len >= size && pkt.ParseFromArray(buffer + size, len - size))
			scene->Handle_S_SkillState(pkt, session->Bindings());
		break;
	}
	case S_SkillCast:
	{
		Protocol::S_SkillCast pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (!scene || len < size || !pkt.ParseFromArray(buffer + size, len - size) ||
			!Protocol::DIR_TYPE_IsValid(pkt.dir()) || pkt.skill() <= Skills::Basic || pkt.skill() >= Skills::Count)
			break;
		if (auto* player = dynamic_cast<Player*>(scene->GetObject(pkt.player_id())))
			player->PlaySkill(*scene, pkt);
		break;
	}
	case S_Equipment:
	{
		Protocol::S_Equipment pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (!scene || len < size || !pkt.ParseFromArray(buffer + size, len - size))
			break;
		if (auto* player = dynamic_cast<Player*>(scene->GetObject(pkt.player_id())))
		{
			player->info.set_weapon(pkt.weapon());
			player->info.set_top(pkt.top());
			player->info.set_bottom(pkt.bottom());
			player->info.set_attack(pkt.attack());
			player->info.set_defence(pkt.defence());
			player->SyncCombatStats();
		}
		break;
	}
	case S_LevelUp:
	{
		Protocol::S_LevelUp pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (scene && len >= size && pkt.ParseFromArray(buffer + size, len - size))
		{
			auto* player = dynamic_cast<Player*>(scene->GetObject(pkt.player_id()));
			if (player && player != GET(SceneMgr)->GetMyPlayer())
				player->ApplyLevelStats(pkt.level());
		}
		break;
	}
	case S_MonsterReward:
	{
		Protocol::S_MonsterReward pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (scene && len >= size && pkt.ParseFromArray(buffer + size, len - size))
			scene->Handle_S_MonsterReward(pkt);
		break;
	}
	case S_ArcadePlay:
	{
		Protocol::S_ArcadePlay pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (scene && len >= size && pkt.ParseFromArray(buffer + size, len - size))
			scene->Handle_S_ArcadePlay(pkt);
		break;
	}
	case S_ResidentTalk:
	{
		Protocol::S_ResidentTalk pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (scene && len >= size && pkt.ParseFromArray(buffer + size, len - size))
			scene->Handle_S_ResidentTalk(pkt);
		break;
	}
	case S_ResidentSteps:
		Handle_S_ResidentSteps(session, buffer, len);
		break;
	case S_Weather:
	{
		Protocol::S_Weather pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (scene && len >= size && pkt.ParseFromArray(buffer + size, len - size))
			scene->SyncWeather(pkt);
		break;
	}
	case S_DebugWorld:
	{
		Protocol::S_DebugWorld pkt;
		constexpr int32 size = sizeof(PacketHeader);
		if (len >= size && pkt.ParseFromArray(buffer + size, len - size) && pkt.world_ms() &&
			Protocol::DebugWeather_IsValid(pkt.weather()))
		{
			DayClock::Sync(pkt.world_ms(), pkt.has_day_of_year() ? pkt.day_of_year() : Seasons::SummerStart,
				pkt.debug_time(), pkt.weather());
			if (auto* scene = GET(SceneMgr)->GetGameScene())
				scene->SyncWeather(pkt.conditions());
		}
		break;
	}
	case S_Sleep:
	{
		Protocol::S_Sleep pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto* scene = GET(SceneMgr)->GetGameScene();
		if (scene && len >= size && pkt.ParseFromArray(buffer + size, len - size))
		{
			if (pkt.world_ms())
			{
				DayClock::Sync(pkt.world_ms(), pkt.has_day_of_year() ? pkt.day_of_year() : DayClock::DayOfYearAt(pkt.world_ms()));
				scene->SyncWeather(pkt.conditions());
			}
			if (scene->GetMapId() == VillageMap::HeroHomeId)
				scene->OnSleep(pkt.duration_ms(), pkt.morning());
		}
		break;
	}
	case S_BedHeal:
		Handle_S_BedHeal(session, buffer, len);
		break;
	default:
		break;
	}
}

void ClientPacketHandler::Handle_S_EnterGame(ServerSessionRef session, BYTE* buffer, int32 len)
{
	Protocol::S_EnterGame pkt;
	constexpr int32 size = sizeof(PacketHeader);
	if (session && len >= size && pkt.ParseFromArray(buffer + size, len - size) && pkt.success())
		session->RequestPreviews();
}

void ClientPacketHandler::Handle_S_MyPlayer(ServerSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	//uint16 id = header->id;
	uint16 size = header->size;

	Protocol::S_MyPlayer pkt;
	if (!pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader)) || !pkt.has_info())
		return;

	const auto& info = pkt.info();
	const auto map = info.map_id();
	auto* scene = GET(SceneMgr)->GetGameScene();
	if (!scene || !VillageMap::HasMap(map))
		return;

	// Map changes reuse the player, camera, local stats and selected weapon.
	auto* myPlayer = GET(SceneMgr)->GetMyPlayer();
	if (myPlayer && myPlayer->info.objectid() != info.objectid())
		return;

	DayClock::Sync(pkt.server_unix_ms(), pkt.has_day_of_year() ? pkt.day_of_year() : Seasons::SummerStart,
		pkt.debug_time(), pkt.weather());
	scene->SyncWeather(pkt.conditions());
	scene->LoadMap(map, pkt.revived(), pkt.experience_lost());
	if (!myPlayer)
	{
		PlayerArt::Select(info.character());
		myPlayer = scene->SpawnObject<MyPlayer>(Vec2Int{ info.posx(), info.posy() }, info.character());
		myPlayer->info = info;
		myPlayer->SetName(info.name());
		GET(SceneMgr)->SetMyPlayer(myPlayer);
	}
	else
	{
		myPlayer->info.set_map_id(info.map_id());
		myPlayer->info.set_resting(info.resting());
		myPlayer->info.set_money(info.money());
		myPlayer->info.set_hp(info.hp());
		myPlayer->info.set_maxhp(info.maxhp());
		myPlayer->info.set_attack(info.attack());
		myPlayer->info.set_defence(info.defence());
		myPlayer->info.set_weapon(info.weapon());
		myPlayer->info.set_top(info.top());
		myPlayer->info.set_bottom(info.bottom());
	}
	myPlayer->SyncCombatStats();
	myPlayer->SetExperience(pkt.experience());
	myPlayer->SetInventory(pkt.inventory());
	myPlayer->SetJournal(pkt.fish_records());
	myPlayer->SetDir(info.dir());
	myPlayer->ApplyServerPosition({ info.posx(), info.posy() });
}

void ClientPacketHandler::Handle_S_AddObject(ServerSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	//uint16 id = header->id;
	uint16 size = header->size;

	Protocol::S_AddObject pkt;
	pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader));

	GameScene* scene = GET(SceneMgr)->GetGameScene();
	if (scene)
		scene->Handle_S_AddObject(pkt);
}

void ClientPacketHandler::Handle_S_RemoveObject(ServerSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	//uint16 id = header->id;
	uint16 size = header->size;

	Protocol::S_RemoveObject pkt;
	pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader));

	GameScene* scene = GET(SceneMgr)->GetGameScene();
	if (scene)
		scene->Handle_S_RemoveObject(pkt);
}

void ClientPacketHandler::Handle_S_Move(ServerSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	//uint16 id = header->id;
	uint16 size = header->size;

	Protocol::S_Move pkt;
	pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader));

	const Protocol::ObjectInfo& info = pkt.info();

	GameScene* scene = GET(SceneMgr)->GetGameScene();
	if (scene && info.map_id() == scene->GetMapId())
	{
		uint64 myPlayerId = GET(SceneMgr)->GetMyPlayerId();
		if (myPlayerId == info.objectid())
		{
			// Corrections, same-map portals and bed transfers snap the local player.
			if (auto* player = GET(SceneMgr)->GetMyPlayer())
			{
				player->info.set_resting(info.resting());
				player->ApplyServerPosition({ info.posx(), info.posy() });
			}
			return;
		}

		GameObject* gameObject = scene->GetObject(info.objectid());
		if (auto* remote = dynamic_cast<Player*>(gameObject))
		{
			remote->info.set_resting(info.resting());
			remote->ApplyRemoteMove(info);
			return;
		}
		if (gameObject)
		{
			gameObject->SetDir(info.dir());
			auto* monster = dynamic_cast<Monster*>(gameObject);
			if (monster && info.state() == SKILL)
				monster->StartPeck();
			else
				gameObject->SetState(info.state());

			gameObject->SetCellPos({ info.posx(), info.posy() });
			gameObject->info = info;
		}
	}
}

void ClientPacketHandler::Handle_S_Attack(ServerSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	uint16 id = header->id;
	uint16 size = header->size;

	Protocol::S_Attack pkt;
	pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader));

	const Protocol::ObjectInfo& info = pkt.info();

	GameScene* scene = GET(SceneMgr)->GetGameScene();
	if (scene)
	{
		GameObject* gameObject = scene->GetObject(info.objectid());
		if (auto* monster = dynamic_cast<Monster*>(gameObject))
		{
			// S_Attack describes the victim. Do not replay a stale MOVE or SKILL.
			monster->info.set_hp(info.hp());
			monster->PlayHurt();
		}
		else if (auto* victim = dynamic_cast<Player*>(gameObject))
		{
			// Damage is not another movement command.
			victim->info.set_hp(info.hp());
			victim->GetStat().hp = info.hp();
			if (pkt.monster_hit())
				scene->SpawnObject<HitEffect>({ info.posx(), info.posy() });
			else if (victim == GET(SceneMgr)->GetMyPlayer())
			{
				// Only the attacker predicted the flash. Show it here on a confirmed hit.
				auto* effect = scene->SpawnObject<HitEffect>({ info.posx(), info.posy() });
				effect->SetPunchStyle();
			}
		}
		else if (gameObject)
		{
			gameObject->SetDir(info.dir());
			gameObject->SetState(info.state());
			gameObject->SetCellPos(Vec2Int{ info.posx(), info.posy() });
			gameObject->info = info;
		}
	}
}

void ClientPacketHandler::Handle_S_Attack_Arrow(ServerSessionRef session, BYTE* buffer, int32 len)
{
	Protocol::S_Attack_Arrow pkt;
	constexpr int32 headerSize = sizeof(PacketHeader);
	if (len < headerSize || !pkt.ParseFromArray(buffer + headerSize, len - headerSize) || !pkt.has_info())
		return;

	auto* scene = GET(SceneMgr)->GetGameScene();
	auto* shooter = scene ? dynamic_cast<Player*>(scene->GetObject(pkt.info().objectid())) : nullptr;
	if (!shooter || shooter == GET(SceneMgr)->GetMyPlayer() || shooter->info.hp() <= 0)
		return;

	// Equipment is synchronized separately. A shot must never change the shooter's gear.
	shooter->SetState(IDLE);
	shooter->SetState(SKILL);
	Arrow::Launch(*scene, *shooter);
}

void ClientPacketHandler::Handle_S_Buy(ServerSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	uint16 size = header->size;

	Protocol::S_Buy pkt;
	if (!pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader)))
		return;

	// Apply the server's full inventory even if the shop has already closed.
	if (MyPlayer* myPlayer = GET(SceneMgr)->GetMyPlayer())
	{
		myPlayer->info.set_money(pkt.money());
		myPlayer->SetInventory(pkt.inventory());
	}

	GameScene* scene = GET(SceneMgr)->GetGameScene();
	if (scene) {
		ShopUI* shopUi = dynamic_cast<ShopUI*>(scene->GetUIByName("ShopUI"));
		if (shopUi)
			shopUi->OnBuyResult(pkt.success(), pkt.itemtype(), pkt.sale_price());
	}
}

void ClientPacketHandler::Handle_S_UseItem(ServerSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	uint16 size = header->size;

	Protocol::S_UseItem pkt;
	if (!pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader)))
		return;

	MyPlayer* myPlayer = GET(SceneMgr)->GetMyPlayer();
	if (myPlayer == nullptr)
		return;

	// The server is the source of truth for the inventory (also on failure).
	myPlayer->SetInventory(pkt.inventory());

	// HP healing is applied once via S_PlayerHeal, including for the owner.
	if (pkt.success() && pkt.itemtype() == Protocol::ITEM_TYPE_MP_POTION && myPlayer->info.hp() > 0)
	{
		constexpr int32 MP_POTION_HEAL = 30;
		myPlayer->RecoverMp(MP_POTION_HEAL);
	}
}

void ClientPacketHandler::Handle_S_PlayerHeal(ServerSessionRef session, BYTE* buffer, int32 len)
{
	Protocol::S_PlayerHeal pkt;
	if (len < sizeof(PacketHeader) || !pkt.ParseFromArray(buffer + sizeof(PacketHeader), len - sizeof(PacketHeader)) ||
		pkt.amount() <= 0)
		return;

	auto* scene = GET(SceneMgr)->GetGameScene();
	auto* player = scene ? dynamic_cast<Player*>(scene->GetObject(pkt.objectid())) : nullptr;
	if (player)
		player->RecoverHp(pkt.amount());
}

void ClientPacketHandler::Handle_S_ResidentSteps(ServerSessionRef session, BYTE* buffer, int32 len)
{
	Protocol::S_ResidentSteps pkt;
	constexpr int32 headerSize = sizeof(PacketHeader);
	if (len < headerSize || !pkt.ParseFromArray(buffer + headerSize, len - headerSize))
		return;
	if (auto* scene = GET(SceneMgr)->GetGameScene())
		scene->Handle_S_ResidentSteps(pkt);
}

void ClientPacketHandler::Handle_S_BedHeal(ServerSessionRef session, BYTE* buffer, int32 len)
{
	Protocol::S_BedHeal pkt;
	constexpr int32 headerSize = sizeof(PacketHeader);
	if (len < headerSize || !pkt.ParseFromArray(buffer + headerSize, len - headerSize))
		return;

	// Only the sleeper receives this pulse. Observers get the existing public HP event.
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player || player->info.map_id() != VillageMap::HeroHomeId || !player->info.resting())
		return;

	player->RecoverHp(pkt.amount());
	player->RecoverMp(pkt.amount());
}


/******* Client -> Server *******/

SendBufferRef ClientPacketHandler::Make_C_Move(Vec2Int destination, bool resting)
{
	Protocol::C_Move pkt;

	MyPlayer* myPlayer = GET(SceneMgr)->GetMyPlayer();

	auto* move = pkt.mutable_info();
	*move = myPlayer->info;
	move->set_posx(destination.x);
	move->set_posy(destination.y);
	move->set_resting(resting);

	return MakeSendBuffer(pkt, C_Move);
}

SendBufferRef ClientPacketHandler::Make_C_Attack(GameObject* target)
{
	Protocol::C_Attack pkt;

	MyPlayer* myPlayer = GET(SceneMgr)->GetMyPlayer();
	if (!myPlayer || !target)
		return nullptr;

	pkt.mutable_info()->set_objectid(myPlayer->GetObjectID());
	pkt.mutable_info()->set_targetid(target->GetObjectID());
	pkt.mutable_info()->set_damege(myPlayer->info.attack());

	return MakeSendBuffer(pkt, C_Attack);
}

SendBufferRef ClientPacketHandler::Make_C_Attack_Arrow()
{
	// No target is locked at release. A creature may enter or leave the path.
	Protocol::C_Attack_Arrow pkt;
	pkt.mutable_info()->set_objectid(GET(SceneMgr)->GetMyPlayerId());
	pkt.mutable_info()->set_targetid(static_cast<uint64>(-1));
	return MakeSendBuffer(pkt, C_Attack_Arrow);
}

SendBufferRef ClientPacketHandler::Make_C_Buy(Protocol::ITEM_TYPE itemType, bool sell)
{
	Protocol::C_Buy pkt;
	pkt.set_itemtype(itemType);
	pkt.set_sell(sell);

	return MakeSendBuffer(pkt, C_Buy);
}

SendBufferRef ClientPacketHandler::Make_C_UseItem(uint32 slotIndex)
{
	Protocol::C_UseItem pkt;
	pkt.set_slotindex(slotIndex);

	return MakeSendBuffer(pkt, C_UseItem);
}
