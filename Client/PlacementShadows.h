#pragma once
#include "Actor.h"
#include "../Common/VillageMap.h"
#include <map>
#include <tuple>

class Sprite;
class SpriteActor;

// The shipped terrain already contains shadows. Only replace the parts whose owners moved.
class PlacementShadows final : public Actor
{
public:
	PlacementShadows(VillageMap::Id map, Sprite& ground);
	~PlacementShadows() override;
	void Bind(SpriteActor& prop, const std::wstring& sheet, int u, int v);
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
	std::wstring _folder;
	std::map<std::tuple<std::wstring, int, int>, RECT> _bounds;
	std::vector<Patch> _patches;
	bool _prepared = false;
	HDC _atlas = nullptr;
	HBITMAP _bitmap = nullptr;
};
