#include "pch.h"
#include "GameSession.h"
#include "GameRoom.h"
#include "GameWorld.h"
#include "Player.h"
#include "Monster.h"
#include "../../Common/Equipment.h"
#include "../../Common/Fishing.h"
#include <cmath>
#include <random>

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

	// 입장과 기상 직후에는 마지막 수신 좌표보다 서버에서 배정한 칸이 우선한다.
	UnityPose WorldPose(Player& member)
	{
		auto data = member.session->unity.pose;
		const auto cell = member.GetCellPos();
		if (data.map != member.info.map_id() || !(Cell(data) == cell))
		{
			data.map = uint8(member.info.map_id());
			data.x = cell.x + .5f;
			data.y = -cell.y - .5f;
		}
		return data;
	}

	// Unity Overlap과 같은 30×32px. 두 패킷 사이에 상대를 완전히 지나친 경우도 검사한다.
	bool CrossesPlayer(const UnityPose& from, const UnityPose& to, const UnityPose& other)
	{
		constexpr float width = 30.f / 32.f;
		const float x = from.x - other.x, y = from.y - other.y;
		const float dx = to.x - from.x, dy = to.y - from.y;
		if (std::abs(x) < width && std::abs(y) < 1.f)
		{
			// 이미 겹친 경우 상대를 가로지르지 않고 멀어지는 이동은 허용한다.
			return x * dx < 0 || y * dy < 0;
		}
		float enter = 0, exit = 1;
		auto clip = [&](float offset, float delta, float limit)
		{
			if (delta == 0) return std::abs(offset) < limit;
			float a = (-limit - offset) / delta, b = (limit - offset) / delta;
			if (a > b) std::swap(a, b);
			enter = (std::max)(enter, a);
			exit = (std::min)(exit, b);
			return enter < exit;
		};
		return clip(x, dx, width) && clip(y, dy, 1.f);
	}

	void CorrectPosition(GameSession& session, const UnityPose& at)
	{
		Packet out;
		out.Put(at.map);
		out.Put(at.x);
		out.Put(at.y);
		out.Send(session, UnityBridge::PositionCorrection);
	}
}

bool UnityBridge::OverlapsPlayer(GameRoom& room, float x, float y)
{
	for (const auto& [id, member] : room._players)
	{
		if (!member->session->unity.active) continue;
		const auto other = WorldPose(*member);
		if (std::abs(x - other.x) < 30.f / 32.f &&
			std::abs(y - other.y) < 1.f) return true;
	}
	return false;
}

#include "UnityProgress.inl"

void UnityBridge::Enter(GameSessionRef session, BYTE* packet, int32 len)
{
	if (len != 27 && len != 27 + sizeof(UnityBag)) { session->Disconnect(L"Unity version"); return; }
	uint32 version;
	memcpy(&version, packet + 4, 4);
	memcpy(&pose, packet + 8, 15);
	memcpy(&xp, packet + 23, 4);
	triplePunch = version == 7;
	authority = version == 6 || triplePunch;
	if (authority && len == 27 + sizeof(UnityBag)) memcpy(&bag, packet + 27, sizeof(bag));
	if (xp > 10000000 || authority != (len != 27) || (authority && !ValidBag()) || (version < 1 || version > 7) || !Valid(pose))
	{
		session->Disconnect(L"Invalid Unity character");
		return;
	}
	angling = version >= 2;
	sharedWorld = version >= 3;
	playerEffects = version >= 4;
	bedSupport = version >= 5;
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
	player.info.set_hp(authority ? bag.hp : stats.maxHp);
	if (authority) { displayHp = bag.hp; displayMaxHp = stats.maxHp; player.info.set_money(bag.money); }
	player.info.set_attack(stats.attack);
}

void UnityBridge::Receive(GameSessionRef session, BYTE* packet, int32 len)
{
	auto player = session->player.lock();
	auto room = session->gameRoom.lock();
	if (!player || !room || !session->IsConnected()) return;
	const auto now = GetTickCount64();
	const auto id = reinterpret_cast<PacketHeader*>(packet)->id;
	if (authority && id == Progress && len == 13)
	{
		int a, b;
		memcpy(&a, packet + 5, 4);
		memcpy(&b, packet + 9, 4);
		int result = player->info.resting() || returningHome ? 0 : Execute(*player, *room, packet[4], a, b);
		Sync(*player, packet[4], result);
		return;
	}
	if (id == Bed && bedSupport && len == 5)
	{
		lastSeen = now;
		const bool lieDown = packet[4] != 0;
		if (room->_map.id != VillageMap::HeroHomeId || packet[4] > 1 ||
			(lieDown && (!displayHp || room->_lines.count(player->info.objectid()))))
		{
			BedReply(*player, Occupied);
			return;
		}
		if (lieDown != player->info.resting() && !room->ToggleBed(player))
		{
			BedReply(*player, lieDown ? Occupied : Rest);
			return;
		}
		BedReply(*player, !player->info.resting() ? Awake :
			room->_skipAt ? Skip : room->_morningMs ? Night : Rest);
		return;
	}
	if (player->info.resting())
	{
		// 누운 뒤 도착한 이동 패킷은 침대 점유를 풀지 않는다. 회복된 표시용 HP만 갱신한다.
		if (id == Move && len == (authority ? 30 : 28))
		{
			lastSeen = now;
			uint32 hp;
			memcpy(&hp, packet + 20, 4);
			if (!authority && hp <= displayMaxHp) displayHp = hp;
		}
		return;
	}
	if (id == Move && len == (authority ? 30 : playerEffects ? 28 : 20))
	{
		UnityPose next;
		memcpy(&next, packet + 4, sizeof(next));
		if (!Valid(next) || next.woodi != pose.woodi) return;
		lastSeen = now;
		if (authority && (!bag.hp || (returningHome && next.map != VillageMap::HeroHomeId))) return;
		auto cell = Cell(next);
		const auto& rooms = room->World().rooms;
		auto found = rooms.find(next.map);
		if (found == rooms.end() || cell.x >= VillageMap::Columns(next.map) || cell.y >= VillageMap::Rows(next.map)) return;
		auto destination = found->second;
		if (destination == room)
		{
			const auto from = WorldPose(*player);
			for (const auto& [otherId, other] : room->_players)
			{
				if (other == player || !CrossesPlayer(from, next, WorldPose(*other))) continue;
				next.x = from.x;
				next.y = from.y;
				cell = Cell(next);
				CorrectPosition(*session, next);
				break;
			}
		}
		else
		{
			// Unity가 문 애니메이션을 끝낸 뒤 보낸 도착 맵을 기존 포털 배치표와 대조한다.
			bool linked = false;
			for (const auto& portal : VillageMap::Data().portals)
				if (portal.from == room->_map.id && portal.to == next.map &&
					abs(cell.x - portal.destX) <= 2 && abs(cell.y - portal.destY) <= 2)
					{ linked = true; break; }
			if (!linked && !(next.map == VillageMap::HeroHomeId && (authority ? returningHome : !fighting))) return;
			// 출입구가 겹치면 도착 맵에서 가까운 빈 칸을 배정한다.
			if (OverlapsPlayer(*destination, next.x, next.y) &&
				destination->FindOpenCell(cell, cell, destination->World().clock.IsWinter()))
			{
				next.x = cell.x + .5f;
				next.y = -cell.y - .5f;
				CorrectPosition(*session, next);
			}
			returningHome = false;
			effectUntil = 0;
			room->LeaveRoom(session);
			destination->AttachPlayer(session, player, cell);
		}
		if (room == destination && !(player->GetCellPos() == cell))
			room->FinishFishing(player->info.objectid());
		if (authority)
		{
			door = packet[28];
			opening = packet[29];
			if (next.map != pose.map) paid = false;
		}
		if (next.map != pose.map || next.weapon != pose.weapon) jabTarget = 0;
		if (next.map != pose.map || next.weapon != pose.weapon || !(cell == Cell(pose))) combo = {};
		pose = next;
		player->SetCellPos(cell);
		player->SetDir(Dir(next.facing));
		player->info.set_weapon(Protocol::GearItem(next.weapon));
		player->info.set_top(Protocol::GearItem(next.top));
		player->info.set_bottom(Protocol::GearItem(next.bottom));
		player->RefreshEquipmentStats();
		fighting = (authority ? bag.hp > 0 : (packet[19] & 1)) && destination->_map.monsters && destination->IsWalkable(cell, destination->World().clock.IsWinter());
		for (const auto& zone : destination->_map.safeZones)
			if (zone.Contains(cell.x, cell.y)) fighting = false;
		if (!fighting) { jabTarget = 0; combo = {}; }
		if (authority) return;
		dodging = (packet[19] & 2) != 0;
		if (playerEffects)
		{
			uint32 hp, maxHp;
			memcpy(&hp, packet + 20, 4);
			memcpy(&maxHp, packet + 24, 4);
			if (hp <= maxHp && maxHp > 0 && maxHp <= 1000050)
			{
				displayHp = hp;
				displayMaxHp = maxHp;
			}
			healing = (packet[19] & 4) != 0;
		}
		return;
	}
	const auto playerId = player->info.objectid();
	if (authority && (!bag.hp || returningHome)) return;
	if (id == Talk && sharedWorld && len == 7 && packet[4] == room->_map.id)
	{
		Protocol::C_ResidentTalk request;
		request.set_resident_id(packet[5]);
		request.set_close(packet[6] != 0);
		room->Handle_C_ResidentTalk(session, request);
		return;
	}
	if (id == Fish && angling && len == (sharedWorld ? 10 : 11))
	{
		uint32 number;
		memcpy(&number, packet + 4, 4);
		const auto action = packet[8];
		auto it = room->_lines.find(playerId);
		if (action == Protocol::FISH_CAST)
		{
			if (it != room->_lines.end() || number <= cast || packet[9] >= 3) return;
			cast = number;
			phase = Protocol::FISH_NO_WATER;
			species = cm = 0;
			resultUntil = now + 2500;
			room->StartFishing(*player, Dir(pose.facing), Fishing::Baits[packet[9]]);
		}
		else if (number == cast && it != room->_lines.end() && action >= 2 && action <= 4)
		{
			Protocol::C_Fish request;
			request.set_cast_id(it->second.state.cast_id());
			request.set_action(Protocol::FishAction(action));
			room->Handle_C_Fish(session, request);
		}
		return;
	}
	if (room->_lines.count(playerId)) return;
	if (id != Strike || len != 11 || !fighting || now < nextStrike) return;
	uint32 number;
	memcpy(&number, packet + 4, 4);
	const auto skill = Skills::Id(packet[8]);
	const int rank = packet[9];
	if (number <= lastAttack || packet[10] >= 4 || rank < 1 || rank > 3 ||
		(skill != Skills::Basic && skill != Skills::Punch && skill != Skills::Shot) ||
		!Skills::Compatible(skill, player->info.weapon())) return;
	if ((skill == Skills::Punch && now < punch) || (skill == Skills::Shot && now < shot)) return;
	if (authority)
	{
		if (rank != bag.ranks[skill]) return;
		if (skill != Skills::Basic && (skill != armed || now > launch)) return;
		armed = 0;
	}
	lastAttack = number;
	nextStrike = now + 360;
	if (skill == Skills::Punch) punch = now + 1900;
	if (skill == Skills::Shot) shot = now + 2900;
	player->SetDir(Dir(packet[10]));
	const int range = skill == Skills::Basic ? (player->info.weapon() == Protocol::GEAR_BOW ? 5 : 1) : Skills::Range(skill);
	// 공격 번호는 승인 후 한 번만 바뀐다. 방향은 다음 이동 패킷에 덮이지 않게 발사 시점에 고정한다.
	const bool bow = player->info.weapon() == Protocol::GEAR_BOW;
	effect = uint8((packet[10] << 2) | (skill == Skills::Shot ? 2 : skill == Skills::Punch ? 3 : bow ? 1 : 0));
	effectUntil = now + 320;
	if (triplePunch && skill == Skills::Punch)
	{
		// 한 번 승인된 시전에서만 세 타격을 만들어 마나와 재사용 시간을 한 번만 적용한다.
		nextStrike = now + 680;
		combo = { now, 0, player->info.attack() + Skills::Power(skill, rank), packet[10], pose.weapon, 0 };
		TickCombo(*player, *room, now);
		return;
	}
	auto hit = room->AttackInFront(*player, range, Skills::Power(skill, rank), skill == Skills::Punch);
	// 빌드 7은 잽과 어퍼컷을 모두 기본 공격으로 보낸다. 직전 명중 뒤 800ms 입력과
	// 다음 타격까지의 준비 동작 180ms를 포함해 같은 개체에 대한 연속 타격만 인정한다.
	if (triplePunch) return;
	const auto previous = jabTarget;
	jabTarget = 0;
	if (!hit || bow || skill != Skills::Basic) return;
	if (previous == hit->info.objectid() && now <= jabUntil)
		hit->Stagger(550);
	else
	{
		jabTarget = hit->info.objectid();
		jabUntil = now + 980;
	}
}

void UnityBridge::TickCombo(Player& player, GameRoom& room, uint64 now)
{
	if (!combo.due || now < combo.due) return;
	auto strike = combo;
	combo = {};
	if (!fighting || !bag.hp || player.info.resting() || player.room.lock().get() != &room ||
		!player.session->IsConnected() || player.info.weapon() != strike.weapon ||
		player.info.dir() != Dir(strike.facing) || room._lines.count(player.info.objectid())) return;

	// 같은 적이 여전히 정면에 있을 때만 후속타를 허용한다. 처치 후 다른 적에게 옮겨가지 않는다.
	auto target = room.GetGameObjectAt(player.GetFrontCellPos());
	if (!target || (strike.stage && strike.target != target->info.objectid())) return;
	const int light = strike.damage * 3 / 10;
	const bool last = strike.stage == 2;
	const int damage = last ? strike.damage - light * 2 : light;
	auto hit = room.AttackInFront(player, 1, damage - player.info.attack(), last);
	if (!hit || last) return;
	hit->Stagger(300);
	strike.target = hit->info.objectid();
	strike.due = now + (strike.stage == 0 ? 180 : 240);
	++strike.stage;
	combo = strike;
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
	auto& u = player.session->unity;
	if (u.authority && kind == 3)
	{
		if (!u.bag.hp || GetTickCount64() < u.evade) return;
		u.bag.hp = (std::max)(0, u.bag.hp - amount);
		if (!u.bag.hp)
		{
			u.fighting = false;
			u.jabTarget = 0;
			u.combo = {};
			u.armed = 0;
			if (auto room = player.room.lock()) room->FinishFishing(player.info.objectid());
		}
		u.Sync(player);
	}
	if (u.authority && kind == 2)
	{
		u.bag.hp = player.info.hp();
		u.bag.money = player.info.money();
		u.bag.mp += player.info.maxhp() - int(u.displayMaxHp);
		u.Sync(player);
	}
	Packet out;
	out.Put(kind);
	out.Put(amount);
	out.Put(uint8(cell.x));
	out.Put(uint8(cell.y));
	out.Send(*player.session, Combat);
}

void UnityBridge::BedReply(Player& player, BedState state, uint32 amount)
{
	auto room = player.room.lock();
	if (!room || !player.session->IsConnected()) return;
	auto& u = player.session->unity;
	if (u.authority && (state == Sunrise || state == Recover))
	{
		int cap = player.info.maxhp();
		int gain = state == Sunrise ? cap + 50 : int(amount);
		u.bag.hp = (std::min)(cap, u.bag.hp + gain);
		u.bag.mp = (std::min)(cap+50, u.bag.mp + gain);
		u.Sync(player);
	}
	Packet out;
	out.Put(uint8(state));
	out.Put(amount);
	out.Put(room->World().clock.Now());
	out.Put(uint8(player.GetCellPos().x));
	out.Put(uint8(player.GetCellPos().y));
	out.Send(*player.session, Bed);
}

void UnityBridge::TalkReply(GameSession& session, uint32 id, bool active, bool busy)
{
	Packet out;
	auto room = session.gameRoom.lock();
	if (!room) return;
	out.Put(uint8(room->_map.id));
	out.Put(uint8(id));
	out.Put(uint8(active ? 1 : busy ? 2 : 0));
	out.Send(session, Talk);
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
			auto data = WorldPose(*member);
			if (member->info.resting())
			{
				data.facing = 1;
				data.column = 3;
				data.weapon = 0;
			}
			out.Put(data);
			if (!session->unity.angling) continue;
			// 같은 스냅샷의 캐릭터와 찌를 묶어 방문자가 나가도 슬롯이 뒤섞이지 않게 한다.
			const auto& sender = member->session->unity;
			const auto now = GetTickCount64();
			const auto it = room->_lines.find(member->info.objectid());
			const bool visible = data.map == room->_map.id && (member == player || sender.resultUntil > now);
			uint8 status = visible ? sender.phase : 0;
			uint8 x = 0, y = 0, flags = 0, shadow = 0;
			uint16 wait = 0, rise = 0, left = 0;
			if (it != room->_lines.end())
			{
				const auto& line = it->second;
				const auto& s = line.state;
				status = uint8(s.phase());
				x = uint8(s.x());
				y = uint8(s.y());
				flags = (s.ice() ? 1 : 0) | (s.together() ? 2 : 0);
				shadow = uint8(s.shadow_size());
				wait = uint16(s.wait_ms());
				rise = uint16(s.rise_ms());
				left = uint16(line.deadline > now ? line.deadline - now : 0);
			}
			out.Put(sender.cast);
			out.Put(status);
			out.Put(x);
			out.Put(y);
			out.Put(flags);
			out.Put(shadow);
			out.Put(wait);
			out.Put(rise);
			out.Put(left);
			out.Put(uint8(status == Protocol::FISH_CAUGHT ? sender.species : 0));
			out.Put(uint8(status == Protocol::FISH_CAUGHT ? sender.cm : 0));
			if (session->unity.playerEffects)
			{
				out.Put(uint64(member->info.objectid()));
				if (session->unity.authority) { out.Put(sender.door); out.Put(sender.opening); }
				out.Put(sender.displayHp);
				out.Put(sender.displayMaxHp);
				out.Put(uint8(((sender.authority ? now < sender.evade : sender.dodging) ? 2 : 0) | ((sender.authority ? now < sender.heal : sender.healing) ? 4 : 0) | (member->info.resting() ? 8 : 0)));
				out.Put(sender.lastAttack);
				out.Put(uint8(now < sender.effectUntil ? sender.effect : 0));
			}
		}
		if (session->unity.authority)
			for (auto& slotFish : owner->session->unity.bag.tank)
				for (int value : slotFish) out.Put(uint8(value));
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
		if (!session->unity.sharedWorld || !session->IsConnected()) continue;

		// 같은 월드의 날씨와 현재 보이는 주민을 한 번에 보낸다. 중간 입장도 별도 재생이 필요 없다.
		Packet scene;
		const auto& weather = world.weather.Current();
		scene.Put(uint16(weather.cloud_permille()));
		scene.Put(uint16(weather.intensity_permille()));
		scene.Put(uint8(weather.storm() ? 2 : weather.snow() ? 1 : 0));
		scene.Put(uint64(weather.lightning_ms()));
		const auto now = GetTickCount64();
		auto residents = [&](const GameRoom& area)
		{
			for (const auto& entry : area._residents)
			{
				const auto& r = entry.second;
				const auto& s = r.step;
				scene.Put(uint8(area._map.id));
				scene.Put(uint8(entry.first));
				scene.Put(uint8(s.x()));
				scene.Put(uint8(s.y()));
				scene.Put(uint8(s.to_x()));
				scene.Put(uint8(s.to_y()));
				scene.Put(uint8(s.dir()));
				scene.Put(uint8((s.hidden() ? 1 : 0) | (s.seated() ? 2 : 0) |
					(s.sleeping() ? 4 : 0) | (r.talker ? 8 : 0)));
				scene.Put(uint16(s.duration_ms()));
				scene.Put(uint16((std::min<uint64>)(now - r.started, s.duration_ms())));
			}
		};
		residents(*room);
		if (VillageMap::HasStreetView(room->_map.id))
			residents(*world.rooms.at(VillageMap::HillVillageId));
		scene.Send(*session, Environment);
	}
}
