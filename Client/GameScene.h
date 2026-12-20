#pragma once
#include "Scene.h"
#include "GameMenuUI.h"
#include "QuickSlots.h"
#include "ResidentDialogue.h"
#include "ArcadeRps.h"
#include "../Common/VillageMap.h"
#include <memory>
#include <optional>
#include <type_traits>

class Actor;
class Creature;
class TownResident;
class HomeDoor;
class MyPlayer;
class GameObject;
class UI;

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

	bool CanGo(Vec2Int cellPos);
	Vec2 ConvertPos(Vec2Int cellPos);
	void ToggleDebugger();

	//class ShopUI* GetShopUI() { return _shopUI; }

private:
	struct DebugGrid;
	std::unique_ptr<DebugGrid> _debugGrid;
	void RenderDebugger(HDC hdc);
	void RenderDebugGrid(HDC hdc, std::optional<Vec2Int> mouseCell);
	std::optional<Vec2Int> GetMouseCell() const;
	bool CanEnterCell(Vec2Int cellPos, Creature* occupant) const;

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

	VillageMap::Id _mapId = 0;
	class TilemapActor* _tilemapActor = nullptr;
	//class ShopUI* _shopUI = nullptr;	// 소유는 Scene::_uis (Scene 소멸자에서 삭제)
	bool isDebugger = false;
};

