#pragma once

class Actor;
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

	virtual void AddActor(Actor* actor);
	virtual void RemoveActor(Actor* actor);

	virtual void AddUI(UI* ui);
	virtual vector<UI*> GetAllUI() { return _uis; }
	virtual void RemoveUI(UI* ui);

	Creature* GetCreatureAt(Vec2Int cellPos);
	EventTrigger* GetEventAt(Vec2Int cellPos);

	UI* GetUIByName(string name);

public:
	vector<Actor*> _actors[LAYER_MAXCOUNT];
	vector<UI*> _uis;
};

