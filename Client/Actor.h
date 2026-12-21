#pragma once

class Component;
class Collider;

class Actor : public enable_shared_from_this<Actor>
{
public:
	Actor();
	virtual ~Actor();

	virtual void BeginPlay();
	virtual void Tick();
	virtual void Render(HDC hdc);
	virtual void RenderOverlay(HDC) {}

	void SetPos(Vec2 pos) { _pos = pos; }
	Vec2 GetPos() const { return _pos; }

	void SetName(string name) { _name = name; }
	string GetName() { return _name; }

	void SetLayer(LAYER_TYPE layer) { _layer = layer; }
	LAYER_TYPE GetLayer() { return _layer; }

	// Visual priority within the object layer. Equal priorities keep the normal Y sort.
	void SetDrawOrder(int order) { _drawOrder = order; }
	int GetDrawOrder() const { return _drawOrder; }

	void AddComponent(Component* component);
	void RemoveComponent(Component* component);

	// OnCollisionEnter2D / OnCollisionExit2D
	virtual void OnComponentBeginOverlap(Collider* collider, Collider* other);
	virtual void OnComponentEndOverlap(Collider* collider, Collider* other);

protected:
	string _name = "";
	Vec2 _pos = { 0, 0 };
	Vec2 _destPos = { 0, 0 };
	LAYER_TYPE _layer = LAYER_OBJECT;
	int _drawOrder = 0;
	vector<unique_ptr<Component>> _components;
};

