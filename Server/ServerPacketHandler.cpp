#include "pch.h"
#include "ServerPacketHandler.h"
#include "BufferReader.h"
#include "BufferWriter.h"
#include "GameSession.h"
#include "GameRoom.h"
#include "Player.h"

void ServerPacketHandler::HandlePacket(GameSessionRef session, BYTE* buffer, int32 len)
{
	BufferReader br(buffer, len);

	PacketHeader header;
	br.Peek(&header);

	switch (header.id)
	{
	case C_EnterGame:
	{
		Protocol::C_EnterGame pkt;
		constexpr int32 size = sizeof(PacketHeader);
		if (len >= size && pkt.ParseFromArray(buffer + size, len - size))
			session->EnterGame(pkt.profile_id());
		break;
	}
	case C_Skill:
	{
		Protocol::C_Skill pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto room = session->gameRoom.lock();
		if (room && len >= size && pkt.ParseFromArray(buffer + size, len - size))
			room->Handle_C_Skill(session, pkt);
		break;
	}
	case C_Equip:
	{
		Protocol::C_Equip pkt;
		constexpr int32 size = sizeof(PacketHeader);
		auto room = session->gameRoom.lock();
		if (room && len >= size && pkt.ParseFromArray(buffer + size, len - size))
			room->Handle_C_Equip(session, pkt);
		break;
	}
	case C_ArcadePlay:
	{
		Protocol::C_ArcadePlay pkt;
		constexpr int32 size = sizeof(PacketHeader);
		if (len >= size && pkt.ParseFromArray(buffer + size, len - size))
		{
			if (auto room = session->gameRoom.lock())
				room->Handle_C_ArcadePlay(session, pkt);
		}
		break;
	}
	case C_ResidentTalk:
		Handle_C_ResidentTalk(session, buffer, len);
		break;
	case C_Move:
		Handle_C_Move(session, buffer, len);
		break;
	case C_Attack:
		Handle_C_Attack(session, buffer, len);
		break;
	case C_RemoveObject:
		// Legacy death reports must never remove an already revived player.
		break;
	case C_Attack_Arrow:
		Handle_C_Attack_Arrow(session, buffer, len);
		break;
	case C_ObjectWeaponChange:
		Handle_C_ObjectWeaponChange(session, buffer, len);
		break;
	case C_Buy:
		Handle_C_Buy(session, buffer, len);
		break;
	case C_UseItem:
		Handle_C_UseItem(session, buffer, len);
		break;
	default:
		break;
	}
}

/******** Client -> Server ********/

void ServerPacketHandler::Handle_C_ResidentTalk(GameSessionRef session, BYTE* buffer, int32 len)
{
	Protocol::C_ResidentTalk pkt;
	constexpr int32 headerSize = sizeof(PacketHeader);
	if (len < headerSize || !pkt.ParseFromArray(buffer + headerSize, len - headerSize))
		return;

	if (auto room = session->gameRoom.lock())
		room->Handle_C_ResidentTalk(session, pkt);
}

void ServerPacketHandler::Handle_C_Move(GameSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	//uint16 id = header->id;
	uint16 size = header->size;

	Protocol::C_Move pkt;
	pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader));

	//
	GameRoomRef room = session->gameRoom.lock();
	if (room)
		room->Handle_C_Move(session, pkt);

	// 로그 찍기
}

void ServerPacketHandler::Handle_C_Attack(GameSessionRef session, BYTE* buffer, int32 len)
{
	Protocol::C_Attack pkt;
	constexpr int32 headerSize = sizeof(PacketHeader);
	if (len < headerSize || !pkt.ParseFromArray(buffer + headerSize, len - headerSize) || !pkt.has_info())
		return;

	if (auto room = session->gameRoom.lock())
		room->Handle_C_Attack(session, pkt);
}

void ServerPacketHandler::Handle_C_Attack_Arrow(GameSessionRef session, BYTE* buffer, int32 len)
{
	Protocol::C_Attack_Arrow pkt;
	constexpr int32 headerSize = sizeof(PacketHeader);
	if (len < headerSize || !pkt.ParseFromArray(buffer + headerSize, len - headerSize) || !pkt.has_info())
		return;

	if (auto room = session->gameRoom.lock())
		room->Handle_C_Attack_Arrow(session, pkt);
}

void ServerPacketHandler::Handle_C_ObjectWeaponChange(GameSessionRef session, BYTE* buffer, int32 len)
{
	// Legacy number keys select bare hands (1) or the bow (2).
	Protocol::A_ObjectWeaponChange pkt;
	constexpr int32 size = sizeof(PacketHeader);
	auto player = session->player.lock();
	auto room = session->gameRoom.lock();
	if (!room || !player || len < size || !pkt.ParseFromArray(buffer + size, len - size) ||
		pkt.objectid() != player->info.objectid())
		return;

	Protocol::C_Equip request;
	if (pkt.state() == Protocol::OBJECT_WEAPON_TYPE_BOW)
		request.set_weapon(Protocol::GEAR_BOW);
	else if (pkt.state() == Protocol::OBJECT_WEAPON_TYPE_SWORD)
		request.set_weapon(Protocol::GEAR_NONE);
	else
		return;
	room->Handle_C_Equip(session, request);
}

void ServerPacketHandler::Handle_C_Buy(GameSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	uint16 size = header->size;

	Protocol::C_Buy pkt;
	if (!pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader)))
		return;

	GameRoomRef room = session->gameRoom.lock();
	if (room)
		room->Handle_C_Buy(session, pkt);
}

void ServerPacketHandler::Handle_C_UseItem(GameSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	uint16 size = header->size;

	Protocol::C_UseItem pkt;
	if (!pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader)))
		return;

	GameRoomRef room = session->gameRoom.lock();
	if (room)
		room->Handle_C_UseItem(session, pkt);
}




/******** Server -> Client ********/

SendBufferRef ServerPacketHandler::Make_S_TEST(uint64 id, uint32 hp, uint16 attack, vector<BuffData> buffs)
{
	Protocol::S_TEST pkt;

	pkt.set_id(10);
	pkt.set_hp(100);
	pkt.set_attack(10);

	{
		Protocol::BuffData* data = pkt.add_buffs();
		data->set_buffid(100);
		data->set_remaintime(1.2f);
		{
			data->add_victims(10);
		}
	}
	{
		Protocol::BuffData* data = pkt.add_buffs();
		data->set_buffid(200);
		data->set_remaintime(2.2f);
		{
			data->add_victims(20);
		}
	}

	return MakeSendBuffer(pkt, S_TEST);
}

SendBufferRef ServerPacketHandler::Make_S_EnterGame()
{
	Protocol::S_EnterGame pkt;

	pkt.set_success(true);
	pkt.set_accountid(0); // DB

	return MakeSendBuffer(pkt, S_EnterGame);
}

SendBufferRef ServerPacketHandler::Make_S_MyPlayer(const Player& player, bool revived, uint32 experienceLost)
{
	Protocol::S_MyPlayer pkt;
	pkt.set_revived(revived);
	pkt.set_experience_lost(experienceLost);
	*pkt.mutable_info() = player.info;
	pkt.set_experience(player.GetExperience());
	*pkt.mutable_inventory() = player.GetInventory();

	return MakeSendBuffer(pkt, S_MyPlayer);
}

SendBufferRef ServerPacketHandler::Make_S_AddObject(const Protocol::S_AddObject& pkt)
{
	return MakeSendBuffer(pkt, S_AddObject);
}

SendBufferRef ServerPacketHandler::Make_S_RemoveObject(const Protocol::S_RemoveObject& pkt)
{
	return MakeSendBuffer(pkt, S_RemoveObject);
}

SendBufferRef ServerPacketHandler::Make_S_Move(const Protocol::ObjectInfo& info)
{
	Protocol::S_Move pkt;

	Protocol::ObjectInfo* objectInfo = pkt.mutable_info();
	*objectInfo = info;

	return MakeSendBuffer(pkt, S_Move);
}

SendBufferRef ServerPacketHandler::Make_S_Attack(const Protocol::ObjectInfo& info, bool monsterHit)
{
	Protocol::S_Attack pkt;
	pkt.set_monster_hit(monsterHit);

	Protocol::ObjectInfo* attackInfo = pkt.mutable_info();
	*attackInfo = info;

	return MakeSendBuffer(pkt, S_Attack);
}

SendBufferRef ServerPacketHandler::Make_S_Attack_Arrow(const Protocol::S_Attack_Arrow& pkt)
{
	return MakeSendBuffer(pkt, S_Attack_Arrow);
}

SendBufferRef ServerPacketHandler::Make_S_ObjectWeaponChange(int32 objectId, Protocol::OBJECT_WEAPON_TYPE type)
{
	Protocol::A_ObjectWeaponChange pkt;
	pkt.set_objectid(objectId);
	pkt.set_state(type);

	return MakeSendBuffer(pkt, S_ObjectWeaponChange);
}

SendBufferRef ServerPacketHandler::Make_S_Buy(bool success, Protocol::ITEM_TYPE itemType, const Player& player)
{
	Protocol::S_Buy pkt;
	pkt.set_success(success);
	pkt.set_itemtype(itemType);
	pkt.set_money(player.info.money());
	*pkt.mutable_inventory() = player.GetInventory();

	return MakeSendBuffer(pkt, S_Buy);
}

SendBufferRef ServerPacketHandler::Make_S_UseItem(bool success, Protocol::ITEM_TYPE itemType, const Player& player)
{
	Protocol::S_UseItem pkt;
	pkt.set_success(success);
	pkt.set_itemtype(itemType);
	*pkt.mutable_inventory() = player.GetInventory();

	return MakeSendBuffer(pkt, S_UseItem);
}
