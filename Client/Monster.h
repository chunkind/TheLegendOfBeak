#pragma once

#include "Creature.h"

class Monster : public Creature
{
	using Super = Creature;

public:
	Monster();

	enum class NameplateStyle { Normal, Aggressive, Boss };
	void SetNameplateStyle(NameplateStyle style) { _nameplateStyle = style; }

	void Tick() override;
	void RenderOverlay(HDC hdc) override;

	void StartPeck();
	void PlayHurt();

private:
	void TickMove() override;
	void TickSkill() override;
	void UpdateAnimation() override;

	Flipbook* _idle[4] = {};
	Flipbook* _move[4] = {};
	Flipbook* _peck[4] = {};
	Flipbook* _hurt[4] = {};
	Flipbook* _death[4] = {};

	// The current chicken pursues nearby players even before it takes a hit.
	NameplateStyle _nameplateStyle = NameplateStyle::Aggressive;
	float _hpBarHold = 0.f;
	bool _hurting = false;
	float _peckTime = 0.f;
};
