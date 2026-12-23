#pragma once
#include "../../Common/VillageMap.h"
#include "WorldClock.h"
#include "WorldWeather.h"

// Owned by the single IOCP dispatch loop. Rooms and all cross-map references
// belong to one character's world, including while its owner is visiting.
class GameWorld
{
public:
	static void Enter(const GameSessionRef& session, const Protocol::C_EnterGame& request);
	static void UpdateAll();
	static void Clear();

	void Handle(const GameSessionRef& session, const Protocol::C_World& request);

	PlayerRef Host() const { return _host.lock(); }
	WorldClock clock;
	WorldWeather weather;
	map<VillageMap::Id, GameRoomRef> rooms;

private:
	GameWorld(const PlayerRef& host, const std::wstring& key, bool existing);
	GameWorld(const GameWorld&) = delete;
	GameWorld& operator=(const GameWorld&) = delete;

	static GameWorld* ByCode(const std::string& code);
	bool OpenInvitation();
	Protocol::WorldResult Join(const PlayerRef& player, const std::string& code);
	void ReturnHome(const PlayerRef& player, bool hostLeft);
	uint32 Count() const;
	void SendState(const PlayerRef& player, Protocol::WorldResult result, bool response, uint32 incoming = 0) const;
	void Update();

	weak_ptr<Player> _host;
	std::string _code;
	uint64 _nextUnity = 0;
	uint32 _lastCount = 1;
	uint32 _failedJoins = 0;
	uint64 _retryAfter = 0;
};
