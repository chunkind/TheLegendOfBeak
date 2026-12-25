#include "pch.h"
#include "GameRoom.h"
#include "Player.h"
#include "Monster.h"
#include "GameSession.h"
#include "CoreUtil.h"
#include "EventTrigger.h"
#include "../../Common/PlayerStats.h"
#include "../../Common/Fishing.h"
#include "GameWorld.h"

#include <algorithm>
#include <random>

constexpr uint32 SleepMs = 3000;
constexpr uint64 MonsterRespawnMs = 10'000;

GameRoom::GameRoom(GameWorld& world, VillageMap::Id mapId) : _world(world), _map(VillageMap::Map(mapId))
{
}

GameRoom::~GameRoom()
{
}

void GameRoom::Init()
{
	VillageMap::LoadMap(_tilemap, _map.id);
	if (_map.ice.any()) MarkPermanentLand();
	if (_map.id == VillageMap::HeroHomeId)
		VillageMap::BedOffset(); // Snapshot the movable bed with the room's collision data.
	if (_map.id == VillageMap::Neuti95Id || !_map.residents.empty())
		InitResidents();
	if (VillageMap::HasYardGate(_map.id) || VillageMap::IsNeighborHome(_map.id))
		InitResidentHomes(DayClock::HourAt(_world.clock.Now()));
	InitMonsters();

	if (_map.merchantX < 0)
		return;

	EventTriggerRef event = GameObject::CreateEventTrigger();
	event->SetCellPos({ _map.merchantX, _map.MerchantEventY() });
	AddObject(event);
}

// A patch of dry ground surrounded by water is also unsafe when the ice
// melts. Flood from the permanent routes, ignoring temporary occupants.
void GameRoom::MarkPermanentLand()
{
	std::queue<Vec2Int> pending;
	auto visit = [&](Vec2Int cell) {
		const auto* tile = _tilemap.GetTileAt(cell);
		if (!tile || tile->value == 1) return;
		const int index = cell.y * VillageMap::Width + cell.x;
		if (_permanentLand[index]) return;
		_permanentLand.set(index);
		pending.push(cell);
	};
	const auto& world = VillageMap::Data();
	if (world.startMap == _map.id) visit({ world.spawnX, world.spawnY });
	for (const auto& portal : world.portals)
	{
		if (portal.from == _map.id) visit({ portal.x, portal.y });
		if (portal.to == _map.id) visit({ portal.destX, portal.destY });
	}
	if (pending.empty()) throw std::runtime_error("Ice map has no permanent landing");
	while (!pending.empty())
	{
		const auto cell = pending.front();
		pending.pop();
		visit({ cell.x - 1, cell.y });
		visit({ cell.x + 1, cell.y });
		visit({ cell.x, cell.y - 1 });
		visit({ cell.x, cell.y + 1 });
	}
}

void GameRoom::ReturnToShore()
{
	// Covers real midnight and debug calendar jumps. Sending a correction can
	// disconnect a recipient, so finish iterating the room before broadcasting.
	vector<PlayerRef> stranded;
	for (const auto& item : _players)
	{
		const auto& player = item.second;
		const auto cell = player->GetCellPos();
		if (!_permanentLand[cell.y * VillageMap::Width + cell.x])
			stranded.push_back(player);
	}
	for (const auto& player : stranded)
	{
		Vec2Int shore;
		if (player->room.lock().get() != this || !FindOpenCell(player->GetCellPos(), shore)) continue;
		FinishFishing(player->info.objectid());
		player->SetState(IDLE);
		player->SetCellPos(shore);
		const bool notify = player->FlushPosition(true);
		player->BroadcastMove();
		if (notify) player->SendSkillState();
		EndResidentTalk(player->info.objectid(), true);
	}
}

void GameRoom::InitMonsters()
{
	if (_map.monsters == 0)
		return;

	// Reuse the map's spawn area, but check current occupancy on every spawn.
	const auto size = _tilemap.GetMapSize();
	for (int y = 0; y < size.y; ++y)
	{
		for (int x = 0; x < size.x; ++x)
		{
			if (CanGo({ x, y }) && std::none_of(_map.noSpawn.begin(), _map.noSpawn.end(),
				[x, y](const auto& zone) { return zone.Contains(x, y); }))
				_monsterSpawnCells.emplace_back(x, y);
		}
	}
	for (int i = 0; i < _map.monsters; ++i)
		if (!TrySpawnMonster())
			throw std::runtime_error("Not enough monster spawn cells on map " + std::to_string(_map.id));
}

bool GameRoom::TrySpawnMonster()
{
	// Draw without replacement, stopping as soon as a free cell is found.
	static thread_local std::mt19937 rng{ std::random_device{}() };
	for (size_t n = _monsterSpawnCells.size(); n > 0; --n)
	{
		const auto index = std::uniform_int_distribution<size_t>(0, n - 1)(rng);
		std::swap(_monsterSpawnCells[index], _monsterSpawnCells[n - 1]);
		const auto cell = _monsterSpawnCells[n - 1];
		if (!CanGo(cell))
			continue;

		auto monster = GameObject::CreateMonster();
		monster->SetCellPos(cell);
		AddObject(monster);
		return true;
	}
	return false;
}

void GameRoom::UpdateMonsterRespawns()
{
	const uint64 now = ::GetTickCount64();
	while (!_monsterRespawnTimes.empty() && _monsterRespawnTimes.front() <= now)
	{
		if (!TrySpawnMonster())
		{
			// Every spawn cell is occupied. Keep all pending deaths and retry shortly.
			_monsterRespawnTimes.front() = now + 250;
			break;
		}
		_monsterRespawnTimes.pop();
	}
}

void GameRoom::Update()
{
	if (!_players.empty() && _map.ice.any() && !_world.clock.IsWinter())
		ReturnToShore();

	if (!_crossings.empty())
		UpdateHomeDoor();

	const auto now = ::GetTickCount64();
	if (!_lines.empty())
		UpdateFishing(now);

	if (!_residents.empty() && now >= _nextResidentUpdate)
		UpdateResidents(now, DayClock::HourAt(_world.clock.Now()));

	// Sending a heal may disconnect its recipient. Do this outside the player loop.
	if (_bedHealLeft > 0 || _morningMs)
		UpdateBed(now);

	vector<PlayerRef> saveNotifications, combos;
	for (auto& item : _players)
	{
		item.second->Update();
		const auto due = item.second->session->unity.combo.due;
		if (due && now >= due) combos.push_back(item.second);
		if (item.second->FlushPosition(false))
			saveNotifications.push_back(item.second);
	}
	// 피해 전송 시 연결이 해제될 수 있으므로 플레이어 순회가 끝난 뒤 처리한다.
	for (const auto& player : combos)
		if (auto session = player->session) session->unity.TickCombo(*player, *this, now);
	// Sending can disconnect a player and invalidate the room iterator.
	for (const auto& player : saveNotifications)
		player->SendSkillState();

	for (auto& item : _monsters)
	{
		item.second->Update();
	}

	for (auto& item : _eventTrigger)
	{
		item.second->Update();
	}

	if (!_monsterRespawnTimes.empty())
		UpdateMonsterRespawns();
}

void GameRoom::SpawnPlayer(GameSessionRef session, PlayerRef player)
{
	// Both a live defeat and an interrupted revival use the same destination.
	// Resolve the standing cell before publishing any room or character data.
	const auto& last = player->LastLocation();
	const bool defeated = player->info.hp() == 0;
	const auto room = _world.rooms.find(defeated ? VillageMap::HeroHomeId : last.mapId);
	Vec2Int spawn;
	if (room != _world.rooms.end())
	{
		auto& destination = *room->second;
		const auto bed = VillageMap::BedCell();
		Vec2Int origin = defeated ? Vec2Int{ bed.x + 2, bed.y } : last.cell;
		// 실내 축소 전의 저장 좌표가 사무실 밖이면 입구에서 이어간다.
		if (!defeated && last.mapId == VillageMap::ArcheryGymId &&
			(origin.x >= VillageMap::ArcheryOfficeWidth || origin.y >= VillageMap::ArcheryOfficeHeight))
			origin = { VillageMap::ArcheryOfficeWidth / 2, VillageMap::ArcheryOfficeHeight - 2 };
		if (destination.FindOpenCell(origin, spawn, _world.clock.IsWinter()))
		{
			player->SetDir(defeated ? DIR_LEFT : last.facing);
			destination.AttachPlayer(session, player, spawn);
			return;
		}
	}

	const auto& world = VillageMap::Data();
	auto& start = *_world.rooms.at(world.startMap);
	if (!start.FindOpenCell({ world.spawnX, world.spawnY }, spawn))
	{
		session->Disconnect(L"No available spawn cell");
		return;
	}
	player->SetDir(DIR_DOWN);
	start.AttachPlayer(session, player, spawn);
}

bool GameRoom::FindOpenCell(Vec2Int origin, Vec2Int& result, bool winter)
{
	// The shared tile grid is larger than the actual interiors. Check bounds
	// before doing arithmetic on coordinates from an older save.
	const int cols = VillageMap::Columns(_map.id), rows = VillageMap::Rows(_map.id);
	auto inside = [cols, rows](int x, int y) { return x >= 0 && x < cols && y >= 0 && y < rows; };
	if (!inside(origin.x, origin.y)) return false;

	const auto bed = VillageMap::BedCell();
	// Break ties in favor of the second interaction tile. A sleeper, a
	// returning player and a newly revived player must all be able to use it.
	if (VillageMap::IsBedside(_map.id, origin.x, origin.y) &&
		(!IsWalkable(origin) || GetGameObjectAt(origin)))
	{
		const Vec2Int other{ origin.x, origin.y == bed.y ? origin.y + 1 : origin.y - 1 };
		if (IsWalkable(other) && !GetGameObjectAt(other) && !UnityBridge::OverlapsPlayer(*this, other.x + .5f, -other.y - .5f))
		{
			result = other;
			return true;
		}
	}

	// Search in increasing Manhattan distance. Unlike monster spawns, the
	// player may resume at an entrance, staircase, shop counter or safe zone.
	const bool needLand = !winter && _map.ice.any();
	for (int radius = 0; radius < cols + rows; ++radius)
	{
		const int top = (std::max)(0, origin.y - radius);
		const int bottom = (std::min)(rows - 1, origin.y + radius);
		for (int y = top; y <= bottom; ++y)
		{
			const int dx = radius - abs(y - origin.y);
			for (int x : { origin.x - dx, origin.x + dx })
			{
				if (!inside(x, y)) continue;
				if (_map.id == VillageMap::HeroHomeId && x == bed.x && y == bed.y)
					continue;
				const Vec2Int cell{ x, y };
				if (needLand && !_permanentLand[y * VillageMap::Width + x]) continue;
				if (IsWalkable(cell, winter) && !GetGameObjectAt(cell) && !UnityBridge::OverlapsPlayer(*this, cell.x + .5f, -cell.y - .5f))
				{
					result = cell;
					return true;
				}
				if (dx == 0) break;
			}
		}
	}
	return false;
}

void GameRoom::AttachPlayer(GameSessionRef session, PlayerRef player, Vec2Int spawn)
{
	if (!session->IsConnected())
		return;

	session->gameRoom = GetRoomRef();
	session->player = player;
	player->session = session;
	player->info.set_map_id(_map.id);
	player->SetCellPos(spawn);
	player->SetState(IDLE);
	const bool revived = player->info.hp() == 0;
	uint32 experienceLost = 0;
	if (revived)
	{
		experienceLost = player->Revive();
		if (_map.id == VillageMap::HeroHomeId && _sleeper.expired())
			StartRest(player);
	}
	else
		player->FlushPosition(true);

	// The client needs the new map and local position before the room snapshot.
	{
		SendBufferRef sendBuffer = ServerPacketHandler::Make_S_MyPlayer(_world, *player, revived, experienceLost);
		session->Send(sendBuffer);
		if (_map.id == VillageMap::HeroHomeId)
			SendAquarium(session, Protocol::TANK_SNAPSHOT);
		player->SendSkillState();
	}
	// Include the current door pose for players joining in the middle of a swing.
	const auto age = ::GetTickCount64() - _doorStarted;
	if (_doorStarted && age < VillageMap::DoorEndMs)
	{
		Protocol::S_HomeDoor door;
		door.set_elapsed_ms(static_cast<uint32>(age));
		session->Send(ServerPacketHandler::MakeSendBuffer(door, S_HomeDoor));
	}
	// 모든 오브젝트 정보 전송
	{
		Protocol::S_AddObject pkt;

		for (auto& item : _players)
		{
			Protocol::ObjectInfo* info = pkt.add_objects();
			*info = item.second->info;
		}

		for (auto& item : _monsters)
		{
			Protocol::ObjectInfo* info = pkt.add_objects();
			*info = item.second->info;
		}

		for (auto& item : _eventTrigger)
		{
			Protocol::ObjectInfo* info = pkt.add_objects();
			*info = item.second->info;
		}

		SendBufferRef sendBuffer = ServerPacketHandler::Make_S_AddObject(pkt);
		session->Send(sendBuffer);
	}

	// The joining player is not in _players yet. Send active casts after their owners.
	for (const auto& entry : _lines)
	{
		if (!session->IsConnected()) return;
		auto snapshot = entry.second.Snapshot(::GetTickCount64());
		session->Send(ServerPacketHandler::MakeSendBuffer(snapshot, S_Fish));
	}

	if (session->IsConnected() && !_residents.empty())
		SendResidents(session);

	// The roof and its room only observe the street. Collision and dialogue stay local.
	if (session->IsConnected() && VillageMap::HasStreetView(_map.id))
	{
		const auto street = _world.rooms.find(VillageMap::HillVillageId);
		if (street != _world.rooms.end() && !street->second->_residents.empty())
			street->second->SendResidents(session);
	}

	// Sending the snapshot can disconnect the player synchronously.
	if (session->IsConnected())
		AddObject(player);
}

void GameRoom::LeaveRoom(GameSessionRef session)
{
	if (!session || session->gameRoom.lock().get() != this)
		return;

	auto player = session->player.lock();
	session->gameRoom.reset();
	session->player.reset();
	if (player)
	{
		player->FlushPosition(true);
		if (VillageMap::IsArcade(_map.id))
			player->LeaveArcade();
		RemoveObject(player->info.objectid());
	}
}

GameObjectRef GameRoom::FindObject(uint64 id)
{
	{
		auto findIt = _players.find(id);
		if (findIt != _players.end())
			return findIt->second;
	}
	{
		auto findIt = _monsters.find(id);
		if (findIt != _monsters.end())
			return findIt->second;
	}
	{
		auto findIt = _eventTrigger.find(id);
		if (findIt != _eventTrigger.end())
			return findIt->second;
	}

	return nullptr;
}

bool GameRoom::IsWalkable(Vec2Int pos, bool winter)
{
	const Tile* tile = _tilemap.GetTileAt(pos);
	if (!tile || (tile->value == 1 && !(winter && _map.IsIce(pos.x, pos.y))))
		return false;

	return (pos.x != _map.merchantX || pos.y != _map.merchantY) && !ResidentCell(pos);
}

void GameRoom::StartRest(PlayerRef player)
{
	_sleeper = player;
	_bedside = player->GetCellPos();
	_nextBedHeal = ::GetTickCount64() + 1000;
	_bedHealLeft = (std::max)(player->info.maxhp(), player->GetMaxMp());
	player->info.set_resting(true);
	const auto bed = VillageMap::BedCell();
	player->SetCellPos({ bed.x, bed.y });
}

bool GameRoom::ToggleBed(PlayerRef player)
{
	const auto pos = player->GetCellPos();
	if (!player->info.resting())
	{
		if (!VillageMap::IsBedside(_map.id, pos.x, pos.y) ||
			!_sleeper.expired() || player->info.hp() <= 0 ||
			player->info.state() == Protocol::OBJECT_STATE_TYPE_DEAD)
			return false;

		StartRest(player);
		// A revival uses StartRest directly and never advances the world clock.
		const auto world = _world.clock.Now();
		if (DayClock::IsNight(DayClock::HourAt(world)))
		{
			_morningMs = DayClock::NextMorning(world);
			_skipAt = CanSkipNight() ? ::GetTickCount64() + SleepMs : 0;
		}
	}
	else
	{
		const auto bed = VillageMap::BedCell();
		if (_sleeper.lock() != player || pos.x != bed.x || pos.y != bed.y)
			return false;

		// A player may have moved onto the bedside while the sleeper rested.
		Vec2Int arrival;
		if (!FindOpenCell(_bedside, arrival))
			return false;
		player->info.set_resting(false);
		ResetBed();
		player->SetCellPos(arrival);
	}

	player->SetState(IDLE);
	const bool notify = player->FlushPosition(true);
	player->BroadcastMove();
	if (_morningMs && !player->session->unity.bedSupport) SendSleep(player, false);
	if (notify) player->SendSkillState();
	return true;
}

void GameRoom::ResetBed()
{
	_sleeper.reset();
	_bedHealLeft = 0;
	_morningMs = 0;
	_skipAt = 0;
}

bool GameRoom::CanSkipNight() const
{
	// Only count characters in the world. A client on the title screen
	// does not share a running game yet.
	for (const auto& room : _world.rooms)
		if (room.second.get() != this && !room.second->_players.empty())
			return false;
	return _players.size() == 1;
}

void GameRoom::SendSleep(PlayerRef player, bool morning)
{
	if (player->session->unity.bedSupport)
	{
		if (!morning) UnityBridge::BedReply(*player, _skipAt ? UnityBridge::Skip : UnityBridge::Night);
		return;
	}
	Protocol::S_Sleep sleep;
	sleep.set_duration_ms(!morning && _skipAt ? SleepMs : 0);
	sleep.set_morning(morning);
	sleep.set_world_ms(_world.clock.Now());
	sleep.set_day_of_year(_world.clock.DayOfYear(sleep.world_ms()));
	*sleep.mutable_conditions() = _world.weather.Current();
	player->session->Send(ServerPacketHandler::MakeSendBuffer(sleep, S_Sleep));
}

void GameRoom::OnWorldTimeChanged(uint64 worldMs)
{
	// Only a voluntary overnight sleep has a sunrise deadline. A daytime
	// jump completes it through the normal wake path, without skipping again.
	if (!_morningMs)
		return;
	if (DayClock::IsNight(DayClock::HourAt(worldMs)))
		_morningMs = DayClock::NextMorning(worldMs);
	else
	{
		_morningMs = worldMs;
		UpdateBed(::GetTickCount64());
	}
}

void GameRoom::UpdateBed(uint64 now)
{
	auto player = _sleeper.lock();
	if (!player || player->info.hp() <= 0 || !player->session->IsConnected())
	{
		ResetBed();
		return;
	}

	if (_morningMs)
	{
		// Recheck even during the fade: another player can join or leave
		// between the bedtime request and the scheduled time change.
		const bool alone = CanSkipNight();
		const auto currentTime = _world.clock.Now();
		const bool sunrise = currentTime >= _morningMs;
		if (sunrise || (alone && _skipAt && now >= _skipAt))
		{
			// 자연 기상 시 클라이언트의 시계 오차가 개인 저장 시간에 누적되지 않도록 한다.
			const auto skippedMs = sunrise ? 0u : uint32(_morningMs - currentTime);
			if (!sunrise)
			{
				_world.clock.AdvanceTo(_morningMs);
				// Only one player can skip the night. SendSleep carries the new sky.
				_world.weather.Reset(_world.clock.Now(), _world.weather.Mode());
				// A night skipped during the evening walk must still end at home.
				for (auto& room : _world.rooms)
					if (VillageMap::HasYardGate(room.first))
						room.second->FinishNightJourneys();
			}
			_morningMs = _skipAt = 0;
			HealSleeper(player, (std::max)(player->info.maxhp(), player->GetMaxMp()));
			if (_sleeper.lock() != player) return;
			SendSleep(player, true);
			if (_sleeper.lock() == player && ToggleBed(player) && player->session->unity.bedSupport)
				UnityBridge::BedReply(*player, UnityBridge::Sunrise, skippedMs);
			return;
		}

		if (alone != (_skipAt != 0))
		{
			_skipAt = alone ? now + SleepMs : 0;
			SendSleep(player, false);
			if (_sleeper.lock() != player) return;
		}
	}

	if (!_bedHealLeft || now < _nextBedHeal)
		return;

	// Rest still recovers MP at full HP. The sleeper receives the same capped delta.
	const int32 amount = (std::min)(5, _bedHealLeft);
	_nextBedHeal += 1000;
	_bedHealLeft -= amount;
	HealSleeper(player, amount);
}

void GameRoom::HealSleeper(PlayerRef player, int32 amount)
{
	// 새 Unity 세션의 회복 수치는 BedReply에서 갱신하고 이전 버전에는 회복량을 보낸다.
	if (player->session->unity.bedSupport)
	{
		UnityBridge::BedReply(*player, UnityBridge::Recover, amount);
		return;
	}
	const auto hpBefore = player->info.hp();
	const bool wasUnavailable = player->SaveUnavailable();
	player->RecoverAtBed(amount);
	Protocol::S_BedHeal heal;
	heal.set_amount(amount);
	player->session->Send(ServerPacketHandler::MakeSendBuffer(heal, S_BedHeal));

	// Other players see the HP bar. Only the sleeper receives the combined HP/MP pulse.
	if (player->info.hp() > hpBefore && _players.size() > 1)
		BroadcastHeal(*player, player->info.hp() - hpBefore, player->session);
	if (wasUnavailable != player->SaveUnavailable()) player->SendSkillState();
}

void GameRoom::StartHomeDoor(PlayerRef player, const VillageMap::Portal& portal)
{
	using namespace VillageMap;
	const auto now = ::GetTickCount64();
	// Reversing a closing door starts at its current angle. Players walking
	// through together share the same opening, even from opposite sides.
	const auto age = now - _doorStarted;
	uint64 elapsed = 0;
	if (_doorStarted && age < DoorEndMs)
	{
		if (age <= DoorCloseMs)
			elapsed = (std::min<uint64>)(age, DoorOpenMs);
		else
			elapsed = (DoorEndMs - age) * DoorOpenMs / (DoorEndMs - DoorCloseMs);
	}
	auto& other = *_world.rooms.at(portal.to);
	_doorStarted = other._doorStarted = now - elapsed;
	_crossings.emplace(player->info.objectid(), portal);

	Protocol::S_HomeDoor door;
	door.set_elapsed_ms(static_cast<uint32>(elapsed));
	auto open = ServerPacketHandler::MakeSendBuffer(door, S_HomeDoor);
	Broadcast(open);
	other.Broadcast(open);
}

void GameRoom::UpdateHomeDoor()
{
	if (::GetTickCount64() - _doorStarted < VillageMap::DoorCrossMs)
		return;

	// Sending or transferring can remove other players. Iterate an independent batch.
	map<uint64, VillageMap::Portal> ready;
	ready.swap(_crossings);
	for (const auto& entry : ready)
	{
		auto it = _players.find(entry.first);
		if (it == _players.end())
			continue;
		auto player = it->second;
		const auto& portal = entry.second;
		const auto cell = player->GetCellPos();
		if (player->info.hp() > 0 && cell.x == portal.x && cell.y == portal.y)
			CrossPortal(player, portal);
		else
			player->session->Send(ServerPacketHandler::Make_S_Move(player->info));
	}
}

void GameRoom::CrossPortal(PlayerRef player, const VillageMap::Portal& portal)
{
	const auto session = player->session;
	const auto& destination = _world.rooms.at(portal.to);
	const Vec2Int entrance{ portal.destX, portal.destY };
	// Check occupancy at crossing time, after any door animation.
	const auto occupant = destination->GetGameObjectAt(entrance);
	const bool sharedLanding = VillageMap::IsSharedLanding(portal.to, entrance.x, entrance.y) &&
		occupant && occupant->info.objecttype() == Protocol::OBJECT_TYPE_PLAYER;
	if (!destination->IsWalkable(entrance) || (occupant && !sharedLanding))
	{
		session->Send(ServerPacketHandler::Make_S_Move(player->info));
		return;
	}

	if (destination.get() == this)
	{
		player->SetState(IDLE);
		player->SetCellPos(entrance);
		const bool notify = player->FlushPosition(true);
		player->BroadcastMove();
		if (notify) player->SendSkillState();
		EndResidentTalk(player->info.objectid(), true);
		return;
	}

	// Keep the same player, inventory and cooldowns on the IOCP dispatch thread.
	LeaveRoom(session);
	destination->AttachPlayer(session, player, entrance);
}

void GameRoom::Handle_C_Move(GameSessionRef session, const Protocol::C_Move& pkt)
{
	PlayerRef player = session->player.lock();
	if (!player || session->gameRoom.lock().get() != this)
		return;

	if (_crossings.count(player->info.objectid()))
		return;

	const auto& request = pkt.info();
	if (request.objectid() != player->info.objectid() || request.map_id() != _map.id)
	{
		session->Send(ServerPacketHandler::Make_S_Move(player->info));
		return;
	}

	const Vec2Int from = player->GetCellPos();
	const Vec2Int to{ request.posx(), request.posy() };
	if (_lines.count(player->info.objectid()))
	{
		if (request.state() == SKILL || (from.x == to.x && from.y == to.y && request.dir() == player->info.dir()))
			return;
		FinishFishing(player->info.objectid());
		if (!session->IsConnected()) return;
	}
	if (player->info.resting() || request.resting())
	{
		// Entering and leaving the bed are unpredicted same-cell requests.
		if (request.state() != IDLE || from.x != to.x || from.y != to.y ||
			player->info.resting() == request.resting() || !ToggleBed(player))
			session->Send(ServerPacketHandler::Make_S_Move(player->info));
		return;
	}

	if (request.state() == SKILL)
	{
		// A punch is a one-shot pose. Never move the player or persist it in room snapshots.
		if (to.x != from.x || to.y != from.y || player->info.hp() <= 0 || !Protocol::DIR_TYPE_IsValid(request.dir()))
			return;
		player->SetDir(request.dir());
		player->RecordPosition();
		player->SetState(IDLE);
		auto pose = player->info;
		pose.set_state(SKILL);
		auto swing = ServerPacketHandler::Make_S_Move(pose);
		Broadcast(swing, session);
		return;
	}

	if (const auto* portal = VillageMap::FindPortal(_map.id, from.x, from.y, to.x, to.y))
	{
		player->SetDir(player->GetLookAtDir(to));
		if (VillageMap::IsHomeDoor(*portal))
		{
			player->SetState(IDLE);
			StartHomeDoor(player, *portal);
		}
		else
			CrossPortal(player, *portal);
		return;
	}

	const bool onIce = _map.IsIce(to.x, to.y) && _world.clock.IsWinter();
	if (!Protocol::DIR_TYPE_IsValid(request.dir()) || !IsWalkable(to, onIce) ||
		abs(to.x - from.x) + abs(to.y - from.y) > 1 || (onIce && (from.x != to.x || from.y != to.y) && GetGameObjectAt(to)))
	{
		session->Send(ServerPacketHandler::Make_S_Move(player->info));
		return;
	}

	player->info.set_state(request.state());
	player->info.set_dir(request.dir());
	player->SetCellPos(to);
	player->RecordPosition();
	auto move = ServerPacketHandler::Make_S_Move(player->info);
	// A portal request waits for an answer. If the client's portal list is newer
	// than ours, acknowledge its unpredicted idle step even on ordinary ground.
	const bool needsAck = request.state() == IDLE && (to.x != from.x || to.y != from.y);
	Broadcast(move, needsAck ? nullptr : session);
	if (from.x != to.x || from.y != to.y)
	{
		if (VillageMap::IsArcade(_map.id))
			player->LeaveArcade();
		EndResidentTalk(player->info.objectid(), true);
	}
}

void GameRoom::Handle_C_Attack(GameSessionRef session, const Protocol::C_Attack& pkt)
{
	// Punches and arrow impacts share one damage path. Identity and damage come from the session.
	const auto attacker = session->player.lock();
	if (!attacker || attacker->info.resting() || session->gameRoom.lock().get() != this || attacker->info.hp() <= 0 ||
		attacker->info.objectid() != pkt.info().objectid() || attacker->info.attack() <= 0 ||
		_lines.count(attacker->info.objectid()))
		return;

	if (ResolvePlayerAttack(*attacker, FindObject(pkt.info().targetid())))
		attacker->SendSkillState();
}

bool GameRoom::ResolvePlayerAttack(Player& attacker, const GameObjectRef& target, int32 bonusAttack)
{
	if (attacker.session->unity.active && target && target->info.objecttype() == Protocol::OBJECT_TYPE_MONSTER)
	{
		// 사망 처리에서 개체가 즉시 제거되므로 처치 직전 참여자와 피해량을 확정한다.
		const auto id = target->info.objectid();
		const int before = target->info.hp();
		const bool killed = ResolveAttack(attacker, target, bonusAttack);
		const int damage = before - target->info.hp();
		if (damage <= 0) return false;
		auto& hits = _contributors[id];
		hits[attacker.info.objectid()] = true;
		UnityBridge::Event(attacker, 1, damage, target->GetCellPos());
		if (!killed) return false;
		vector<PlayerRef> earned;
		for (const auto& entry : _players)
			if (hits.count(entry.first) && entry.second->info.hp() > 0) earned.push_back(entry.second);
		_contributors.erase(id);
		for (const auto& member : earned)
		{
			member->GrantMonsterReward();
			UnityBridge::Event(*member, 2, 1, target->GetCellPos());
		}
		return true;
	}
	if (!ResolveAttack(attacker, target, bonusAttack) || target->info.objecttype() != Protocol::OBJECT_TYPE_MONSTER)
		return false;

	const auto previousLevel = attacker.GetLevel();
	const bool wasUnavailable = attacker.SaveUnavailable();
	auto reward = attacker.GrantMonsterReward();
	attacker.session->Send(ServerPacketHandler::MakeSendBuffer(reward, S_MonsterReward));
	if (attacker.GetLevel() == previousLevel)
		return wasUnavailable != attacker.SaveUnavailable();

	// The owner already receives the exact experience total.
	Protocol::S_LevelUp levelUp;
	levelUp.set_player_id(attacker.info.objectid());
	levelUp.set_level(attacker.GetLevel());
	auto update = ServerPacketHandler::MakeSendBuffer(levelUp, S_LevelUp);
	Broadcast(update, attacker.session);
	return true;
}

bool GameRoom::ResolveAttack(GameObject& attacker, const GameObjectRef& target, int32 bonusAttack)
{
	if (!target || target.get() == &attacker || target->info.hp() <= 0)
		return false;

	const bool monsterHit = attacker.info.objecttype() == Protocol::OBJECT_TYPE_MONSTER;
	if (target->info.objecttype() != Protocol::OBJECT_TYPE_PLAYER &&
		(monsterHit || target->info.objecttype() != Protocol::OBJECT_TYPE_MONSTER))
		return false;

	const auto victim = target->info.objecttype() == Protocol::OBJECT_TYPE_PLAYER ?
		static_pointer_cast<Player>(target) : nullptr;
	if (victim && (victim->room.lock().get() != this || victim->IsDodging()))
		return false;

	const int32 damage = (std::max)(1, attacker.info.attack() + bonusAttack - target->info.defence());
	const bool wasUnavailable = victim && victim->SaveUnavailable();
	if (victim)
	{
		if (victim->session->unity.active)
		{
			// 서버 방어력 적용 후 Unity 세션에서 회피, 잔여 체력과 사망을 확정한다.
			if (monsterHit && victim->session->unity.fighting && !victim->session->unity.dodging)
				UnityBridge::Event(*victim, 3, damage, victim->GetCellPos());
			return false;
		}
		victim->TakeDamage(damage);
		FinishFishing(victim->info.objectid());
	}
	else
		target->info.set_hp((std::max)(0, target->info.hp() - damage));
	if (target->info.hp() > 0)
	{
		auto hit = ServerPacketHandler::Make_S_Attack(target->info, monsterHit);
		Broadcast(hit);
		if (victim && wasUnavailable != victim->SaveUnavailable()) victim->SendSkillState();
		return false;
	}

	if (victim)
	{
		// LeaveRoom removes the victim only for observers. The owner keeps
		// the same session and character, including inventory and cooldowns.
		const auto session = victim->session;
		LeaveRoom(session);
		SpawnPlayer(session, victim);
	}
	else
		RemoveObject(target->info.objectid());
	return true;
}

void GameRoom::Handle_C_Attack_Arrow(GameSessionRef session, const Protocol::C_Attack_Arrow& pkt)
{
	const auto shooter = session->player.lock();
	if (!shooter || shooter->info.resting() || session->gameRoom.lock().get() != this || shooter->info.hp() <= 0 ||
		shooter->info.objectid() != pkt.info().objectid() || shooter->info.weapon() != Protocol::GEAR_BOW ||
		_lines.count(shooter->info.objectid()))
		return;

	// Release is visual only. The firing client already spawned its projectile.
	Protocol::S_Attack_Arrow shot;
	shot.mutable_info()->set_objectid(shooter->info.objectid());
	shot.mutable_info()->set_targetid(static_cast<uint64>(-1));
	auto release = ServerPacketHandler::Make_S_Attack_Arrow(shot);
	Broadcast(release, session);
}

MonsterRef GameRoom::AttackInFront(Player& player, int32 range, int32 bonusAttack, bool push)
{
	auto cell = player.GetCellPos();
	const auto step = player.GetFrontCellPos() - cell;
	const bool winter = _world.clock.IsWinter();
	for (int32 i = 0; i < range; ++i)
	{
		cell += step;
		if (!IsWalkable(cell, winter)) break;
		auto target = GetGameObjectAt(cell);
		if (!target) continue;
		if (target->info.objecttype() != Protocol::OBJECT_TYPE_MONSTER) break;

		const int before = target->info.hp();
		ResolvePlayerAttack(player, target, bonusAttack);
		if (target->info.hp() <= 0 || target->info.hp() >= before) break;
		auto monster = static_pointer_cast<Monster>(target);
		if (!push) return monster;

		// 몬스터 이동 규칙에 더해 칸 경계에 서 있는 Unity 플레이어의 실제 폭도 확인한다.
		const auto dest = cell + step;
		const auto blocker = GetGameObjectAt(dest);
		if (blocker && blocker->info.objecttype() == Protocol::OBJECT_TYPE_MONSTER)
		{
			static_pointer_cast<Monster>(blocker)->Stagger(500);
			monster->Stagger(500);
		}
		else if (CanGo(dest) && !UnityBridge::OverlapsPlayer(*this, dest.x + .5f, -dest.y - .5f))
		{
			monster->SetCellPos(dest);
			monster->Stagger(320);
		}
		else monster->Stagger(650);
		return monster;
	}
	return nullptr;
}

void GameRoom::Handle_C_Skill(GameSessionRef session, const Protocol::C_Skill& pkt)
{
	auto player = session->player.lock();
	if (!player || player->session != session || session->gameRoom.lock().get() != this ||
		player->room.lock().get() != this)
		return;

	const auto& info = player->info;
	if (info.hp() > 0 && !info.resting() && !_crossings.count(info.objectid()) &&
		pkt.skill() > Skills::Basic && pkt.skill() < Skills::Count)
	{
		const auto id = static_cast<Skills::Id>(pkt.skill());
		if (pkt.upgrade())
			player->TryUpgradeSkill(id);
		else if (!_lines.count(info.objectid()) && Protocol::DIR_TYPE_IsValid(pkt.dir()) && player->TryCastSkill(id))
		{
			player->SetDir(pkt.dir());
			player->RecordPosition();
			const int32 power = player->SkillPower(id);
			Protocol::S_SkillCast cast;
			cast.set_player_id(info.objectid());
			cast.set_skill(pkt.skill());
			cast.set_dir(info.dir());
			if (id == Skills::Dodge)
				cast.set_duration_ms(power);
			auto animation = ServerPacketHandler::MakeSendBuffer(cast, S_SkillCast);
			Broadcast(animation);

			if (id == Skills::Heal)
				BroadcastHeal(*player, power);
			else if (Skills::Range(id) > 0)
				AttackInFront(*player, Skills::Range(id), power, id == Skills::Punch);
		}
	}

	// Reconcile rejected requests too. A kill may have raised MP and earned a point.
	player->SendSkillState();
}

void GameRoom::Handle_C_Equip(GameSessionRef session, const Protocol::C_Equip& pkt)
{
	auto player = session->player.lock();
	if (!player || session->gameRoom.lock().get() != this || player->room.lock().get() != this)
		return;

	const bool wasUnavailable = player->SaveUnavailable();
	const bool changed = !_lines.count(player->info.objectid()) && player->TryEquip(pkt);
	const auto& info = player->info;
	Protocol::S_Equipment result;
	result.set_player_id(info.objectid());
	result.set_weapon(info.weapon());
	result.set_top(info.top());
	result.set_bottom(info.bottom());
	result.set_attack(info.attack());
	result.set_defence(info.defence());
	auto update = ServerPacketHandler::MakeSendBuffer(result, S_Equipment);
	if (changed)
		Broadcast(update);
	else
		session->Send(update);
	if (wasUnavailable != player->SaveUnavailable()) player->SendSkillState();
}

void GameRoom::Handle_C_ArcadePlay(GameSessionRef session, const Protocol::C_ArcadePlay& pkt)
{
	auto player = session->player.lock();
	if (!player || player->session != session || player->room.lock().get() != this)
		return;

	const bool wasUnavailable = player->SaveUnavailable();
	auto reply = player->PlayArcade(pkt);
	session->Send(ServerPacketHandler::MakeSendBuffer(reply, S_ArcadePlay));
	if (wasUnavailable != player->SaveUnavailable()) player->SendSkillState();
}

void GameRoom::Handle_C_Buy(GameSessionRef session, const Protocol::C_Buy& pkt)
{
	const auto player = session->player.lock();
	if (!player || player->session != session || player->room.lock().get() != this)
		return;

	const auto itemType = pkt.itemtype();
	const auto pos = player->GetCellPos();
	const bool wasUnavailable = player->SaveUnavailable();
	bool success = false;
	int32 salePrice = 0;
	if (player->info.hp() > 0 && !player->info.resting() && !_lines.count(player->info.objectid()))
	{
		const bool tackleShop = Fishing::AtShop(_map.id, pos.x, pos.y);
		if (pkt.sell())
		{
			if (tackleShop) salePrice = player->TrySellFish(itemType);
			success = salePrice > 0;
		}
		else if (Fishing::IsSupply(itemType) ? tackleShop :
			_map.merchantX >= 0 && (!VillageMap::IsMarket(_map.id) || _map.AtCounter(pos.x, pos.y)))
			success = player->TryBuy(itemType);
	}

	SendBufferRef sendBuffer = ServerPacketHandler::Make_S_Buy(success, itemType, *player, salePrice);
	session->Send(sendBuffer);
	if (wasUnavailable != player->SaveUnavailable()) player->SendSkillState();
}

void GameRoom::Handle_C_UseItem(GameSessionRef session, Protocol::C_UseItem& pkt)
{
	PlayerRef player = session->player.lock();
	if (player == nullptr)
		return;

	Protocol::ITEM_TYPE itemType = Protocol::ITEM_TYPE_NONE;
	const bool wasUnavailable = player->SaveUnavailable();
	const auto hpBefore = player->info.hp();
	const bool success = !player->info.resting() && player->TryUseItem(pkt.slotindex(), itemType);

	SendBufferRef sendBuffer = ServerPacketHandler::Make_S_UseItem(success, itemType, *player);
	session->Send(sendBuffer);

	if (player->info.hp() > hpBefore)
		BroadcastHeal(*player, player->info.hp() - hpBefore);
	if (wasUnavailable != player->SaveUnavailable()) player->SendSkillState();
}

void GameRoom::BroadcastHeal(const Player& player, int32 amount, GameSessionRef except)
{
	Protocol::S_PlayerHeal healing;
	healing.set_objectid(player.info.objectid());
	healing.set_amount(amount);
	auto update = ServerPacketHandler::MakeSendBuffer(healing, S_PlayerHeal);
	Broadcast(update, except);
}

void GameRoom::AddObject(GameObjectRef gameObject)
{
	uint64 id = gameObject->info.objectid();

	auto objectType = gameObject->info.objecttype();

	switch (objectType)
	{
	case Protocol::OBJECT_TYPE_PLAYER:
		_players[id] = static_pointer_cast<Player>(gameObject);
		break;
	case Protocol::OBJECT_TYPE_MONSTER:
		_monsters[id] = static_pointer_cast<Monster>(gameObject);
		break;
	case Protocol::OBJECT_TYPE_EVENT:
		_eventTrigger[id] = static_pointer_cast<EventTrigger>(gameObject);
		break;
	default:
		return;
	}

	gameObject->room = GetRoomRef();
	gameObject->info.set_map_id(_map.id);

	// 타겟 오브젝트 정보 전송
	{
		Protocol::S_AddObject pkt;

		Protocol::ObjectInfo* info = pkt.add_objects();
		*info = gameObject->info;

		SendBufferRef sendBuffer = ServerPacketHandler::Make_S_AddObject(pkt);
		auto entering = objectType == Protocol::OBJECT_TYPE_PLAYER ?
			static_pointer_cast<Player>(gameObject)->session : nullptr;
		Broadcast(sendBuffer, entering);
	}
}

void GameRoom::RemoveObject(uint64 id)
{
	GameObjectRef gameObject = FindObject(id);
	if (gameObject == nullptr)
		return;

	switch (gameObject->info.objecttype())
	{
	case Protocol::OBJECT_TYPE_PLAYER:
		if (gameObject->info.resting())
			ResetBed();
		_crossings.erase(id);
		_lines.erase(id); // S_RemoveObject clears the line for observers too.
		EndResidentTalk(id, false);
		for (auto& entry : _contributors) entry.second.erase(id);
		_players.erase(id);
		break;
	case Protocol::OBJECT_TYPE_MONSTER:
		if (gameObject->info.hp() == 0)
			_monsterRespawnTimes.push(::GetTickCount64() + MonsterRespawnMs);
		_monsters.erase(id);
		break;
	case Protocol::OBJECT_TYPE_EVENT:
		_eventTrigger.erase(id);
		break;
	default:
		return;
	}

	gameObject->room.reset();

	// 오브젝트 제거 전송
	{
		Protocol::S_RemoveObject pkt;
		pkt.add_ids(id);

		SendBufferRef sendBuffer = ServerPacketHandler::Make_S_RemoveObject(pkt);
		Broadcast(sendBuffer);
	}
}

void GameRoom::Broadcast(SendBufferRef& sendBuffer, GameSessionRef except)
{
	// Send can synchronously disconnect a player and remove it from _players.
	vector<GameSessionRef> recipients;
	recipients.reserve(_players.size());
	for (const auto& item : _players)
	{
		if (item.second->session != except)
			recipients.push_back(item.second->session);
	}

	for (const auto& session : recipients)
		session->Send(sendBuffer);
}

PlayerRef GameRoom::FindClosestPlayer(Vec2Int pos)
{
	int32 best = INT32_MAX;
	PlayerRef ret = nullptr;

	for (auto& item : _players)
	{
		PlayerRef player = item.second;
		if (player && (!player->session->unity.active || player->session->unity.fighting))
		{
			Vec2Int dir = pos - player->GetCellPos();
			const int32 dist = dir.LengthSquared();
			if (dist < best)
			{
				best = dist;
				ret = player;
			}
		}
	}

	return ret;
}

bool GameRoom::FindPath(Vec2Int src, Vec2Int dest, vector<Vec2Int>& path, int32 maxDepth /*= 10*/)
{
	int32 depth = abs(src.y - dest.y) + abs(src.x - dest.x);
	if (depth >= maxDepth)
		return false;

	priority_queue<PQNode, vector<PQNode>, greater<PQNode>> pq;
	map<Vec2Int, int32> best;
	map<Vec2Int, Vec2Int> parent;

	// 초기값
	{
		int32 cost = abs(dest.y - src.y) + abs(dest.x - src.x);

		pq.push(PQNode(cost, src));
		best[src] = cost;
		parent[src] = src;
	}

	Vec2Int front[4] =
	{
		{0, -1},
		{0, 1},
		{-1, 0},
		{1, 0},
	};

	bool found = false;

	while (pq.empty() == false)
	{
		// 제일 좋은 후보를 찾는다
		PQNode node = pq.top();
		pq.pop();

		// 더 짧은 경로를 뒤늦게 찾았다면 스킵
		if (best[node.pos] < node.cost)
			continue;

		// 목적지에 도착했으면 바로 종료
		if (node.pos == dest)
		{
			found = true;
			break;
		}

		// 방문
		for (int32 dir = 0; dir < 4; dir++)
		{
			Vec2Int nextPos = node.pos + front[dir];

			if (CanGo(nextPos) == false)
				continue;

			int32 depth = abs(src.y - nextPos.y) + abs(src.x - nextPos.x);
			if (depth >= maxDepth)
				continue;

			int32 cost = abs(dest.y - nextPos.y) + abs(dest.x - nextPos.x);
			int32 bestValue = best[nextPos];
			if (bestValue != 0)
			{
				// 다른 경로에서 더 빠른 길을 찾았으면 스킵
				if (bestValue <= cost)
					continue;
			}

			// 예약 진행
			best[nextPos] = cost;
			pq.push(PQNode(cost, nextPos));
			parent[nextPos] = node.pos;
		}
	}

	if (found == false)
	{
		int32 bestScore = INT32_MAX;

		for (auto& item : best)
		{
			Vec2Int pos = item.first;
			int32 score = item.second;

			// 동점이라면, 시작 위치에서 가장 덜 이동하는 방향으로
			if (bestScore == score)
			{
				int32 dist1 = abs(dest.x - src.x) + abs(dest.y - src.y);
				int32 dist2 = abs(pos.x - src.x) + abs(pos.y - src.y);
				if (dist1 > dist2)
					dest = pos;
			}
			else if (bestScore > score)
			{
				dest = pos;
				bestScore = score;
			}
		}
	}

	path.clear();
	Vec2Int pos = dest;

	while (true)
	{
		path.push_back(pos);

		// 시작점
		if (pos == parent[pos])
			break;

		pos = parent[pos];
	}

	std::reverse(path.begin(), path.end());
	return true;
}

bool GameRoom::CanGo(Vec2Int cellPos)
{
	// Monster pathfinding and spawning must leave all interaction cells accessible.
	if (!IsWalkable(cellPos))
		return false;
	const auto& world = VillageMap::Data();
	if (_map.id == world.startMap && cellPos.x == world.spawnX && cellPos.y == world.spawnY)
		return false;
	if (_map.AtCounter(cellPos.x, cellPos.y))
		return false;
	if (VillageMap::IsPortalCell(_map.id, cellPos.x, cellPos.y))
		return false;
	for (const auto& zone : _map.safeZones)
		if (zone.Contains(cellPos.x, cellPos.y))
			return false;

	return !GetGameObjectAt(cellPos);
}

GameObjectRef GameRoom::GetGameObjectAt(Vec2Int cellPos)
{
	for (auto& item : _players)
	{
		if (item.second->GetCellPos() == cellPos)
			return item.second;
	}

	for (auto& item : _monsters)
	{
		if (item.second->GetCellPos() == cellPos)
			return item.second;
	}

	return nullptr;
}
