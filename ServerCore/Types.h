#pragma once
#include <mutex>
#include <atomic>

#include <memory>
#include <condition_variable>
#ifdef __linux__
#include <cstdint>
using int8 = std::int8_t;
using int16 = std::int16_t;
using int32 = std::int32_t;
using int64 = std::int64_t;
using uint8 = std::uint8_t;
using uint16 = std::uint16_t;
using uint32 = std::uint32_t;
using uint64 = std::uint64_t;
#else
using int8 = __int8;
using int16 = __int16;
using int32 = __int32;
using int64 = __int64;
using uint8 = unsigned __int8;
using uint16 = unsigned __int16;
using uint32 = unsigned __int32;
using uint64 = unsigned __int64;
#endif

template<typename T>
using Atomic = std::atomic<T>;
using Mutex = std::mutex;
using CondVar = std::condition_variable;
using UniqueLock = std::unique_lock<std::mutex>;
using LockGuard = std::lock_guard<std::mutex>;

// shared_ptr
using IocpCoreRef = std::shared_ptr<class IocpCore>;
using IocpObjectRef = std::shared_ptr<class IocpObject>;
using SessionRef = std::shared_ptr<class Session>;
using PacketSessionRef = std::shared_ptr<class PacketSession>;
using ListenerRef = std::shared_ptr<class Listener>;
using ServerServiceRef = std::shared_ptr<class ServerService>;
using ClientServiceRef = std::shared_ptr<class ClientService>;
using SendBufferRef = std::shared_ptr<class SendBuffer>;

#define size16(val)		static_cast<int16>(sizeof(val))
#define size32(val)		static_cast<int32>(sizeof(val))
#define len16(arr)		static_cast<int16>(sizeof(arr)/sizeof(arr[0]))
#define len32(arr)		static_cast<int32>(sizeof(arr)/sizeof(arr[0]))

enum
{
	// IDs 1 and 17 are retired. Keep the remaining wire IDs stable.
	S_EnterGame = 2,
	C_EnterGame = 3,

	S_MyPlayer = 4,
	S_AddObject = 5,

	C_RemoveObject = 6,
	S_RemoveObject = 7,

	C_Move = 10,
	S_Move = 11,

	C_Attack = 12,
	S_Attack = 13,

	C_Attack_Arrow = 14,
	S_Attack_Arrow = 15,

	C_ObjectWeaponChange = 16,

	C_Buy = 18,
	S_Buy = 19,

	C_UseItem = 20,
	S_UseItem = 21,
	S_PlayerHeal = 22,
	S_BedHeal = 23,
	S_ResidentSteps = 24,
	C_ResidentTalk = 25,
	S_ResidentTalk = 26,
	S_HomeDoor = 27,
	C_ArcadePlay = 28,
	S_ArcadePlay = 29,
	S_MonsterReward = 30,
	S_LevelUp = 31,
	C_Equip = 32,
	S_Equipment = 33,
	C_Skill = 34,
	S_SkillState = 35,
	S_SkillCast = 36,
	S_Sleep = 37,
	C_DebugWorld = 38,
	S_DebugWorld = 39,
	C_CharacterPreview = 40,
	S_CharacterPreview = 41,
	S_Weather = 42,
	C_World = 43,
	S_World = 44,
	C_Fish = 45,
	S_Fish = 46,
	S_Catch = 47,
	C_Aquarium = 48,
	S_Aquarium = 49
};