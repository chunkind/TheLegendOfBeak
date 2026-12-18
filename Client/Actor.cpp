#include "pch.h"
#include "Actor.h"
#include "Component.h"

Actor::Actor()
{

}

Actor::~Actor() = default;

void Actor::BeginPlay()
{
	for (const auto& component : _components)
	{
		component->BeginPlay();
	}
}

void Actor::Tick()
{
	for (const auto& component : _components)
	{
		component->TickComponent();
	}
}

void Actor::Render(HDC hdc)
{
	for (const auto& component : _components)
	{
		component->Render(hdc);
	}
}

void Actor::AddComponent(Component* component)
{
	if (!component || component->GetOwner())
		return;

	component->SetOwner(this);
	_components.emplace_back(component);
}

void Actor::RemoveComponent(Component* component)
{
	std::erase_if(_components, [component](const auto& entry) { return entry.get() == component; });
}

void Actor::OnComponentBeginOverlap(Collider* collider, Collider* other)
{

}

void Actor::OnComponentEndOverlap(Collider* collider, Collider* other)
{

}
