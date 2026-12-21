#include "pch.h"
#include "RooftopResidents.h"
#include "MapFloor.h"
#include "SceneMgr.h"
#include <algorithm>

namespace
{
	// Same 1x crop of Main01 as Skyline.lua. Coordinates here are in pixels.
	constexpr int Left = 816, Top = 568;
	constexpr int Width = VillageMap::Columns(VillageMap::OldHouseRoofId) * VillageMap::CellSize;
	constexpr int Height = VillageMap::Rows(VillageMap::OldHouseRoofId) * VillageMap::CellSize;
	constexpr RECT Roof{ Left, Top, Left + Width, Top + Height };
	// RoofRoom.lua puts (568,38) of the panorama at (11,11) inside hari_window.
	constexpr int WindowX = Left + 568 - 11, WindowY = Top + 38 - 11;
	constexpr RECT Window{ WindowX, WindowY, WindowX + 160, WindowY + 64 };

	// A 48x72 umbrella extends above and beside the walker. The shadow reaches lowest.
	constexpr int CanopyHalf = TownResident::UmbrellaWidth / 2;
	constexpr int CanopyTop = 48 + TownResident::UmbrellaTop, Below = 18;
	RECT Footprint(const TownResident& person)
	{
		const auto pos = person.GetPos();
		const int x = int(pos.x), y = int(pos.y);
		const bool umbrella = person.HasUmbrella();
		const int half = umbrella ? CanopyHalf : 16;
		return { x - half, y - (umbrella ? CanopyTop : 48), x + half, y + Below };
	}
}

RooftopResidents::RooftopResidents(VillageMap::Id map)
	: _view(map == VillageMap::HeroHomeId ? Window : Roof)
{
	const bool window = map == VillageMap::HeroHomeId;
	SetLayer(window ? LAYER_OBJECT : LAYER_BACKGROUND);
	const auto file = window ? L"Hill_RoofRoom_depth.png" : L"Hill_Rooftop_depth.png";
	const auto path = VillageMap::ResourceRoot() + VillageMap::Map(map).SpritePath(file);
	const Vec2Int size{ int(_view.right - _view.left), int(_view.bottom - _view.top) };
	if (!MapFloor::ReadLayer(path, size, _depth))
	{
		// Leave the static scenery intact when using an older resource pack.
		_depth.clear();
		::OutputDebugStringW(L"Missing or invalid street view depth map.\n");
	}
}

void RooftopResidents::Apply(const Protocol::S_ResidentSteps& packet)
{
	if (_depth.empty() || packet.map_id() != VillageMap::HillVillageId)
		return;

	const auto& routes = VillageMap::Map(VillageMap::HillVillageId).residents;
	for (const auto& step : packet.steps())
	{
		auto it = _walkers.find(step.id());
		if (it == _walkers.end())
		{
			const auto route = std::find_if(routes.begin(), routes.end(),
				[&](const auto& r) { return r.id == step.id(); });
			if (route == routes.end())
				continue;
			const auto& home = route->stops.front();
			it = _walkers.try_emplace(step.id(), step.id(), route->column,
				Vec2Int{ home.x, home.y }, Vec2Int{ 16, 48 }).first;
		}
		it->second.Apply(step);
		it->second.SetRaining(_raining);
	}
}

void RooftopResidents::SetRaining(bool raining)
{
	if (_raining == raining) return;
	_raining = raining;
	for (auto& [id, person] : _walkers)
		person.SetRaining(raining);
}

void RooftopResidents::Tick()
{
	SpriteActor::Tick();
	for (auto& [id, person] : _walkers)
		if (!person.IsPlacementHidden()) person.Tick();
}

void RooftopResidents::Render(HDC dc)
{
	if (IsPlacementHidden())
		return;

	// Composite at the window's actual draw order, before the flowerpot and player.
	int left, top;
	if (GetLayer() == LAYER_OBJECT)
	{
		SpriteActor::Render(dc);
		const auto rect = GetScreenRect();
		if (rect.right - rect.left != _view.right - _view.left ||
			rect.bottom - rect.top != _view.bottom - _view.top)
			return;
		left = rect.left;
		top = rect.top;
	}
	else
	{
		const auto camera = GET(SceneMgr)->GetCameraPos();
		left = GWinSizeX / 2 - int(camera.x);
		top = GWinSizeY / 2 - int(camera.y);
	}
	// The network can add a walker after Tick. Include even a sliver of umbrella at the edge.
	_visible.clear();
	for (const auto& [id, person] : _walkers)
	{
		if (person.IsPlacementHidden()) continue;
		const RECT bounds = Footprint(person);
		RECT clipped;
		if (::IntersectRect(&clipped, &_view, &bounds))
			_visible.push_back(&person);
	}
	std::sort(_visible.begin(), _visible.end(), [](const auto* a, const auto* b) {
		return a->GetPos().y < b->GetPos().y;
	});
	for (const auto* person : _visible)
		Draw(dc, *person, left - _view.left, top - _view.top);
}

void RooftopResidents::Draw(HDC dc, const TownResident& person, int offsetX, int offsetY) const
{
	const auto pos = person.GetPos();
	const Vec2 screen{ pos.x + offsetX, pos.y + offsetY };
	// The depth image stores zero for terrain, anchor row + 1 for village
	// scenery and 255 for the building. Equal foot positions draw the walker last.
	const int row = (int(pos.y) + VillageMap::CellSize / 2) / VillageMap::CellSize;
	const RECT bounds = Footprint(person);
	RECT area;
	if (!::IntersectRect(&area, &_view, &bounds))
		return;

	// Submit one GDI region for the whole silhouette, only when partly hidden.
	// At worst each pair of columns yields one visible run per scanline.
	struct Clip
	{
		RGNDATAHEADER header;
		RECT spans[CanopyHalf * (CanopyTop + Below)];
	} clip;
	DWORD count = 0;
	bool masked = false;
	for (int y = area.top; y < area.bottom; ++y)
	{
		const auto* pixels = _depth.data() + (y - _view.top) * (_view.right - _view.left);
		int begin = area.left;
		for (int x = area.left; x < area.right; ++x)
		{
			if (int(pixels[x - _view.left] & 255) <= row)
				continue;
			masked = true;
			if (begin < x)
				clip.spans[count++] = { begin, y, x, y + 1 };
			begin = x + 1;
		}
		if (begin < area.right)
			clip.spans[count++] = { begin, y, area.right, y + 1 };
	}
	if (!count)
		return;
	if (!masked && ::EqualRect(&area, &bounds))
	{
		person.DrawAt(dc, screen);
		return;
	}

	const DWORD bytes = count * sizeof(RECT);
	clip.header = { sizeof(RGNDATAHEADER), RDH_RECTANGLES, count, bytes, area };
	const auto region = ::ExtCreateRegion(nullptr, sizeof(RGNDATAHEADER) + bytes, reinterpret_cast<RGNDATA*>(&clip));
	if (!region)
		return;
	const int state = ::SaveDC(dc);
	if (state)
	{
		::OffsetRgn(region, offsetX, offsetY);
		if (::ExtSelectClipRgn(dc, region, RGN_AND) != ERROR)
			person.DrawAt(dc, screen);
		::RestoreDC(dc, state);
	}
	::DeleteObject(region);
}
