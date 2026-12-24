#pragma once
#include "Tilemap.h"
#include "../../Common/VillageMap.h"
#include <queue>

struct PQNode
{
	PQNode(int32 cost, Vec2Int pos) : cost(cost), pos(pos) {}

	bool operator<(const PQNode& other) const { return cost < other.cost; }
	bool operator>(const PQNode& other) const { return cost > other.cost; }

	int32 cost;
	Vec2Int pos;
};

class GameWorld;

class GameRoom : public enable_shared_from_this<GameRoom>
{
public:
	GameRoom(GameWorld& world, VillageMap::Id mapId);
	GameWorld& World() const { return _world; }
	virtual ~GameRoom();

	void Init();
	void Update();
	void RefreshResidentSchedule(double hour);
	void OnWorldTimeChanged(uint64 worldMs);

	void LeaveRoom(GameSessionRef session);
	GameObjectRef FindObject(uint64 id);
	GameRoomRef GetRoomRef() { return shared_from_this(); }

public:
	// PacketHandler
	void Handle_C_ResidentTalk(GameSessionRef session, const Protocol::C_ResidentTalk& pkt);
	void Handle_C_Move(GameSessionRef session, const Protocol::C_Move& pkt);
	void Handle_C_Attack(GameSessionRef session, const Protocol::C_Attack& pkt);
	void Handle_C_Attack_Arrow(GameSessionRef session, const Protocol::C_Attack_Arrow& pkt);
	void Handle_C_Skill(GameSessionRef session, const Protocol::C_Skill& pkt);
	void Handle_C_Equip(GameSessionRef session, const Protocol::C_Equip& pkt);
	void Handle_C_ArcadePlay(GameSessionRef session, const Protocol::C_ArcadePlay& pkt);
	void Handle_C_Aquarium(GameSessionRef session, const Protocol::C_Aquarium& pkt);
	void Handle_C_Fish(GameSessionRef session, const Protocol::C_Fish& pkt);
	void Handle_C_Buy(GameSessionRef session, const Protocol::C_Buy& pkt);
	void Handle_C_UseItem(GameSessionRef session, Protocol::C_UseItem& pkt);

public:
	void AddObject(GameObjectRef gameObject);
	void RemoveObject(uint64 id);
	// Returns true only for a killing blow.
	bool ResolveAttack(GameObject& attacker, const GameObjectRef& target, int32 bonusAttack = 0);
	void Broadcast(SendBufferRef& sendBuffer, GameSessionRef except = nullptr);

public:
	PlayerRef FindClosestPlayer(Vec2Int pos);
	bool FindPath(Vec2Int src, Vec2Int dest, vector<Vec2Int>& path, int32 maxDepth = 10);
	bool CanGo(Vec2Int cellPos);
	GameObjectRef GetGameObjectAt(Vec2Int cellPos);

private:
	friend class GameWorld;
	friend struct UnityBridge;
	map<uint64, map<uint64, bool>> _contributors;
	GameWorld& _world;
	void SpawnPlayer(GameSessionRef session, PlayerRef player);
	bool FindOpenCell(Vec2Int origin, Vec2Int& result, bool winter = false);
	void MarkPermanentLand();
	void ReturnToShore();
	VillageMap::Cells _permanentLand;
	void AttachPlayer(GameSessionRef session, PlayerRef player, Vec2Int spawn);
	void StartHomeDoor(PlayerRef player, const VillageMap::Portal& portal);
	void UpdateHomeDoor();
	void CrossPortal(PlayerRef player, const VillageMap::Portal& portal);
	map<uint64, VillageMap::Portal> _crossings;
	uint64 _doorStarted = 0;

	bool IsWalkable(Vec2Int pos, bool winter = false);
	void StartRest(PlayerRef player);
	bool ToggleBed(PlayerRef player);
	void UpdateBed(uint64 now);
	void ResetBed();
	void HealSleeper(PlayerRef player, int32 amount);
	void SendSleep(PlayerRef player, bool morning);
	bool CanSkipNight() const;

	void BroadcastHeal(const Player& player, int32 amount, GameSessionRef except = nullptr);
	MonsterRef AttackInFront(Player& player, int32 range, int32 bonusAttack, bool push);
	// Send a private update when a kill changes the level or save status.
	bool ResolvePlayerAttack(Player& attacker, const GameObjectRef& target, int32 bonusAttack = 0);

	struct FishLine
	{
		Protocol::S_Fish state;
		uint64 deadline = 0;

		// Never expose the pending reward in a map or late-join snapshot.
		Protocol::ITEM_TYPE species = Protocol::ITEM_TYPE_NONE;
		int lengthCm = 0;
		int bonusMandarinCm = 0;
		void DrawCatch(const Protocol::S_Weather& weather);
		void PairUp();
		Protocol::S_Fish Snapshot(uint64 now) const;
	};
	map<uint64, FishLine> _lines;
	void StartFishing(Player& player, Dir facing, Protocol::ITEM_TYPE bait);
	void UpdateFishing(uint64 now);
	void FinishFishing(uint64 id, Protocol::FishPhase phase = Protocol::FISH_STOPPED);
	void BroadcastLine(uint64 id, uint64 now);

	void SendAquarium(GameSessionRef session, Protocol::AquariumResult result);

	void InitMonsters();
	bool TrySpawnMonster();
	void UpdateMonsterRespawns();

	vector<Vec2Int> _monsterSpawnCells;
	std::queue<uint64> _monsterRespawnTimes;

	void InitResidents();
	void InitResidentHomes(double hour);
	void FinishNightJourneys(double hour = 0.0);
	void UpdateResidents(uint64 now, double hour);
	void SendResidents(GameSessionRef session);
	void BroadcastResidentSteps(const Protocol::S_ResidentSteps& steps);
	void EndResidentTalk(uint64 playerId, bool notify);
	bool ResidentCell(Vec2Int cell);

	struct Stop
	{
		Vec2Int cell;
		uint32 pauseMs;
	};

	enum class Journey { Patrol, GoingHome, Inside, Returning, Guest };

	struct Resident
	{
		Protocol::ResidentStep step;
		uint64 started = 0;
		uint64 ready = 0; // Conversation deadline while talker is set.
		uint64 talker = 0;
		uint32 walkMs = 0;
		bool faceFrontAtRest = false;
		vector<Stop> route;
		size_t index = 0;
		bool reverse = false;

		Journey journey = Journey::Patrol;
		Vec2Int doorstep{ -1, -1 }; // No commute without a linked entrance.
		vector<Vec2Int> path; // Next step last, separate from the daytime ring.
	};

	bool SetGuestVisible(uint32 id, bool visible, bool sleeping = false);
	bool UpdateJourney(Resident& r, uint64 now, double hour, Protocol::S_ResidentSteps& pkt);
	bool ResidentCanEnter(Vec2Int cell);
	bool PlanJourney(Resident& r, Vec2Int from, Vec2Int goal, bool occupiedEntrance = false);

	map<uint32, Resident> _residents;
	uint64 _nextResidentUpdate = 0;

	// Only the home map has a bed. The room's player list owns its occupant.
	weak_ptr<Player> _sleeper;
	Vec2Int _bedside;
	uint64 _nextBedHeal = 0;
	int32 _bedHealLeft = 0;
	uint64 _morningMs = 0; // Target in world time, only for voluntary overnight sleep.
	uint64 _skipAt = 0;    // Real-time deadline, zero while another player is active.

	const VillageMap::MapInfo& _map;
	map<uint64, PlayerRef> _players;
	map<uint64, MonsterRef> _monsters;
	map<uint64, EventTriggerRef> _eventTrigger;
	Tilemap _tilemap;
};
