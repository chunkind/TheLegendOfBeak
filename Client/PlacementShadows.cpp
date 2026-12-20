#include "pch.h"
#include "PlacementShadows.h"
#include "MapFloor.h"
#include "SceneMgr.h"
#include "Sprite.h"
#include "SpriteActor.h"
#include <algorithm>
#include <fstream>

namespace
{
	// Leave wires, crossings and other details in the flattened game terrain intact.
	bool MatchesShadow(DWORD base, DWORD shade, DWORD terrain)
	{
		const int light = 255 - int(shade >> 24);
		for (int shift : { 0, 8, 16 })
		{
			const int expected = ((int(base >> shift) & 255) * light + 127) / 255 + (int(shade >> shift) & 255);
			if (abs(expected - (int(terrain >> shift) & 255)) > 2) return false;
		}
		return true;
	}
}

PlacementShadows::PlacementShadows(VillageMap::Id map, Sprite& ground, MapFloor* floor)
	: _ground(ground), _floor(floor)
{
	SetLayer(LAYER_BACKGROUND);
	const auto& config = VillageMap::Map(map);
	_folder = VillageMap::ResourceRoot() + config.SpritePath(L"");
	std::ifstream file(config.PlacementFile(L"shadow_bounds").c_str());
	std::string sheet;
	int u, v;
	RECT area;
	while (file >> sheet >> u >> v >> area.left >> area.top >> area.right >> area.bottom)
		_bounds.emplace(std::make_tuple(std::wstring(sheet.begin(), sheet.end()), u, v), area);
}

PlacementShadows::~PlacementShadows()
{
	if (_atlas) ::DeleteDC(_atlas);
	if (_bitmap) ::DeleteObject(_bitmap);
}

void PlacementShadows::Bind(SpriteActor& prop, const std::wstring& sheet, int u, int v)
{
	const auto it = _bounds.find({ sheet, u, v });
	if (it == _bounds.end()) return;
	const auto size = _ground.GetSize();
	const auto origin = prop.GetPos();
	const auto bounds = prop.GetBoundsAt(origin);
	auto area = it->second;
	::OffsetRect(&area, bounds.left, bounds.top);
	const RECT map{ 0, 0, size.x, size.y };
	RECT clip;
	if (::IntersectRect(&clip, &area, &map))
		_patches.push_back({ &prop, origin, clip, 0, 0 });
}

void PlacementShadows::BindCopy(SpriteActor& copy, SpriteActor& source)
{
	// Only originals own baked pixels. An index remains valid as the patch vector grows
	// and always sees the atlas coordinates, even when Prepare runs after this call.
	const auto it = std::find_if(_patches.begin(), _patches.end(),
		[&source](const Patch& p) { return p.owner == &source; });
	if (it != _patches.end())
		_copies[&copy] = static_cast<std::size_t>(it - _patches.begin());
	else
		UnbindCopy(copy);
}

void PlacementShadows::UnbindCopy(SpriteActor& copy)
{
	_copies.erase(&copy);
}

void PlacementShadows::Prepare()
{
	_prepared = true;
	const auto size = _ground.GetSize();
	DIBSECTION terrain{};
	if (::GetObjectW(::GetCurrentObject(_ground.GetDC(), OBJ_BITMAP), sizeof(terrain), &terrain) != sizeof(terrain)
		|| !terrain.dsBm.bmBits || terrain.dsBm.bmBitsPixel != 32 || terrain.dsBm.bmWidth != size.x ||
		terrain.dsBm.bmHeight != size.y) return;
	std::vector<DWORD> localBase, shadows;
	const auto& base = _floor ? _floor->CleanTerrain() : localBase;
	if ((_floor ? base.empty() : !MapFloor::ReadLayer(_folder + L"terrain_base.png", size, localBase)) ||
		!MapFloor::ReadLayer(_folder + L"terrain_shadows.png", size, shadows))
	{
		::OutputDebugStringW(L"Unable to load placement shadow layers.\n");
		return;
	}

	// Pack just the small footprints in one DC. Each patch has a clean floor and a translucent shadow.
	constexpr int width = 1024;
	int u = 0, v = 0, next = 0;
	for (auto& p : _patches)
	{
		const int w = p.area.right - p.area.left, h = p.area.bottom - p.area.top;
		if (w > width) return;
		if (u + w > width) { u = 0; v = next; }
		p.u = u;
		p.v = v;
		u += w;
		next = (std::max)(next, v + h * 2);
	}
	BITMAPINFO info{};
	info.bmiHeader = { sizeof(BITMAPINFOHEADER), width, -next, 1, 32, BI_RGB };
	void* bits = nullptr;
	_bitmap = ::CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	if (!_bitmap || !bits) return;
	_atlas = ::CreateCompatibleDC(nullptr);
	if (!_atlas || !::SelectObject(_atlas, _bitmap))
	{
		if (_atlas) ::DeleteDC(_atlas);
		_atlas = nullptr;
		return;
	}
	auto* pixels = static_cast<DWORD*>(bits);
	std::fill_n(pixels, size_t(width) * next, 0u);
	for (const auto& p : _patches)
	{
		const int h = p.area.bottom - p.area.top;
		for (int y = p.area.top; y < p.area.bottom; ++y)
		{
			const int row = terrain.dsBmih.biHeight > 0 ? size.y - 1 - y : y;
			auto* src = static_cast<const DWORD*>(terrain.dsBm.bmBits) + row * size.x;
			auto* dest = pixels + (p.v + y - p.area.top) * width + p.u;
			for (int x = p.area.left; x < p.area.right; ++x, ++dest)
			{
				const int i = y * size.x + x;
				if (!shadows[i] || !MatchesShadow(base[i], shadows[i], src[x])) continue;
				*dest = base[i];
				dest[h * width] = shadows[i];
				shadows[i] = 0; // A shared pixel in the source layer must not be moved twice.
			}
		}
	}
}

void PlacementShadows::Render(HDC dc)
{
	const auto camera = GET(SceneMgr)->GetCameraPos();
	const int left = int(_pos.x) - int(camera.x) + GWinSizeX / 2;
	const int top = int(_pos.y) - int(camera.y) + GWinSizeY / 2;
	auto draw = [&](const Patch& p, int dx, int dy, bool shadow)
	{
		const int x = left + p.area.left + dx, y = top + p.area.top + dy;
		const int w = p.area.right - p.area.left, h = p.area.bottom - p.area.top;
		if (x + w <= 0 || x >= GWinSizeX || y + h <= 0 || y >= GWinSizeY) return;
		if (!_prepared) Prepare();
		if (_atlas)
			::AlphaBlend(dc, x, y, w, h, _atlas, p.u, p.v + (shadow ? h : 0), w, h,
				{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA });
	};

	// A painted cell is already clean. Restore stationary shadows on those cells only,
	// and remove moved originals only where the baked terrain is still visible.
	constexpr int cell = VillageMap::CellSize;
	const int width = _ground.GetSize().x / cell;
	for (const auto& p : _patches)
	{
		const auto pos = p.owner->GetPos();
		const bool moved = p.owner->IsPlacementHidden() ||
			pos.x != _pos.x + p.origin.x || pos.y != _pos.y + p.origin.y;
		if (!_floor || _floor->Tiles().empty())
		{
			if (moved) draw(p, 0, 0, false);
			continue;
		}
		if (left + p.area.right <= 0 || left + p.area.left >= GWinSizeX ||
			top + p.area.bottom <= 0 || top + p.area.top >= GWinSizeY) continue;
		for (int y = p.area.top / cell; y * cell < p.area.bottom; ++y)
		for (int x = p.area.left / cell; x * cell < p.area.right; ++x)
		{
			if (_floor->Tiles().contains(y * width + x) == moved) continue;
			if (!_prepared) Prepare();
			if (!_atlas) continue;
			const RECT tile{ x * cell, y * cell, (x + 1) * cell, (y + 1) * cell };
			RECT r;
			if (!::IntersectRect(&r, &p.area, &tile)) continue;
			const int w = r.right - r.left, h = r.bottom - r.top;
			const int v = p.v + r.top - p.area.top + (moved ? 0 : p.area.bottom - p.area.top);
			::AlphaBlend(dc, left + r.left, top + r.top, w, h, _atlas, p.u + r.left - p.area.left, v, w, h,
				{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA });
		}
	}
	for (const auto& p : _patches)
	{
		if (p.owner->IsPlacementHidden()) continue;
		const auto pos = p.owner->GetPos();
		const int dx = int(pos.x - _pos.x - p.origin.x), dy = int(pos.y - _pos.y - p.origin.y);
		if (dx || dy) draw(p, dx, dy, true);
	}
	for (const auto& [copy, index] : _copies)
	{
		if (copy->IsPlacementHidden()) continue;
		const auto& p = _patches[index];
		const auto pos = copy->GetPos();
		draw(p, int(pos.x - _pos.x - p.origin.x), int(pos.y - _pos.y - p.origin.y), true);
	}
}
