#include "pch.h"
#include "GameSession.h"
#include "GameRoom.h"
#include "GameWorld.h"
#include "Player.h"
#include "Monster.h"
#include "../Common/Equipment.h"
#include <cmath>

namespace
{
	struct Packet
	{
		vector<BYTE> bytes = vector<BYTE>(sizeof(PacketHeader));
		template<class T> void Put(T value)
		{
			const auto data = reinterpret_cast<const BYTE*>(&value);
			bytes.insert(bytes.end(), data, data + sizeof(T));
		}
		void Send(GameSession& session, uint16 id)
		{
			PacketHeader header{};
			header.size = static_cast<uint16>(bytes.size());
			header.id = id;
			memcpy(bytes.data(), &header, sizeof(header));
			auto result = make_shared<SendBuffer>(header.size);
			result->CopyData(bytes.data(), header.size);
			session.Send(result);
		}
	};

	bool Valid(const UnityPose& p)
	{
		return p.map && p.woodi <= 1 && p.x >= 0 && p.x < 100 && p.y <= 0 && p.y > -100 &&
			p.facing < 4 && p.column < 27 && (!p.weapon || Equipment::IsWeapon(Protocol::GearItem(p.weapon))) &&
			(!p.top || Equipment::IsTop(Protocol::GearItem(p.top))) &&
			(!p.bottom || Equipment::IsBottom(Protocol::GearItem(p.bottom)));
	}
	Vec2Int Cell(const UnityPose& p) { return { int(p.x), int(-p.y) }; }
}

void UnityBridge::Enter(GameSessionRef session, BYTE* packet, int32 len)
{
	if (len != 27) { session->Disconnect(L"Unity version"); return; }
	uint32 version;
	memcpy(&version, packet + 4, 4);
	memcpy(&pose, packet + 8, 15);
	memcpy(&xp, packet + 23, 4);
	if (version != 1 || !Valid(pose) || xp > 10000000)
	{
		session->Disconnect(L"Invalid Unity character");
		return;
	}
	active = true;
	lastSeen = GetTickCount64();
	Protocol::C_EnterGame request;
	request.set_character(pose.woodi ? Protocol::CHARACTER_WOODI : Protocol::CHARACTER_HARI);
	GameWorld::Enter(session, request);
}

void UnityBridge::Prepare(Player& player)
{
	// Unity의 저장본을 PC 캐릭터 파일에 쓰지 않는다. 레벨별 전투 수치는 서버 공식을 사용한다.
	player._temporary = true;
	player._experience = xp;
	player._location = { pose.map, Cell(pose), Dir(pose.facing) };
	const auto stats = PlayerStats::AtLevel(player.GetLevel());
	player.info.set_maxhp(stats.maxHp);
	player.info.set_hp(stats.maxHp);
	player.info.set_attack(stats.attack);
}

void UnityBridge::Receive(GameSessionRef session, BYTE* packet, int32 len)
{
	auto player = session->player.lock();
	auto room = session->gameRoom.lock();
	if (!player || !room || !session->IsConnected()) return;
	const auto now = GetTickCount64();
	const auto id = reinterpret_cast<PacketHeader*>(packet)->id;
	if (id == Move && len == 20)
	{
		UnityPose next;
		memcpy(&next, packet + 4, sizeof(next));
		if (!Valid(next) || next.woodi != pose.woodi) return;
		lastSeen = now;
		const auto cell = Cell(next);
		const auto& rooms = room->World().rooms;
		auto found = rooms.find(next.map);
		if (found == rooms.end() || cell.x >= VillageMap::Columns(next.map) || cell.y >= VillageMap::Rows(next.map)) return;
		auto destination = found->second;
		if (destination != room)
		{
			// Unity가 문 애니메이션을 끝낸 뒤 보낸 도착 맵을 기존 포털 배치표와 대조한다.
			bool linked = false;
			for (const auto& portal : VillageMap::Data().portals)
				if (portal.from == room->_map.id && portal.to == next.map &&
					abs(cell.x - portal.destX) <= 2 && abs(cell.y - portal.destY) <= 2)
					{ linked = true; break; }
			if (!linked && !(next.map == VillageMap::HeroHomeId && !fighting)) return;
			room->LeaveRoom(session);
			destination->AttachPlayer(session, player, cell);
		}
		pose = next;
		player->SetCellPos(cell);
		player->SetDir(Dir(next.facing));
		player->info.set_weapon(Protocol::GearItem(next.weapon));
		player->info.set_top(Protocol::GearItem(next.top));
		player->info.set_bottom(Protocol::GearItem(next.bottom));
		player->RefreshEquipmentStats();
		fighting = (packet[19] & 1) && destination->_map.monsters && destination->IsWalkable(cell, destination->World().clock.IsWinter());
		for (const auto& zone : destination->_map.safeZones)
			if (zone.Contains(cell.x, cell.y)) fighting = false;
		dodging = (packet[19] & 2) != 0;
		return;
	}
	if (id != Strike || len != 11 || !fighting || now < nextStrike) return;
	uint32 number;
	memcpy(&number, packet + 4, 4);
	const auto skill = Skills::Id(packet[8]);
	const int rank = packet[9];
	if (number <= lastAttack || packet[10] >= 4 || rank < 1 || rank > 3 ||
		(skill != Skills::Basic && skill != Skills::Punch && skill != Skills::Shot) ||
		!Skills::Compatible(skill, player->info.weapon())) return;
	if ((skill == Skills::Punch && now < punch) || (skill == Skills::Shot && now < shot)) return;
	lastAttack = number;
	nextStrike = now + 360;
	if (skill == Skills::Punch) punch = now + 1900;
	if (skill == Skills::Shot) shot = now + 2900;
	player->SetDir(Dir(packet[10]));
	const int range = skill == Skills::Basic ? (player->info.weapon() == Protocol::GEAR_BOW ? 5 : 1) : Skills::Range(skill);
	room->AttackInFront(*player, range, Skills::Power(skill, rank));
}

void UnityBridge::State(GameSession& session, const Protocol::S_World& state)
{
	Packet out;
	out.Put(uint8(state.result()));
	out.Put(uint8(state.visiting()));
	out.Put(uint8(state.players()));
	for (const char ch : state.code()) out.Put(ch);
	out.Send(session, WorldState);
}

void UnityBridge::Event(Player& player, uint8 kind, int amount, Vec2Int cell)
{
	Packet out;
	out.Put(kind);
	out.Put(amount);
	out.Put(uint8(cell.x));
	out.Put(uint8(cell.y));
	out.Send(*player.session, Combat);
}

void UnityBridge::Publish(GameWorld& world, PlayerRef owner)
{
	vector<PlayerRef> party{ owner };
	for (const auto& entry : world.rooms)
		for (const auto& item : entry.second->_players)
			if (item.second != owner) party.push_back(item.second);
	for (size_t slot = 0; slot < party.size(); ++slot)
	{
		auto player = party[slot];
		auto session = player->session;
		auto room = player->room.lock();
		if (!room || !session || !session->IsConnected()) continue;
		if (GetTickCount64() - session->unity.lastSeen > 15000)
		{
			session->Disconnect(L"Unity timeout");
			continue;
		}
		Packet out;
		out.Put(world.clock.Now());
		out.Put(world.clock.SummerStartDay());
		out.Put(uint8(slot));
		out.Put(uint8(party.size()));
		for (const auto& member : party)
		{
			auto data = member->session->unity.pose;
			const auto cell = member->GetCellPos();
			if (data.map != member->info.map_id() || !(Cell(data) == cell))
			{
				data.map = uint8(member->info.map_id());
				data.x = cell.x + .5f;
				data.y = -cell.y - .5f;
			}
			out.Put(data);
		}
		out.Put(uint8(room->_monsters.size()));
		for (const auto& item : room->_monsters)
		{
			const auto& info = item.second->info;
			out.Put(item.first);
			out.Put(uint8(info.posx()));
			out.Put(uint8(info.posy()));
			out.Put(uint8(info.dir()));
			out.Put(uint8(info.state()));
			out.Put(uint8(info.hp()));
		}
		out.Send(*session, Snapshot);
	}
}
