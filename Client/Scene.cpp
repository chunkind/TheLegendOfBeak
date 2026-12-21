#include "pch.h"
#include "Scene.h"
#include "DayLighting.h"
#include "Actor.h"
#include "Creature.h"
#include "UI.h"
#include "SpriteActor.h"
#include "EventTrigger.h"

Scene::Scene()
{

}

Scene::~Scene()
{
	FlushRemovals();
	for (const auto& layer : _actors)
		for (Actor* actor : layer)
			delete actor;

	for (UI* ui : _uis)
		delete ui;
}

void Scene::FlushRemovals()
{
	for (Actor* actor : _removedActors)
		delete actor;
	_removedActors.clear();

	for (UI* ui : _removedUI)
		delete ui;
	_removedUI.clear();
}

void Scene::Init()
{
	for (const vector<Actor*>& actors : _actors)
		for (Actor* actor : actors)
			actor->BeginPlay();

	for (UI* ui : _uis)
		ui->BeginPlay();
}

void Scene::Update()
{
	// A tick can spawn objects or remove itself or a later entry in this snapshot.
	for (const auto actors : _actors)
		for (Actor* actor : actors)
			if (!_removedActors.contains(actor))
				actor->Tick();

	const auto views = _uis;
	for (UI* ui : views)
	{
		if (!_removedUI.contains(ui) && ui->IsVisible())
			ui->Tick();
	}

	FlushRemovals();
}

void Scene::Render(HDC hdc)
{
	RenderWorld(hdc);
	RenderUI(hdc);
}

void Scene::RenderWorld(HDC hdc, DayLighting* light)
{
	vector<Actor*>& actors = _actors[LAYER_OBJECT];
	std::stable_sort(actors.begin(), actors.end(), [](Actor* a, Actor* b)
		{
			if (a->GetDrawOrder() != b->GetDrawOrder())
				return a->GetDrawOrder() < b->GetDrawOrder();
			if (a->GetPos().y != b->GetPos().y)
				return a->GetPos().y < b->GetPos().y;

			// On the same row, draw scenery first regardless of approach direction.
			return dynamic_cast<SpriteActor*>(a) && !dynamic_cast<SpriteActor*>(b);
		});

	for (int layer = 0; layer < LAYER_MAXCOUNT; ++layer)
	{
		// Leave the labels, HUD and dialogue in their original palette.
		if (light && layer == LAYER_UI)
			light->Finish(hdc);

		// Draw world labels above the canopy but below dialogue and the HUD.
		if (layer == LAYER_EVENT)
			for (Actor* actor : _actors[LAYER_OBJECT])
				actor->RenderOverlay(hdc);

		for (Actor* actor : _actors[layer])
		{
			actor->Render(hdc);
			if (light && light->AtHome())
				light->AfterHomeActor(hdc, actor);
		}
		if (light && layer == LAYER_BACKGROUND)
			light->AfterGround(hdc);
	}
}

void Scene::RenderUI(HDC hdc)
{
	for (UI* ui : _uis)
	{
		if (ui->IsVisible())
			ui->Render(hdc);
	}
}

bool Scene::AddActor(Actor* actor)
{
	if (!actor || _removedActors.contains(actor))
		return false;

	auto& layer = _actors[actor->GetLayer()];
	if (std::find(layer.begin(), layer.end(), actor) != layer.end())
		return false;

	layer.push_back(actor);
	return true;
}

bool Scene::RemoveActor(Actor* actor)
{
	if (!actor || !std::erase(_actors[actor->GetLayer()], actor))
		return false;

	_removedActors.insert(actor);
	return true;
}

std::size_t Scene::GetActorCount() const
{
	std::size_t count = 0;
	for (const auto& layer : _actors)
		count += layer.size();
	return count;
}

void Scene::AddUI(UI* ui)
{
	if (ui && !_removedUI.contains(ui) && std::find(_uis.begin(), _uis.end(), ui) == _uis.end())
		_uis.push_back(ui);
}

void Scene::RemoveUI(UI* ui)
{
	if (ui && std::erase(_uis, ui))
		_removedUI.insert(ui);
}

Creature* Scene::GetCreatureAt(Vec2Int cellPos)
{
	if (cellPos.x < 0 || cellPos.y < 0)
		return nullptr;

	for (Actor* actor : _actors[LAYER_OBJECT])
	{
		// GameObjectType
		Creature* creature = dynamic_cast<Creature*>(actor);
		if (creature && creature->GetCellPos() == cellPos)
			return creature;
	}

	return nullptr;
}

EventTrigger* Scene::GetEventAt(Vec2Int cellPos)
{
	if (cellPos.x < 0 || cellPos.y < 0)
		return nullptr;

	for (Actor* actor : _actors[LAYER_EVENT])
	{
		EventTrigger* event = dynamic_cast<EventTrigger*>(actor);
		if (event && event->GetCellPos() == cellPos)
			return event;
	}

	return nullptr;
}

UI* Scene::GetUIByName(string name)
{
	for (UI* ui : _uis)
	{
		string itemName = ui->GetUIName();
		if (itemName == name) {
			return ui;
		}
	}
	return nullptr;
}
