#include "pch.h"
#include "GameWorld.h"
#include "GameRoom.h"
#include "GameSession.h"
#include "Player.h"
#include "../../Common/CharacterSave.h"
#ifdef __linux__
#include <sys/random.h>
#else
#include <bcrypt.h>

#pragma comment(lib, "bcrypt.lib")
#endif

namespace
{
	constexpr uint32 Capacity = 8;
	// One entry per connected character, including guests. Never send this
	// registry's keys, profile IDs or a host's invitation to the other guests.
	map<uint64, unique_ptr<GameWorld>> worlds;
}

GameWorld::GameWorld(const PlayerRef& host, const std::wstring& key, bool existing)
	: clock(key, existing), weather(clock), _host(host)
{
	for (const auto& info : VillageMap::Data().maps)
	{
		auto room = make_shared<GameRoom>(*this, info.id);
		rooms.emplace(info.id, room);
		room->Init();
	}
}

void GameWorld::Enter(const GameSessionRef& session, const Protocol::C_EnterGame& request)
{
	auto player = GameObject::CreatePlayer();
	player->info.set_character(request.character());
	const bool existing = !session->unity.active && player->LoadProgress(request.profile_id());
	if (session->unity.active) session->unity.Prepare(*player);
	// An unavailable character lease must never open or overwrite the owner's
	// calendar. Keep the existing unsaved solo fallback for such connections.
	const auto key = session->unity.active || player->SaveUnavailable() ? std::wstring{} :
		CharacterSave::Key(request.profile_id(), request.character());
	try
	{
		auto& home = worlds[player->info.objectid()];
		home.reset(new GameWorld(player, key, existing));
		home->rooms.at(VillageMap::Data().startMap)->SpawnPlayer(session, player);
		if (session->IsConnected())
			home->SendState(player, player->SaveUnavailable() ? Protocol::WORLD_UNAVAILABLE : Protocol::WORLD_OK, false);
	}
	catch (const std::exception& error)
	{
		cerr << "World initialization failed: " << error.what() << endl;
		session->Disconnect(L"Cannot load world");
		worlds.erase(player->info.objectid());
	}
}

GameWorld* GameWorld::ByCode(const std::string& code)
{
	if (code.size() != 8 || code.find_first_not_of("0123456789") != std::string::npos)
		return nullptr;
	for (const auto& entry : worlds)
		if (entry.second->_code == code) return entry.second.get();
	return nullptr;
}

bool GameWorld::OpenInvitation()
{
	for (int attempt = 0; attempt < 10; ++attempt)
	{
		uint32 value;
#ifdef __linux__
		if (::getrandom(&value, sizeof(value), 0) != sizeof(value))
#else
		if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&value), sizeof(value), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
#endif
			return false;
		if (value >= 4'200'000'000u) continue;
		auto code = std::to_string(100'000'000u + value % 100'000'000u).substr(1);
		if (!ByCode(code))
		{
			_code = std::move(code);
			return true;
		}
	}
	return false;
}

uint32 GameWorld::Count() const
{
	uint32 count = 0;
	for (const auto& room : rooms)
		count += static_cast<uint32>(room.second->_players.size());
	return count;
}

void GameWorld::SendState(const PlayerRef& player, Protocol::WorldResult result, bool response, uint32 incoming) const
{
	const auto host = _host.lock();
	if (!host) return;
	Protocol::S_World state;
	state.set_visiting(host != player);
	if (host == player) state.set_code(_code);
	state.set_players(Count() + incoming);
	state.set_capacity(Capacity);
	state.set_host(host->info.character());
	state.set_result(result);
	state.set_response(response);
	if (player->session->unity.active) player->session->unity.State(*player->session, state);
	else player->session->Send(ServerPacketHandler::MakeSendBuffer(state, S_World));
}

Protocol::WorldResult GameWorld::Join(const PlayerRef& player, const std::string& code)
{
	if (Count() != 1) return Protocol::WORLD_BUSY;
	const auto now = ::GetTickCount64();
	if (now < _retryAfter) return Protocol::WORLD_RETRY;
	auto* target = ByCode(code);
	const auto host = target ? target->_host.lock() : nullptr;
	const auto room = host ? host->room.lock() : nullptr;
	if (host && host->session && host->session->unity.active != player->session->unity.active) return Protocol::WORLD_INVALID;
	if (!room || target == this || &room->World() != target || !host->session->IsConnected())
	{
		if (++_failedJoins >= 5)
		{
			_failedJoins = 0;
			_retryAfter = now + 10'000;
			return Protocol::WORLD_RETRY;
		}
		return Protocol::WORLD_INVALID;
	}
	if (target->Count() >= Capacity) return Protocol::WORLD_FULL;
	// Both heroes are taller than a tile. Prefer a side-by-side landing
	// when it leaves the doorway clear, then use the usual safe spawn search.
	auto origin = host->GetCellPos();
	const bool winter = target->clock.IsWinter();
	for (const int dx : { 1, -1 })
	{
		const Vec2Int side{ origin.x + dx, origin.y };
		if (!VillageMap::IsPortalCell(host->info.map_id(), side.x, side.y) &&
			room->IsWalkable(side, winter) && !room->GetGameObjectAt(side))
		{
			origin = side;
			break;
		}
	}
	Vec2Int spawn;
	if (!room->FindOpenCell(origin, spawn, winter))
		return Protocol::WORLD_BUSY;

	// Resolve the landing first. Only a successful transfer closes our own
	// invitation. Keep the actual player object, gear, bag and skill timers.
	const auto session = player->session;
	player->FlushPosition(true);
	if (player->SaveUnavailable()) return Protocol::WORLD_UNAVAILABLE;
	_failedJoins = 0;
	_code.clear();
	player->room.lock()->LeaveRoom(session);
	player->SetVisiting(true);
	player->info.set_resting(false);
	target->SendState(player, Protocol::WORLD_OK, true, 1);
	room->AttachPlayer(session, player, spawn);
	return Protocol::WORLD_OK;
}

void GameWorld::ReturnHome(const PlayerRef& player, bool hostLeft)
{
	auto& home = *worlds.at(player->info.objectid());
	const auto session = player->session;
	player->room.lock()->LeaveRoom(session);
	player->info.set_resting(false);
	player->SetVisiting(false);
	home._lastCount = 1;
	home.SendState(player, hostLeft ? Protocol::WORLD_HOST_LEFT : Protocol::WORLD_OK, !hostLeft, 1);
	home.rooms.at(VillageMap::Data().startMap)->SpawnPlayer(session, player);
}

void GameWorld::Handle(const GameSessionRef& session, const Protocol::C_World& request)
{
	auto player = session->player.lock();
	if (!player || !session->IsConnected() || player->session != session) return;
	const auto host = _host.lock();
	if (!host || !host->session->IsConnected()) return; // UpdateAll takes guests home.
	auto result = Protocol::WORLD_OK;
	if (request.action() == Protocol::WORLD_RETURN && host != player)
	{
		ReturnHome(player, false);
		return;
	}
	if (host != player)
		result = Protocol::WORLD_BUSY;
	else if (request.action() == Protocol::WORLD_CLOSE)
		_code.clear();
	else if (player->SaveUnavailable())
		result = Protocol::WORLD_UNAVAILABLE;
	else if (request.action() == Protocol::WORLD_OPEN)
	{
		if (!OpenInvitation()) result = Protocol::WORLD_UNAVAILABLE;
	}
	else if (request.action() == Protocol::WORLD_JOIN)
	{
		result = Join(player, request.code());
		if (result == Protocol::WORLD_OK) return;
	}
	else
		result = Protocol::WORLD_INVALID;
	SendState(player, result, true);
}

void GameWorld::Update()
{
	if (weather.Update())
	{
		auto packet = ServerPacketHandler::MakeSendBuffer(weather.Current(), S_Weather);
		for (const auto& entry : rooms) entry.second->Broadcast(packet);
	}
	for (const auto& entry : rooms) entry.second->Update();
	const auto tick = ::GetTickCount64();
	if (tick >= _nextUnity)
	{
		_nextUnity = tick + 80;
		auto owner = Host();
		if (owner && owner->session && owner->session->unity.active && !owner->IsVisiting())
			UnityBridge::Publish(*this, owner);
	}

	// Map changes keep the same head count. Notify only for joins and exits,
	// after the complete transfer, including a guest's abrupt disconnect.
	const auto count = Count();
	if (count == _lastCount) return;
	_lastCount = count;
	vector<PlayerRef> recipients;
	for (const auto& entry : rooms)
		for (const auto& item : entry.second->_players)
			recipients.push_back(item.second);
	for (const auto& player : recipients)
		SendState(player, Protocol::WORLD_OK, false);
}

void GameWorld::UpdateAll()
{
	// A send may synchronously call OnDisconnected. Only retire a world here,
	// outside packet handlers, after its owner's room has detached the player.
	for (auto it = worlds.begin(); it != worlds.end(); )
	{
		auto& world = *it->second;
		const auto host = world._host.lock();
		if (host && host->session && host->session->IsConnected())
		{
			world.Update();
			++it;
			continue;
		}

		world._code.clear();
		vector<PlayerRef> guests;
		for (const auto& entry : world.rooms)
			for (const auto& item : entry.second->_players)
				guests.push_back(item.second);
		for (const auto& guest : guests)
			if (guest->session->IsConnected()) world.ReturnHome(guest, true);
		it = worlds.erase(it);
	}
}

void GameWorld::Clear()
{
	worlds.clear();
}
