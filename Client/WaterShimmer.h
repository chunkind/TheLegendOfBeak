#pragma once
#include "Actor.h"

class Sprite;
class MapFloor;

// One background actor owns the visible reflections for the entire map.
class WaterShimmer final : public Actor
{
public:
	WaterShimmer(Sprite& ground, MapFloor* floor);
	~WaterShimmer() override;
	void SetSun(double light, uint64 worldMs);
	void PaintIce(DWORD* pixels) const;
	static bool Swimmable(DWORD pixel, bool winter);
	void Render(HDC dc) override;

private:
	struct Ripple
	{
		int x, y, row;
		float phase, frequency;
	};
	std::vector<Ripple> _ripples;
	struct WaterTile
	{
		int x, y;
		bool distant;
	};
	std::vector<WaterTile> _tiles;
	double _seconds = 0, _sun = 0;
	HDC _sheet = nullptr;
	HBITMAP _bitmap = nullptr;
};
