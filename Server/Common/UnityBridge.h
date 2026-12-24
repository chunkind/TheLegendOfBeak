#pragma once

class GameWorld;
class GameRoom;
class GameSession;
class Player;

// 기존 IOCP 패킷 헤더를 공유한다. 각 바이트 위치는 Unity FriendSession의 순서와 같다.
#pragma pack(push, 1)
// 접속 시 기기 저장에서 한 번 초기화하고 이후에는 서버만 수정한다.
struct UnityBag
{
	int hp, mp, money, red, blue, rod, food;
	int bait[3], fish[6], raised[18], longest[6];
	uint32 catches[6];
	int tank[3][2], ranks[6];
	int64 fed;
};
static_assert(sizeof(UnityBag) == 240);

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
	enum : uint16 { Hello = 60, Move = 61, Strike = 62, Snapshot = 63, Combat = 64, WorldState = 65, Fish = 66, Environment = 67, Talk = 68, Bed = 69, Progress = 70, PositionCorrection = 71 };
	bool authority = false;
	bool triplePunch = false;
	bool boxing = false;
	// Unity 전용 동작 번호. 저장과 강화는 기존 주먹·회피 단계를 공유한다.
	enum : int { Hook = 7, Uppercut = 8, Sway = 9 };
	struct FollowUp
	{
		uint64 until = 0;
		uint8 skill = 0, rank = 0, facing = 0;
	} followUp;
	void CancelBoxing();
	void StrikeGlove(Player& player, GameRoom& room, const BYTE* packet, uint32 number, uint64 now);
	struct Combo
	{
		uint64 due = 0, target = 0;
		int damage = 0;
		uint8 facing = 0, weapon = 0, stage = 0;
	} combo;
	void TickCombo(Player& player, GameRoom& room, uint64 now);
	UnityBag bag{};
	// 기존 포션 타이머의 7번 칸과 훅의 번호가 겹치므로 별도로 관리한다.
	uint64 ready[Sway + 1]{}, potionReady[2]{}, evade = 0, heal = 0, launch = 0;
	int armed = 0, wins = 0, losses = 0;
	bool paid = false, returningHome = false;
	uint8 door = 0, opening = 0;
	bool ValidBag() const;
	void Sync(Player& player, uint8 op = 0, int result = 1);
	int Execute(Player& player, GameRoom& room, int op, int a, int b);
	bool active = false, fighting = false, dodging = false;
	UnityPose pose{};
	bool angling = false, sharedWorld = false;
	uint32 cast = 0;
	uint64 resultUntil = 0;
	uint8 phase = 0, species = 0, cm = 0;
	uint32 xp = 0, lastAttack = 0;
	// 6판부터 친구에게 표시할 체력도 서버에서 확정한 수치를 사용한다.
	enum BedState : uint8 { Awake, Rest, Night, Skip, Occupied, Sunrise, Recover };
	static void BedReply(Player& player, BedState state, uint32 amount = 0);
	bool bedSupport = false;
	bool playerEffects = false, healing = false;
	uint32 displayHp = 0, displayMaxHp = 0;
	uint8 effect = 0, swayMotion = 0;
	uint64 effectUntil = 0;
	uint64 jabTarget = 0, jabUntil = 0;
	uint64 nextStrike = 0, punch = 0, shot = 0, lastSeen = 0;

	void Enter(GameSessionRef session, BYTE* packet, int32 len);
	void Prepare(Player& player);
	static bool OverlapsPlayer(GameRoom& room, float x, float y);
	void Receive(GameSessionRef session, BYTE* packet, int32 len);
	void State(GameSession& session, const Protocol::S_World& state);
	static void TalkReply(GameSession& session, uint32 id, bool active, bool busy);
	static void Publish(GameWorld& world, PlayerRef owner);
	static void Event(Player& player, uint8 kind, int amount, Vec2Int cell);
};
