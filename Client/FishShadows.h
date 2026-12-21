#pragma once
#include "../Common/VillageMap.h"

class FishingUI;

// Screen-space poses for a single ground pass, before actors and fishing lines.
class FishShadows
{
public:
	explicit FishShadows(const VillageMap::MapInfo& map);
	void Prepare(uint64 worldMs, bool winter, const std::vector<const FishingUI*>& lines);
	bool Visible() const { return !_poses.empty(); }
	bool CopyRegions(HDC dst, HDC src) const;
	void Paint(DWORD* pixels) const;

private:
	struct Pool
	{
		int x, y, rx, ry;
		uint32 seed;
	};
	struct Pose
	{
		int x, y, length;
		double heading, beat;
		int opacity;
		RECT Bounds() const;
	};
	const VillageMap::MapInfo& _map;
	std::vector<Pool> _pools;
	std::vector<Pose> _poses;
	bool _winter = false;
	int _left = 0, _top = 0;
};
