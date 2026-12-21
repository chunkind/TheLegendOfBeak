#include "pch.h"
#include "FishShadows.h"
#include "FishingUI.h"
#include "SceneMgr.h"
#include "WaterShimmer.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace
{
	constexpr int Cell = VillageMap::CellSize;
	constexpr double Turn = 6.283185307179586;

	bool OnScreen(int x, int y, int margin)
	{
		return x >= -margin && x < GWinSizeX+margin && y >= -margin && y < GWinSizeY+margin;
	}

	// IsIce is the hand-checked, season-independent open-water mask.
	int Run(const VillageMap::MapInfo& map, int x, int y, int dx, int dy)
	{
		int n = 0;
		while (n < 3 && map.IsIce(x+dx*(n+1),y+dy*(n+1))) ++n;
		return n;
	}

	double Smooth(double u)
	{
		u = std::clamp(u,0.,1.);
		return u*u*(3.-2.*u);
	}

	// Approach through the longest channel, arc around the float, then strike.
	// Narrow streams and inside bends need a much smaller turn on the bank side.
	struct Approach
	{
		int dx = 1, dy = 0, cells = 0;
		double turnX, shift, turnY;
		int side;

		Approach(const VillageMap::MapInfo& map, const Protocol::S_Fish& cast)
		{
			const int x = cast.x(), y = cast.y();
			constexpr int axis[]{ 1,0,-1,0 };
			for (int i=0; i<4; ++i)
			{
				const int k = (i+int(cast.cast_id()%4))%4;
				const int u = axis[k], v = axis[(k+1)%4];
				const int n = Run(map,x,y,u,v);
				if (n > cells) { dx = u; dy = v; cells = n; }
			}
			const bool behind = map.IsIce(x-dx,y-dy);
			const bool above = map.IsIce(x-dy,y+dx);
			const bool below = map.IsIce(x+dy,y-dx);
			turnX = behind ? 22. : 12.;
			shift = behind ? 0. : 14.;
			turnY = above && below ? 21. : 8.;
			side = cast.cast_id() % 2 ? 1 : -1;
		}

		struct Offset { double x, y; };
		Offset At(double t) const
		{
			const double enter = 1. - Smooth(t/.55);
			const double strike = 1. - Smooth((t-.79)/.21);
			const double angle = -.65 + 5.15*Smooth((t-.18)/.89);
			const double a = (shift+turnX*std::cos(angle))*strike;
			const double b = side*turnY*std::sin(angle)*strike*(1.-enter);
			const double along = a + (cells*Cell-a)*enter;
			return { along*dx - b*dy, along*dy + b*dx };
		}
	};

	DWORD Tint(DWORD color, DWORD ink, int alpha)
	{
		const DWORD bg = 256-alpha;
		const DWORD rb = ((color&0xff00ff)*bg+(ink&0xff00ff)*alpha) >> 8;
		const DWORD g = ((color&0xff00)*bg+(ink&0xff00)*alpha) >> 8;
		return (rb&0xff00ff) | (g&0xff00);
	}
}

FishShadows::FishShadows(const VillageMap::MapInfo& map) : _map(map)
{
	if (map.ice.none()) return;
	// Populate a few loops along the river, independent of camera and visit order.
	std::mt19937 rng(1995u + map.id);
	const int cols = VillageMap::Columns(map.id), rows = VillageMap::Rows(map.id);
	for (int y=0; y<rows; ++y)
	for (int x=0; x<cols; ++x)
	{
		if (!map.IsIce(x,y) || rng()%7) continue;
		const int west = Run(map,x,y,-1,0), east = Run(map,x,y,1,0);
		const int north = Run(map,x,y,0,-1), south = Run(map,x,y,0,1);
		if ((std::max)(west+east,north+south) < 2) continue;
		const bool horizontal = west+east >= north+south;
		const int px = x*Cell + Cell/2 + (horizontal ? (east-west)*Cell/2 : 0);
		const int py = y*Cell + Cell/2 + (horizontal ? 0 : (south-north)*Cell/2);
		if (std::any_of(_pools.begin(),_pools.end(),[&](const Pool& p) {
			return abs(px-p.x)<5*Cell && abs(py-p.y)<4*Cell;
		})) continue;
		_pools.push_back({ px,py,horizontal ? (west+east)*13 : 8,
			horizontal ? 8 : (north+south)*13, uint32(rng()) });
	}
}

void FishShadows::Prepare(uint64 worldMs, bool winter, const std::vector<const FishingUI*>& lines)
{
	_poses.clear();
	if (!worldMs || _map.ice.none()) return;
	_winter = winter;
	const auto camera = GET(SceneMgr)->GetCameraPos();
	_left = int(camera.x)-GWinSizeX/2;
	_top = int(camera.y)-GWinSizeY/2;
	const auto now = ::GetTickCount64();

	for (const auto* line : lines)
	{
		const auto& cast = line->State();
		if (!line->Active() || cast.ice() != winter || cast.wait_ms() <= 300 ||
			!_map.IsIce(cast.x(),cast.y()) || !cast.shadow_size() || cast.shadow_size()>5) continue;
		const int x = cast.x()*Cell + Cell/2 - _left, y = cast.y()*Cell + Cell/2 - _top;
		if (!OnScreen(x,y,4*Cell)) continue;
		const bool bite = cast.phase() == Protocol::FISH_BITE;
		const double age = double(line->CastAge(now));
		if (age < 300.) continue;
		const double t = bite ? 1. : std::clamp((age-300.)/(cast.wait_ms()-300.),0.,1.);
		const Approach path(_map,cast);
		const auto pos = path.At(t);
		const auto a = path.At((std::max)(0.,t-.018)), b = path.At((std::min)(1.,t+.018));
		const double beat = age*(bite ? .026 : .015);
		const double angle = std::atan2(b.y-a.y,b.x-a.x) + (bite ? .20*std::sin(beat) : 0.);
		const double fade = Smooth((age-300.)/340.);
		const int alpha = winter ? 102 : bite ? 184 : 216;
		_poses.push_back({ x+int(std::round(pos.x)),y+int(std::round(pos.y)),
			13+5*int(cast.shadow_size()),angle,beat,int(alpha*fade) });
	}

	// Only an angler's approaching fish disturbs the ice. Open water also
	// carries quieter, free-swimming silhouettes driven by the world clock.
	if (winter) return;
	const auto hooked = _poses.size();
	for (const auto& pool : _pools)
	{
		const int x = pool.x-_left, y = pool.y-_top;
		if (!OnScreen(x,y,4*Cell)) continue;
		const uint32 period = 11000+pool.seed%8000;
		const double phase = Turn*((worldMs+pool.seed)%period)/period;
		const double c = std::cos(phase), s = std::sin(phase);
		const int px = x+int(std::round(pool.rx*c)), py = y+int(std::round(pool.ry*s));
		if (!OnScreen(px,py,20)) continue;
		double opacity = 116.+28.*std::sin(phase*3.);
		for (size_t i=0; i<hooked; ++i)
		{
			const auto& target = _poses[i];
			const double distance = std::hypot(px-target.x,py-target.y);
			opacity *= Smooth((distance-20.)/38.);
		}
		if (opacity>6.)
			_poses.push_back({ px,py,17+int(pool.seed%10),
				std::atan2(pool.ry*c,-pool.rx*s),phase*31,int(opacity) });
	}
}


RECT FishShadows::Pose::Bounds() const
{
	const int r = length*3/4+1;
	return { (std::max)(0,x-r), (std::max)(0,y-r),
		(std::min)(GWinSizeX,x+r+1), (std::min)(GWinSizeY,y+r+1) };
}

// In summer there is no need to transfer the entire ground just for a few
// silhouettes. Capture all patches before painting so overlaps stay intact.
bool FishShadows::CopyRegions(HDC dst, HDC src) const
{
	for (const auto& fish : _poses)
	{
		const auto r = fish.Bounds();
		if (r.left >= r.right || r.top >= r.bottom) continue;
		if (!::BitBlt(dst,r.left,r.top,r.right-r.left,r.bottom-r.top,src,r.left,r.top,SRCCOPY))
			return false;
	}
	return true;
}

void FishShadows::Paint(DWORD* pixels) const
{
	for (const auto& fish : _poses)
	{
		const double c = std::cos(fish.heading), s = std::sin(fish.heading);
		const double sway = .13*std::sin(fish.beat), bend = .06*std::cos(fish.beat);
		const auto r = fish.Bounds();
		for (int y=r.top; y<r.bottom; ++y)
		{
			const int dy = y-fish.y;
			for (int x=r.left; x<r.right; ++x)
			{
				const int dx = x-fish.x;

				// Rotate the pixel into fish space. The head stays steady as a
				// wave runs down the spine to the fork at the end of the tail.
				const double z = .4-(dx*c+dy*s)/fish.length;
				if (z<0. || z>1.) continue;
				const double wave = z*z*(sway*(2.*z-1.) + bend*(1.-z)*4.);
				const double offset = (-dx*s+dy*c)/fish.length - wave;
				const double width = std::abs(offset);
				double edge;
				if (z<.28)
					edge = .16*std::sqrt(z*(.56-z))/.28;
				else if (z<.73)
					edge = .16-.27*(z-.28);
				else
				{
					edge = .039+.5*(z-.73);
					if (z>.89 && width<(z-.89)*1.1) continue;
				}
				const bool fin = z>.32 && z<.49 && width<.14+.55*(z-.32) && width<.12+2.2*(.49-z);
				if (width>edge && !fin) continue;
				if (!_map.IsIce((_left+x)/Cell,(_top+y)/Cell)) continue;
				auto& p = pixels[y*GWinSizeX+x];
				if (!WaterShimmer::Swimmable(p,_winter)) continue;
				const bool rim = (edge-width)*fish.length<1. || z*fish.length<1. || z>.89;
				const DWORD ink = rim ? 0x261f29 : 0x233e49;
				const int alpha = !_winter && ((p>>8)&255)>215 ? fish.opacity/2 : fish.opacity;
				p = Tint(p,ink,alpha);
			}
		}
	}
}
