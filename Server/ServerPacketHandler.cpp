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
	case C_Move:
		Handle_C_Move(session, buffer, len);
		break;
	case C_Attack:
		Handle_C_Attack(session, buffer, len);
		break;
	case C_RemoveObject:
		Handle_C_RemoveObject(session, buffer, len);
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
	PacketHeader* header = (PacketHeader*)buffer;
	uint16 id = header->id;
	uint16 size = header->size;

	Protocol::C_Attack pkt;
	pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader));

	GameRoomRef room = session->gameRoom.lock();
	if (room)
		room->Handle_C_Attack(pkt);
}

void ServerPacketHandler::Handle_C_RemoveObject(GameSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	uint16 id = header->id;
	uint16 size = header->size;

	Protocol::C_RemoveObject pkt;
	pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader));

	GameRoomRef room = session->gameRoom.lock();
	if (room)
		room->Handle_C_RemoveObject(pkt);
}

void ServerPacketHandler::Handle_C_Attack_Arrow(GameSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	uint16 id = header->id;
	uint16 size = header->size;

	Protocol::C_Attack_Arrow pkt;
	pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader));

	GameRoomRef room = session->gameRoom.lock();
	if (room)
		room->Handle_C_Attack_Arrow(pkt);
}

void ServerPacketHandler::Handle_C_ObjectWeaponChange(GameSessionRef session, BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	uint16 id = header->id;
	uint16 size = header->size;

	Protocol::A_ObjectWeaponChange pkt;
	pkt.ParseFromArray(&header[1], size - sizeof(PacketHeader));

	GameRoomRef room = session->gameRoom.lock();
	if (room)
		room->Handle_C_ObjectWeaponChange(pkt);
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

SendBufferRef ServerPacketHandler::Make_S_MyPlayer(const Player& player)
{
	Protocol::S_MyPlayer pkt;
	*pkt.mutable_info() = player.info;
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

SendBufferRef ServerPacketHandler::Make_S_Attack(const Protocol::ObjectInfo& info)
{
	Protocol::S_Attack pkt;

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
