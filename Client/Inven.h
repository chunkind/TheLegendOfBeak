#pragma once

#include "Panel.h"

class Inven : public Panel
{
	using Super = Panel;
public:
	Inven();
	virtual ~Inven() override;

	virtual void BeginPlay() override;
	virtual void Tick() override;
	virtual void Render(HDC hdc) override;

public:
	void DefaultSetting();
	int HoveredSlot();
	void UseItem(int slot);
	void RenderCooldown(HDC dc, Protocol::ITEM_TYPE item, int x, int y) const;

public:
	virtual void SetPos(Vec2 pos) override;

private:
	// Next time (ms, GetTickCount64) each item type can be used again.
	unordered_map<int32, ULONGLONG> _useReadyTick;
};
