#pragma once
#include "Scene.h"
#include <type_traits>

class Actor;
class Creature;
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

	void LoadMap();
	void LoadTilemap();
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
	void Handle_S_AddObject(Protocol::S_AddObject& pkt);
	void Handle_S_RemoveObject(Protocol::S_RemoveObject& pkt);
	void Handle_S_Attack(Protocol::S_Attack& pkt);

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

	const int32 DESIRED_COUNT = 1;
	class TilemapActor* _tilemapActor = nullptr;
	//class ShopUI* _shopUI = nullptr;	// 소유는 Scene::_uis (Scene 소멸자에서 삭제)
	int32 _monsterCount = 0;
	bool isDebugger = false;
};

