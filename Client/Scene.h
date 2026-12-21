#pragma once

class Actor;
class DayLighting;
class Creature;
class EventTrigger;
class UI;

class Scene
{
public:
	Scene();
	virtual ~Scene();

	virtual void Init() abstract;
	virtual void Update() abstract;
	virtual void Render(HDC hdc) abstract;

	virtual bool AddActor(Actor* actor);
	virtual bool RemoveActor(Actor* actor);
	std::size_t GetActorCount() const;

	virtual void AddUI(UI* ui);
	virtual vector<UI*> GetAllUI() { return _uis; }
	virtual void RemoveUI(UI* ui);

	Creature* GetCreatureAt(Vec2Int cellPos);
	EventTrigger* GetEventAt(Vec2Int cellPos);

	UI* GetUIByName(string name);

protected:
	void RenderWorld(HDC hdc, DayLighting* light = nullptr);
	void RenderUI(HDC hdc);

public:
	vector<Actor*> _actors[LAYER_MAXCOUNT];
	vector<UI*> _uis;

private:
	// Removed objects stay alive until the current tick has unwound.
	void FlushRemovals();
	unordered_set<Actor*> _removedActors;
	unordered_set<UI*> _removedUI;
};

