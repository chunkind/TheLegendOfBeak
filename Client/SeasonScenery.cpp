#include "pch.h"
#include "SeasonScenery.h"
#include "Scene.h"
#include "SceneMgr.h"
#include "MyPlayer.h"
#include "SpriteActor.h"
#include "ResMgr.h"
#include "Texture.h"
#include "Sprite.h"
#include <algorithm>
#include <array>
#include <map>

namespace
{
	using Seasons::Season;
	constexpr int W = GWinSizeX, H = GWinSizeY;
	constexpr int Cell = VillageMap::CellSize;

	// Crop in native pixels. Three-bank sheets skip summer, which always
	// reuses the original sprites. Cached keys are shared between maps.
	Sprite* Frame(const wchar_t* file, int x, int y, Vec2Int size, Sprite* fallback)
	{
		auto* res = GET(ResMgr);
		const auto key = std::format(L"Seasons/{}", file);
		const auto id = std::format(L"{}/{},{},{},{}", key, x, y, size.x, size.y);
		if (auto* cached = res->GetSprite(id)) return cached;
		auto* sheet = res->GetTexture(key);
		if (!sheet)
		{
			const auto path = std::format(L"Sprite\\Map\\Seasons\\{}.bmp", file);
			if (!fs::exists(VillageMap::ResourceRoot() + path)) return fallback;
			sheet = res->LoadTexture(key, path);
		}
		if (x + size.x > sheet->GetSize().x || y + size.y > sheet->GetSize().y)
			return fallback;
		return res->CreateSprite(id, sheet, x, y, size.x, size.y);
	}

	unsigned Hash(unsigned n)
	{
		n ^= n >> 16;
		n *= 0x7feb352d;
		n ^= n >> 15;
		return n * 0x846ca68b;
	}
}

SeasonScenery::SeasonScenery(Scene& scene, VillageMap::Id map)
	: _ground(!VillageMap::IsBuildingMap(map)), _town(map == VillageMap::Neuti95Id)
{
	if (VillageMap::IsInterior(map) && map != VillageMap::HeroHomeId) return;
	std::map<HDC, Kind> sheets;
	auto bind = [&](const std::wstring& key, Kind kind) {
		if (auto* tex = GET(ResMgr)->GetTexture(key)) sheets.emplace(tex->GetDC(), kind);
	};
	if (map == VillageMap::OldHouseRoofId) bind(std::format(L"Map_{}_Ground", map), Kind::Roof);
	for (const auto& layer : VillageMap::Map(map).layers)
	{
		if (layer.name == L"neuti95_nature") bind(layer.spritePath, Kind::Nature);
		else if (layer.name == L"northforest_objects") bind(layer.spritePath, Kind::Forest);
		else if (layer.name == L"neuti95_buildings") bind(layer.spritePath, Kind::Buildings);
		else if (layer.name == L"neuti95_props") bind(layer.spritePath, Kind::Props);
		else if (layer.name == L"main01_garden") bind(layer.spritePath, Kind::Garden);
		else if (layer.name == L"main01_oldhouse") bind(layer.spritePath, Kind::House);
		else if (layer.name == L"hill_rooftop") bind(layer.spritePath, Kind::RoofProps);
		else if (layer.name == L"hill_roofroom") bind(layer.spritePath, Kind::Window);
	}
	for (auto layer : { LAYER_BACKGROUND, LAYER_OBJECT })
		for (auto* actor : scene._actors[layer])
		{
			auto* prop = dynamic_cast<SpriteActor*>(actor);
			if (!prop || prop->IsPlacementHidden() || !prop->GetSprite()) continue;
			auto* sprite = prop->GetSprite();
			const auto it = sheets.find(sprite->GetDC());
			if (it == sheets.end()) continue;
			if (it->second == Kind::Window && !(sprite->GetSize() == Vec2Int{160, 64})) continue;
			_props.push_back({ prop, sprite, it->second });
		}
}

void SeasonScenery::Forget(Actor* actor)
{
	std::erase_if(_props, [actor](const Prop& p) { return p.actor == actor; });
}

void SeasonScenery::Begin(Season season)
{
	if (_season == season) return;
	_season = season;
	_steps.clear();
	for (auto& prop : _props)
		prop.actor->SetSprite(season == Season::Summer ? prop.original : Appearance(prop));
}

bool SeasonScenery::Drifting() const
{
	return _season == Season::Spring || _season == Season::Autumn;
}

Sprite* SeasonScenery::Appearance(const Prop& prop) const
{
	auto* src = prop.original;
	const auto size = src->GetSize();
	const auto pos = prop.actor->GetPos();
	const auto seed = Hash(unsigned(int(pos.x)) * 193u + unsigned(int(pos.y)) * 17u);
	const int bank = _season == Season::Spring ? 0 : _season == Season::Autumn ? 1 : 2;
	const bool winter = _season == Season::Winter;
	auto uv = src->GetPos();
	int x = uv.x, y = uv.y;
	switch (prop.kind)
	{
	case Kind::Roof: return Frame(L"roof", 0, bank * size.y, size, src);
	case Kind::Window: return Frame(L"window", 0, bank * size.y, size, src);
	case Kind::RoofProps: return winter ? Frame(L"roof_props", x, y, size, src) : src;
	case Kind::House: return winter ? Frame(L"oldhouse", x, y, size, src) : src;
	case Kind::Props: return winter ? Frame(L"props", x, y, size, src) : src;
	case Kind::Garden: return winter ? Frame(L"garden", x, y, size, src) : src;
	case Kind::Buildings:
		if (x == 576 && y == 160 && size.x == 160)
			return Frame(L"yard", 0, bank * 128, size, src);
		return winter ? Frame(L"buildings", x, y, size, src) : src;
	case Kind::Forest:
		// Both forest maps share the exact same trees, at different atlas offsets.
		if (x == 576 && y == 0) x = 608;
		else if (x == 736 && y == 0) { x = 0; y = 384; }
		else if (x == 576 && y == 160) { x = 128; y = 384; }
		else if (x == 0 && y == 0) x = 192;
		else if (x == 416 && y == 256) { x = 288; y = 384; }
		else if (x == 672 && y == 256) { x = 352; y = 384; }
		else if (x == 736 && y == 256) { x = 416; y = 384; }
		else return winter ? Frame(L"forest", x, y, size, src) : src;
		[[fallthrough]];
	case Kind::Nature:
		// The seasonal atlas reuses the stepping stones' slots for alternate trees.
		if (y == 384 && (x == 480 || x == 544)) return src;
		// A few planters in Neuti get a snowman without adding an obstacle.
		if (winter && _town && x == 352 && y == 384 && seed % 11 == 6)
			return Frame(L"woodland", 608, 320 + bank * 544, size, src);
		// A stable mix of green and flowering trees, or maple and gold.
		if (seed % 10 < (_season == Season::Spring ? 4u : 5u))
		{
			if (x == 608 && y == 0) { x = 480; y = 384; }
			else if (x == 0 && y == 384) x = 640;
		}
		return Frame(L"woodland", x, y + bank * 544, size, src);
	}
	return src;
}

namespace
{
	// Translated only on the floor pass (including edited cells and shadows).
	// A small 5:5:5 table keeps this independent of terrain size and actor count.
	constexpr DWORD Keep = 0xffffffff;
	using Colors = std::array<DWORD, 32768>;
	Colors GroundColors(Season season)
	{
		Colors result{};
		for (int i = 0; i < int(result.size()); ++i)
		{
			const int r = (i >> 10) * 8 + 4, g = ((i >> 5) & 31) * 8 + 4, b = (i & 31) * 8 + 4;
			const int light = (2*r + 5*g + b) / 8;
			const bool grass = g > b + 16 && g >= r - 8;
			const bool road = r > b + 38 && r >= g && g >= b + 12;
			const bool pavement = r >= g && g >= b && r - b <= 40 && light > 109;
			DWORD color = Keep;
			if (season == Season::Winter && (grass || road || pavement || (g > r + 12 && g > b)))
			{
				const int l = light + (grass ? 10 : 0);
				color = l < 66 ? 0x687d95 : l < 92 ? 0x90abc5 : l < 111 ? 0xa5bdd4 :
					l < 128 ? 0xb8cdde : l < 143 ? 0xc6d7e8 : l < 157 ? 0xd5e1ed :
					l < 177 ? 0xe1eaf2 : l < 193 ? 0xe6edf3 : l < 204 ? 0xf0f4f6 : 0xf8faf9;
				if (!grass && r-b <= 40 && r-b >= 8 && light < 185 && g <= r)
					color = light < 125 ? 0x657287 : light < 147 ? 0x767d91 : 0x9aa1ad;
				if (road && l >= 166) color = l < 182 ? 0xd1dbe5 : l < 196 ? 0xe1e7ee : l < 204 ? 0xe8edf3 : 0xeff3f6;
			}
			else if (grass && season == Season::Autumn)
				color = light < 73 ? 0x514635 : light < 92 ? 0x78613d : light < 110 ? 0x927446 :
					light < 125 ? 0xa7874c : light < 138 ? 0xb39746 : light < 151 ? 0xc7a54d :
					light < 166 ? 0xd7b655 : light < 184 ? 0xe5be63 : 0xffd57b;
			else if (grass && season == Season::Spring)
				color = light < 94 ? 0x4c803d : light < 110 ? 0x69873b : light < 124 ? 0x79a73f :
					light < 140 ? 0x92b54e : light < 155 ? 0x9fc85c : light < 166 ? 0xb3cf64 :
					light < 182 ? 0xc5d96c : 0xdae680;
			result[i] = color;
		}
		return result;
	}

	inline int Index(DWORD c)
	{
		return ((c >> 9) & 0x7c00) | ((c >> 6) & 0x3e0) | ((c >> 3) & 31);
	}
}

void SeasonScenery::PaintGround(DWORD* pixels)
{
	static const Colors spring = GroundColors(Season::Spring);
	static const Colors autumn = GroundColors(Season::Autumn);
	static const Colors winter = GroundColors(Season::Winter);
	const auto& colors = _season == Season::Spring ? spring : _season == Season::Autumn ? autumn : winter;
	const auto camera = GET(SceneMgr)->GetCameraPos();
	const int left = int(camera.x) - W/2, top = int(camera.y) - H/2;
	for (DWORD* p = pixels; p != pixels + W*H; ++p)
	{
		const DWORD color = colors[Index(*p)];
		if (color != Keep) *p = color;
	}
	if (_season == Season::Winter)
	{
		Tracks(pixels, left, top);
		return;
	}

	// Scatter small clusters in world coordinates, never on the river.
	const bool petals = _season == Season::Spring;
	const int step = petals ? 78 : 64;
	for (int j = (top - step) / step; j <= (top + H + step) / step; ++j)
	for (int i = (left - step) / step; i <= (left + W + step) / step; ++i)
	{
		const unsigned n = Hash(unsigned(i) * 1109 + unsigned(j) * 7717);
		if ((n & 7) < 3) continue;
		const int x = i * step + int(n >> 8) % step - left;
		const int y = j * step + int(n >> 16) % step - top;
		if (x < -10 || x >= W || y < -7 || y >= H) continue;
		const int count = 1 + int(n >> 29) / 3;
		for (int k = 0; k < count; ++k)
		{
			const int u = x + k*6, v = y + (k ? (int(n >> (3*k)) % 9) - 4 : 0);
			if (u < 3 || v < 3 || u >= W-4 || v >= H-4) continue;
			auto* p = pixels + v*W + u;
			if ((*p & 255) > ((*p >> 16) & 255)) continue;
			const bool gold = (n >> (k+4)) & 1;
			const DWORD hi = petals ? 0xfff6e3 : gold ? 0xffd57b : 0xffb744;
			const DWORD mid = petals ? 0xffc1c4 : gold ? 0xe5ab59 : 0xe86d3b;
			const DWORD low = petals ? 0xd47c75 : gold ? 0xae7855 : 0xb74332;
			p[-1] = p[0] = p[1-W] = hi;
			p[1] = p[W] = p[-W] = mid;
			p[1+W] = low;
			if (!petals)
			{
				p[-1-W] = p[2] = p[-2] = p[-2*W] = mid;
				p[-1+W] = p[2+W] = p[2*W] = low;
			}
		}
	}
}

void SeasonScenery::Tracks(DWORD* pixels, int left, int top)
{
	auto* player = GET(SceneMgr)->GetMyPlayer();
	if (!player) return;
	const auto pos = player->GetCellPos();
	const int x = pos.x * Cell + Cell/2, y = pos.y * Cell + Cell/2;
	const auto now = ::GetTickCount64();
	if (!_steps.empty())
	{
		const int dx = x - _steps.back().x, dy = y - _steps.back().y;
		if (abs(dx) + abs(dy) == Cell)
		{
			_steps.back().time = now;
			_steps.back().across = dx != 0;
			_steps.push_back({x, y, false, now});
		}
		else if (dx || dy) _steps.clear();
	}
	if (_steps.empty()) _steps.push_back({x, y, false, now});
	while (_steps.size() > 1 && (_steps.size() > 21 || now - _steps.front().time > 25000))
		_steps.erase(_steps.begin());
	for (size_t i = 0; i+1 < _steps.size(); ++i)
	{
		const auto& s = _steps[i];
		const DWORD shade = now - s.time > 17000 ? 0xc9d7e4 : 0xa5bdd4;
		for (int side : { -1, 1 })
		{
			const int u = s.x - left + side*(s.across ? 7 : 3);
			const int v = s.y - top + side*(s.across ? 3 : 7);
			if (u < 3 || u >= W-3 || v < 3 || v >= H-3) continue;
			auto* p = pixels + v*W + u;
			if ((*p & 255) < 180) continue;
			const int axis = s.across ? 1 : W;
			const int cross = s.across ? W : 1;
			p[-axis] = p[0] = p[axis] = p[cross] = p[cross+axis] = shade;
			p[-2*axis] = p[cross-axis] = 0xb8cdde;
			p[2*axis] = 0xf8faf9;
		}
	}
}
