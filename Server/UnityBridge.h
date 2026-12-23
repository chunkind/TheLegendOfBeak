#pragma once

class GameWorld;
class GameSession;
class Player;

// 기존 IOCP 패킷 헤더를 공유한다. 각 바이트 위치는 Unity FriendSession의 순서와 같다.
#pragma pack(push, 1)
struct UnityPose
{
	uint8 map, woodi;
	float x, y;
	uint8 facing, column, weapon, top, bottom;
};
#pragma pack(pop)
static_assert(sizeof(UnityPose) == 15);

struct UnityBridge
{
	enum : uint16 { Hello = 60, Move = 61, Strike = 62, Snapshot = 63, Combat = 64, WorldState = 65, Fish = 66, Environment = 67, Talk = 68, Bed = 69 };
	bool active = false, fighting = false, dodging = false;
	UnityPose pose{};
	bool angling = false, sharedWorld = false;
	uint32 cast = 0;
	uint64 resultUntil = 0;
	uint8 phase = 0, species = 0, cm = 0;
	uint32 xp = 0, lastAttack = 0;
	// 표시용 체력은 Unity 개인 저장본에서 받는다. 서버 전투 판정에는 사용하지 않는다.
	enum BedState : uint8 { Awake, Rest, Night, Skip, Occupied, Sunrise, Recover };
	static void BedReply(Player& player, BedState state, uint32 amount = 0);
	bool bedSupport = false;
	bool playerEffects = false, healing = false;
	uint32 displayHp = 0, displayMaxHp = 0;
	uint8 effect = 0;
	uint64 effectUntil = 0;
	uint64 nextStrike = 0, punch = 0, shot = 0, lastSeen = 0;

	void Enter(GameSessionRef session, BYTE* packet, int32 len);
	void Prepare(Player& player);
	void Receive(GameSessionRef session, BYTE* packet, int32 len);
	void State(GameSession& session, const Protocol::S_World& state);
	static void TalkReply(GameSession& session, uint32 id, bool active, bool busy);
	static void Publish(GameWorld& world, PlayerRef owner);
	static void Event(Player& player, uint8 kind, int amount, Vec2Int cell);
};
