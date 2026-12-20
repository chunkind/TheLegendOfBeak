#pragma once
#include "Actor.h"

class Sprite;

// One background actor owns the visible reflections for the entire map.
class WaterShimmer final : public Actor
{
public:
	explicit WaterShimmer(Sprite& ground);
	~WaterShimmer() override;
	void Tick() override;
	void Render(HDC dc) override;

private:
	struct Ripple
	{
		int x, y, row;
		float phase, frequency;
	};
	std::vector<Ripple> _ripples;
	double _seconds = 0;
	HDC _sheet = nullptr;
	HBITMAP _bitmap = nullptr;
};
