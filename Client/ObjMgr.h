#pragma once

#include "GameObject.h"

class ObjMgr
{
	SING(ObjMgr)

public:
	template<typename T>
	T* AddObject()
	{
		// Objects created here belong to this registry, unlike Scene::SpawnObject.
		auto object = make_unique<T>();
		const int64 id = _idGenerator++;
		object->SetObjectID(id);
		T* result = object.get();
		_objects.emplace(id, std::move(object));
		return result;
	}

	void RemoveObject(int64 id)
	{
		_objects.erase(id);
	}

private:
	int64 _idGenerator = 1;
	unordered_map<int64, unique_ptr<GameObject>> _objects;
};

