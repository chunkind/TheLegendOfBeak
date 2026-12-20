#pragma once
#include "Scene.h"
#include "GameMenuUI.h"
#include "QuickSlots.h"
#include "ResidentDialogue.h"
#include "ArcadeRps.h"
#include "../Common/VillageMap.h"
#include <type_traits>

class Actor;
class Creature;
class TownResident;
class HomeDoor;
class MyPlayer;
class Player;
class GameObject;
class UI;

struct PQNode
{
	PQNode(int32 cost, Vec2Int pos) : cost(cost), pos(pos) {}

	bool operator<(const PQNode& other) const { return cost < other.cost; }
	bool operator>(const PQNode& other) const { return cost > other.cost; }

	int32 cost;
	Vec2Int pos;
};

class GameScene : public Scene
{
	using Super = Scene;
public:
	GameScene();
	virtual ~GameScene() override;

	virtual void PreLoad(HWND hwnd);
	virtual void Init() override;
	virtual void Update() override;
	virtual void Render(HDC hdc) override;

	virtual bool AddActor(Actor* actor) override;
	virtual bool RemoveActor(Actor* actor) override;

	void LoadMap(VillageMap::Id map, bool revived = false, uint32 experienceLost = 0);
	VillageMap::Id GetMapId() const { return _mapId; }
	void LoadUI();

	void RenderDebugger(HDC hdc);

	template<typename T>
	T* SpawnObject(Vec2Int pos)
	{
		auto isGameObject = std::is_convertible_v<T*, GameObject*>;
		assert(isGameObject);

		T* ret = new T();
		ret->SetCellPos(pos, true);
		AddActor(ret);

		ret->BeginPlay();

		return ret;
	}

	template<typename T>
	T* SpawnObjectAtRandomPos()
	{
		Vec2Int randPos = GetRandomEmptyCellPos();
		return SpawnObject<T>(randPos);
	}

public:
	bool TryInteract(MyPlayer& player);
	bool IsTalking() const { return _dialogue.IsTalking(); }
	void Handle_S_ArcadePlay(const Protocol::S_ArcadePlay& pkt) { _arcade.OnPlay(pkt); }
	void Handle_S_ResidentTalk(const Protocol::S_ResidentTalk& pkt) { _dialogue.OnReply(pkt); }
	void SyncHomeDoor(uint32 elapsedMs);
	void Handle_S_ResidentSteps(const Protocol::S_ResidentSteps& pkt);
	void Handle_S_AddObject(Protocol::S_AddObject& pkt);
	void Handle_S_RemoveObject(Protocol::S_RemoveObject& pkt);
	void Handle_S_Attack(Protocol::S_Attack& pkt);
	void Handle_S_SkillState(const Protocol::S_SkillState& pkt, const std::wstring& bindingsPath);
	void Handle_S_MonsterReward(const Protocol::S_MonsterReward& pkt);

public:
	GameObject* GetObject(uint64 id);

	Player* FindClosestPlayer(Vec2Int pos);
	bool FindPath(Vec2Int src, Vec2Int dest, vector<Vec2Int>& path, int32 maxDepth = 10);
	bool CanGo(Vec2Int cellPos);
	Vec2 ConvertPos(Vec2Int cellPos);
	Vec2Int GetRandomEmptyCellPos();
	GameObject* GetGameObjectAt(Vec2Int cellPos);
	void ToggleDebugger();
	bool IsDebuggerVisible() const { return isDebugger; }

	//class ShopUI* GetShopUI() { return _shopUI; }

private:
	void TickMonsterSpawn();
	void RenderBedHint(HDC hdc);
	void RenderTravelHint(HDC hdc);
	void RenderMonsterReward(HDC hdc);
	uint64 _reviveUntil = 0;
	uint32 _reviveExperienceLost = 0;
	uint64 _rewardUntil = 0;
	uint32 _rewardExperience = 0;
	uint32 _rewardLevel = 0;
	uint32 _levelsGained = 0;
	int32 _rewardMoney = 0;

	struct Interaction
	{
		TownResident* resident = nullptr;
		EventTrigger* shop = nullptr;
		Vec2Int cell;
		bool machine = false;
	};
	Interaction NearbyInteraction(MyPlayer& player);
	void RenderInteraction(HDC dc);

	HomeDoor* _door = nullptr; // Owned by Scene.
	ResidentDialogue _dialogue;
	ArcadeRps _arcade;
	GameMenuUI _menu;
	QuickSlots _quickSlots;
	bool _bindingsLoaded = false;
	bool _progressUnavailable = false;
	MyPlayer* QuickSlotPlayer() const;
	map<uint32, TownResident*> _residents; // Owned by Scene.

	const int32 DESIRED_COUNT = 1;
	VillageMap::Id _mapId = 0;
	class TilemapActor* _tilemapActor = nullptr;
	//class ShopUI* _shopUI = nullptr;	// 소유는 Scene::_uis (Scene 소멸자에서 삭제)
	int32 _monsterCount = 0;
	bool isDebugger = false;
};

