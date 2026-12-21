#pragma once
#include "SpriteActor.h"
#include "../Common/Seasons.h"
#include <optional>
#include <utility>

// A resident is scenery for combat, but occupies cells while walking.
class TownResident final : public SpriteActor
{
public:
	TownResident(uint32 id, int column, Vec2Int home, Vec2Int pivot);
	TownResident(uint32 id, Vec2Int home, Vec2Int pivot, Sprite* pose, Sprite* portrait);
	void Apply(const Protocol::ResidentStep& step);
	void SetRaining(bool raining);
	bool HasUmbrella() const { return _hasUmbrella; }
	static constexpr int UmbrellaWidth = 48, UmbrellaHeight = 72, UmbrellaTop = 20;
	void Tick() override;
	void Render(HDC hdc) override;
	void DrawAt(HDC dc, Vec2 screen) const;

	uint32 GetId() const { return _id; }
	std::optional<std::pair<Vec2Int, Vec2Int>> ReservedCells() const;
	bool IsSleeping() const { return _sleeping && !IsPlacementHidden(); }
	bool CanTalk() const { return !_ball && !_sleeping && !IsPlacementHidden(); }
	bool IsFixed() const { return _fixed; }
	bool IsSeated() const { return _seated; }
	int BubbleHeight() const { return _pivot.y + 11 + (HasUmbrella() ? UmbrellaTop + 2 : 0); }
	Sprite* Portrait() const { return _portrait; }
	Vec2Int TalkCell(Vec2Int from) const;

private:
	void UpdatePose();
	void UpdateSleepPose();
	bool RefreshOutfit();

	const uint32 _id;
	const bool _ball, _fixed;
	bool _seated;
	const Vec2Int _seatPivot;
	SpriteActor _shadow, _umbrella;
	bool _hasUmbrella = false;
	bool _sleeping = false;
	Sprite* _sleepFrames[2] = {};
	Sprite* _rainFrames[4][3] = {};
	Sprite* _portrait = nullptr;
	Sprite* _frames[4][3] = {};
	Sprite* _outfitFrames[4][3] = {};
	Seasons::Season _outfit = Seasons::Season::Summer;
	Vec2Int _from, _to;
	Dir _dir = DIR_DOWN;
	uint64 _start = 0;
	uint32 _duration = 0;
};
