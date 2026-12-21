#pragma once
#include "TownResident.h"
#include "../Common/VillageMap.h"

// Draw the street on the roof background or on the movable window sprite.
// These poses never reserve cells or become dialogue targets in either map.
class RooftopResidents final : public SpriteActor
{
public:
	explicit RooftopResidents(VillageMap::Id map);
	void Apply(const Protocol::S_ResidentSteps& packet);
	void SetRaining(bool raining);
	void Tick() override;
	void Render(HDC dc) override;
	const RECT& StreetRect() const { return _view; }
	const std::vector<DWORD>& Depth() const { return _depth; }

private:
	void Draw(HDC dc, const TownResident& person, int offsetX, int offsetY) const;

	const RECT _view; // Main01 pixels covered by the depth image.
	bool _raining = false;
	std::map<uint32, TownResident> _walkers;
	std::vector<const TownResident*> _visible;
	std::vector<DWORD> _depth;
};
