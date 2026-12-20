#pragma once
#include "Actor.h"
#include "../Common/VillageMap.h"
#include <map>
#include <tuple>

class Sprite;
class MapFloor;
class SpriteActor;

// The shipped terrain already contains shadows. Reuse each original patch for added instances.
class PlacementShadows final : public Actor
{
public:
	PlacementShadows(VillageMap::Id map, Sprite& ground, MapFloor* floor);
	~PlacementShadows() override;
	void Bind(SpriteActor& prop, const std::wstring& sheet, int u, int v);
	void BindCopy(SpriteActor& copy, SpriteActor& source);
	void UnbindCopy(SpriteActor& copy);
	void Render(HDC dc) override;

private:
	struct Patch
	{
		SpriteActor* owner;
		Vec2 origin;
		RECT area;
		int u, v;
	};
	void Prepare();
	Sprite& _ground;
	MapFloor* _floor;
	std::wstring _folder;
	std::map<std::tuple<std::wstring, int, int>, RECT> _bounds;
	std::vector<Patch> _patches;
	std::map<SpriteActor*, std::size_t> _copies;
	bool _prepared = false;
	HDC _atlas = nullptr;
	HBITMAP _bitmap = nullptr;
};
