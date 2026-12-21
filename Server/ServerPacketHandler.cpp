#include "pch.h"
#include "ServerPacketHandler.h"
#include "BufferReader.h"
#include "BufferWriter.h"
#include "GameSession.h"
#include "GameRoom.h"
#include "Player.h"
#include "GameWorld.h"

namespace
{
	void ApplyDebugWorld(const GameSessionRef& session, const Protocol::C_DebugWorld& request)
	{
		// Listener obtains the IPv4 peer from getpeername at accept time.
		// Title-screen connections and detached players cannot change the world.
		const auto peer = session->GetAddress().GetSockAddr();
		const auto room = session->gameRoom.lock();
		const auto player = session->player.lock();
		if (!session->IsConnected() || peer.sin_family != AF_INET || (ntohl(peer.sin_addr.s_addr) >> 24) != 127 ||
			!room || !player || player->IsVisiting() || player->session != session || room->FindObject(player->info.objectid()) != player)
			return;

		auto& world = room->World();
		const bool setDate = request.has_day_of_year();
		const bool setTime = request.has_minute_of_day();
		const bool adjust = request.has_minute_delta();
		const bool preview = setDate || setTime || adjust;
		if ((setTime && request.minute_of_day() >= 24 * 60) ||
			(setDate && request.day_of_year() >= Seasons::DaysPerYear) ||
			(adjust && (setTime || setDate || request.minute_delta() < -60 ||
				request.minute_delta() > 60 || !request.minute_delta())) ||
			(request.has_weather() && !Protocol::DebugWeather_IsValid(request.weather())) ||
			(preview && request.reset_time()) || (!preview && !request.reset_time() && !request.has_weather()))
			return;

		const bool timeChanged = preview || (request.reset_time() && world.clock.IsDebugTime());
		if (preview)
		{
			// Adjust the shared clock itself so that midnight, weather and
			// later joins all follow the selected day. The save keeps running.
			const auto now = world.clock.Now();
			constexpr std::int64_t minuteMs = DayClock::HourMs / 60;
			constexpr std::int64_t dayMs = DayClock::DayMs;
			auto target = static_cast<std::int64_t>(now);
			if (setDate)
				target += (std::int64_t(request.day_of_year()) - world.clock.DayOfYear(now)) * dayMs;
			if (setTime)
				target = target - target % dayMs + request.minute_of_day() * minuteMs;
			if (adjust)
				target = target - target % minuteMs + request.minute_delta() * minuteMs;
			if (target <= 0)
				return;
			world.clock.SetDebugTime(static_cast<std::uint64_t>(target));
		}
		else if (request.reset_time())
			world.clock.ResetDebugTime();

		Protocol::S_DebugWorld state;
		state.set_world_ms(world.clock.Now());
		world.weather.Reset(state.world_ms(), request.has_weather() ? request.weather() : world.weather.Mode());
		state.set_day_of_year(world.clock.DayOfYear(state.world_ms()));
		state.set_debug_time(world.clock.IsDebugTime());
		state.set_weather(world.weather.Mode());
		*state.mutable_conditions() = world.weather.Current();
		auto packet = ServerPacketHandler::MakeSendBuffer(state, S_DebugWorld);
		for (const auto& entry : world.rooms)
			entry.second->Broadcast(packet);

		if (timeChanged)
		{
			const auto home = world.rooms.find(VillageMap::HeroHomeId);
			if (home != world.rooms.end())
				home->second->OnWorldTimeChanged(state.world_ms());
			if (!setDate || setTime)
				room->RefreshResidentSchedule(DayClock::HourAt(state.world_ms()));
		}
	}
}

void ServerPacketHandler::HandlePacket(GameSessionRef session, BYTE* buffer, int32 len)
{
	BufferReader br(buffer, len);

	PacketHeader header;
	if (!br.Peek(&header))
		return;

	switch (header.id)
	{
	case C_Aquarium:
	{
		Protocol::C_Aquarium request;
		constexpr int32 size = sizeof(PacketHeader);
		if (session && len == header.size && len >= size && request.ParseFromArray(buffer + size, len - size))
			if (auto room = session->gameRoom.lock())
				room->Handle_C_Aquarium(session, request);
		break;
	}
	case C_Fish:
	{
		Protocol::C_Fish request;
		constexpr int32 size = sizeof(PacketHeader);
		if (session && len == header.size && len >= size && request.ParseFromArray(buffer + size, len - size))
			if (auto room = session->gameRoom.lock())
				room->Handle_C_Fish(session, request);
		break;
	}
	case C_World:
	{
		Protocol::C_World request;
		constexpr int32 size = sizeof(PacketHeader);
		if (session && len == header.size && len >= size && request.ParseFromArray(buffer + size, len - size))
			if (auto room = session->gameRoom.lock())
				room->World().Handle(session, request);
		break;
	}
	case C_DebugWorld:
	{
		Protocol::C_DebugWorld request;
		constexpr int32 size = sizeof(PacketHeader);
		if (session && len == header.size && len >= size && request.ParseFromArray(buffer + size, len - size))
			ApplyDebugWorld(session, request);
		break;
	}
	case C_CharacterPreview:
	{
		Protocol::C_CharacterPreview request;
		constexpr int32 size = sizeof(PacketHeader);
		if (session && len == header.size && len >= size && request.ParseFromArray(buffer + size, len - size))
			session->PreviewCharacter(request);
		break;
	}
	case C_EnterGame:
	{
		Protocol::C_EnterGame pkt;
		constexpr int32 size = sizeof(PacketHeader);
		if (len >= size && pkt.ParseFromArray(buffer + size, len - size) &&
			Protocol::PlayerCharacter_IsValid(pkt.character()))
			session->EnterGame(pkt);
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
	Protocol::C_Buy pkt;
	constexpr int32 size = sizeof(PacketHeader);
	if (!session || len < size || !pkt.ParseFromArray(buffer + size, len - size))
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

SendBufferRef ServerPacketHandler::Make_S_EnterGame()
{
	Protocol::S_EnterGame pkt;

	pkt.set_success(true);
	pkt.set_accountid(0); // DB

	return MakeSendBuffer(pkt, S_EnterGame);
}

SendBufferRef ServerPacketHandler::Make_S_MyPlayer(GameWorld& world, const Player& player, bool revived, uint32 experienceLost)
{
	Protocol::S_MyPlayer pkt;
	pkt.set_revived(revived);
	pkt.set_experience_lost(experienceLost);
	pkt.set_server_unix_ms(world.clock.Now());
	pkt.set_day_of_year(world.clock.DayOfYear(pkt.server_unix_ms()));
	pkt.set_debug_time(world.clock.IsDebugTime());
	pkt.set_weather(world.weather.Mode());
	*pkt.mutable_conditions() = world.weather.Current();
	*pkt.mutable_info() = player.info;
	pkt.set_experience(player.GetExperience());
	*pkt.mutable_inventory() = player.GetInventory();
	*pkt.mutable_fish_records() = player.GetFishRecords();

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

SendBufferRef ServerPacketHandler::Make_S_Buy(bool success, Protocol::ITEM_TYPE itemType, const Player& player, int32 salePrice)
{
	Protocol::S_Buy pkt;
	pkt.set_success(success);
	pkt.set_sale_price(salePrice);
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
