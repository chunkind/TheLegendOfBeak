#pragma once
#include "../Common/Seasons.h"
#include "../Common/VillageMap.h"
#include <vector>

class Scene;
class Actor;
class SpriteActor;
class Sprite;

// Only the live map gets seasonal appearances. The shared sprites and
// editor templates keep their original pixels, pivots and collision data.
class SeasonScenery
{
public:
	SeasonScenery(Scene& scene, VillageMap::Id map);
	void Begin(Seasons::Season season);
	void Forget(Actor* actor);
	bool NeedsGround() const { return _ground && _season != Seasons::Season::Summer; }
	void PaintGround(DWORD* pixels);
	bool Drifting() const;

private:
	enum class Kind { Nature, Forest, Buildings, Props, Garden, House, Roof, RoofProps, Window };
	struct Prop
	{
		SpriteActor* actor;
		Sprite* original;
		Kind kind;
	};
	Sprite* Appearance(const Prop& prop) const;
	void Tracks(DWORD* pixels, int left, int top);

	struct Footstep { int x, y; bool across; uint64 time; };
	std::vector<Prop> _props;
	std::vector<Footstep> _steps;
	bool _ground, _town;
	Seasons::Season _season = Seasons::Season::Summer;
};
