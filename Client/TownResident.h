#pragma once
#include "SpriteActor.h"
#include <optional>
#include <utility>

// A resident is scenery for combat, but occupies cells while walking.
class TownResident final : public SpriteActor
{
public:
	TownResident(uint32 id, int column, Vec2Int home, Vec2Int pivot);
	TownResident(uint32 id, Vec2Int home, Vec2Int pivot, Sprite* pose, Sprite* portrait);
	void Apply(const Protocol::ResidentStep& step);
	void Tick() override;
	void Render(HDC hdc) override;

	uint32 GetId() const { return _id; }
	std::optional<std::pair<Vec2Int, Vec2Int>> ReservedCells() const;
	bool CanTalk() const { return !_ball; }
	bool IsSeated() const { return _seated; }
	int BubbleHeight() const { return _pivot.y + 11; }
	Sprite* Portrait() const { return _portrait; }
	Vec2Int TalkCell(Vec2Int from) const;

private:
	void UpdatePose();

	const uint32 _id;
	const bool _ball, _seated;
	SpriteActor _shadow;
	Sprite* _portrait = nullptr;
	Sprite* _frames[4][3] = {};
	Vec2Int _from, _to;
	Dir _dir = DIR_DOWN;
	uint64 _start = 0;
	uint32 _duration = 0;
};
