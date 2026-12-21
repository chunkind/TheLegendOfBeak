#include "pch.h"
#include "DayLighting.h"
#include "Scene.h"
#include "SceneMgr.h"
#include "MapFloor.h"
#include "WaterShimmer.h"
#include "RooftopResidents.h"
#include "ResMgr.h"
#include "Texture.h"
#include "Sprite.h"
#include <algorithm>
#include <cmath>
#include <fstream>

namespace
{
	constexpr int W = GWinSizeX, H = GWinSizeY;
	double Ramp(double from, double to, double h)
	{
		const double t = std::clamp((h - from) / (to - from), 0., 1.);
		return t * t * (3. - 2. * t);
	}

	// A fixed palette at each key hour. The same curves run in the window.
	struct Tone { double hour, r, g, b, addR, addG, addB; };
	constexpr Tone Sky[] = {
		{ 0,   .42, .52, .74,  4,  8, 23 },
		{ 5,   .42, .52, .74,  4,  8, 23 },
		{ 6,   .82, .74, .83, 15, 11, 21 },
		{ 7,  1.00,1.00,1.00,  0,  0,  0 },
		{17,  1.00,1.00,1.00,  0,  0,  0 },
		{18.5,1.02, .75, .63, 13,  6, 12 },
		{19.4, .68, .57, .72, 15,  6, 24 },
		{20,   .42, .52, .74,  4,  8, 23 },
		{24,   .42, .52, .74,  4,  8, 23 }
	};
	int Channel(double x) { return std::clamp(int(x + .5), 0, 255); }
}

DayLighting::Surface::~Surface()
{
	if (dc) ::DeleteDC(dc);
	if (bitmap) ::DeleteObject(bitmap);
}

bool DayLighting::Surface::Create(int width, int height)
{
	BITMAPINFO info{};
	info.bmiHeader = { sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB };
	dc = ::CreateCompatibleDC(nullptr);
	if (!dc) return false;
	bitmap = ::CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
	if (!bitmap || !::SelectObject(dc, bitmap))
	{
		pixels = nullptr;
		return false;
	}
	return true;
}

DayLighting::DayLighting(Scene& scene, VillageMap::Id map, RooftopResidents* view)
	: _map(VillageMap::Map(map)), _scenery(scene, map), _fish(_map), _indoor(VillageMap::IsInterior(map)), _window(_indoor ? view : nullptr)
{
	if (!_canvas.Create(W, H)) return;
	if (view && map == VillageMap::OldHouseRoofId)
		_streetOrigin = { int(view->StreetRect().left), int(view->StreetRect().top) };
	if (_indoor)
	{
		if (!_window) return;
		auto* floor = GET(ResMgr)->GetSprite(std::format(L"Map_{}_Ground", map));
		if (!floor) return;
		for (Actor* actor : scene._actors[LAYER_BACKGROUND])
			if (auto* prop = dynamic_cast<SpriteActor*>(actor); prop && prop->GetSprite() == floor)
				_floor = prop;
		const auto path = VillageMap::ResourceRoot() + VillageMap::Map(map).SpritePath(L"Hill_RoofRoom_shade.png");
		const auto size = floor->GetSize();
		std::vector<DWORD> data;
		if (MapFloor::ReadLayer(path, size, data) && _shade.Create(size.x, size.y))
			std::copy(data.begin(), data.end(), _shade.pixels);
		return;
	}

	for (const auto& art : VillageMap::Map(map).layers)
		if (art.name == L"neuti95_buildings" || art.name == L"neuti95_props" || art.name == L"main01_oldhouse")
			LoadSheet(art.spritePath, art.name);
	if (map == VillageMap::OldHouseRoofId)
	{
		LoadSheet(std::format(L"Map_{}_Ground", map), L"hill_rooftop_base_a");
		LoadSheet(L"roof_door_outer", L"roof_door_outer");
	}
	if (map == VillageMap::HillVillageId)
		LoadSheet(L"hero_door_outer", L"hero_door_outer");

	// Bind only the actual scenery on this map, including editor copies.
	for (auto layer : { LAYER_BACKGROUND, LAYER_OBJECT })
		for (Actor* actor : scene._actors[layer])
		{
			if (auto* water = dynamic_cast<WaterShimmer*>(actor)) _water = water;
			auto* prop = dynamic_cast<SpriteActor*>(actor);
			if (!prop || !prop->GetSprite() || prop->IsPlacementHidden()) continue;
			auto sheet = _sheets.find(prop->GetSprite()->GetDC());
			if (sheet == _sheets.end()) continue;
			const auto& lights = LightsFor(prop->GetSprite(), sheet->second);
			if (!lights.glass.empty() || !lights.bulbs.empty())
				_sources.push_back({ prop, &sheet->second,
					sheet->second.fixture == Fixture::Door ? nullptr : prop->GetSprite() });
		}
}

void DayLighting::Forget(Actor* actor)
{
	_scenery.Forget(actor);
	if (actor == _water) _water = nullptr;
	if (actor == _floor) _floor = nullptr;
	if (actor == _window) _window = nullptr;
	if (dynamic_cast<SpriteActor*>(actor))
		std::erase_if(_sources, [actor](const Source& s) { return s.actor == actor; });
}

void DayLighting::LoadSheet(const std::wstring& key, const std::wstring& name)
{
	auto* tex = GET(ResMgr)->GetTexture(key);
	if (!tex) return;
	const auto root = VillageMap::ResourceRoot();
	Sheet sheet{};
	sheet.width = tex->GetSize().x;
	sheet.fixture = name == L"neuti95_props" ? Fixture::StreetLamp :
		(name == L"hero_door_outer" || name == L"roof_door_outer") ? Fixture::Door : Fixture::Pane;
	if (!MapFloor::ReadLayer(root + L"Sprite\\Map\\Lighting\\" + name + L"_lights.png", tex->GetSize(), sheet.mask))
	{
		::OutputDebugStringW((L"Missing light mask for " + name + L"\n").c_str());
		return;
	}
	std::ifstream file(root + L"Data\\Lighting\\" + name + L"_lights.txt");
	Bulb bulb;
	while (file >> bulb.x >> bulb.y >> bulb.radius)
		if (bulb.radius > 0 && bulb.radius <= 96) sheet.bulbs.push_back(bulb);
	_sheets.emplace(tex->GetDC(), std::move(sheet));
}

const DayLighting::Lights& DayLighting::LightsFor(Sprite* frame, const Sheet& sheet)
{
	auto [entry, fresh] = _frames.try_emplace(frame);
	auto& lights = entry->second;
	if (!fresh) return lights;
	const auto from = frame->GetPos(), size = frame->GetSize();
	for (auto [x, y, radius] : sheet.bulbs)
		if (x >= from.x && x < from.x + size.x && y >= from.y && y < from.y + size.y)
			lights.bulbs.push_back({ x - from.x, y - from.y, radius });

	// Preserve the original colour as a visibility check against the fully
	// composited frame. A person or a tree covering the glass stays in front.
	DIBSECTION dib{};
	if (::GetObjectW(::GetCurrentObject(frame->GetDC(), OBJ_BITMAP), sizeof(dib), &dib) != sizeof(dib))
		return lights;
	const auto& img = dib.dsBm;
	if (!img.bmBits || img.bmBitsPixel != 32) return lights;
	for (int y = 0; y < size.y; ++y)
	{
		const int v = from.y + y;
		const int row = dib.dsBmih.biHeight > 0 ? img.bmHeight - 1 - v : v;
		const auto* src = reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(img.bmBits) + row * img.bmWidthBytes);
		for (int x = 0; x < size.x; ++x)
		{
			const int u = from.x + x;
			const DWORD warm = sheet.mask[v * sheet.width + u];
			if (warm >> 24) lights.glass.push_back({ x, y, src[u], warm });
		}
	}
	return lights;
}

void DayLighting::Begin(double hour, const Weather::Sample& weather, const std::vector<const FishingUI*>& lines)
{
	_weather = weather;
	const auto season = DayClock::SeasonAt(weather.timeMs);
	_scenery.Begin(season);
	_glass.clear();
	hour = std::clamp(hour, 0., 24.);
	const double cloud = weather.clouds;
	const bool winter = season == Seasons::Season::Winter;
	const double sunless = 1. - Ramp(5., 7., hour) + Ramp(17., 19.5, hour);
	if (_water)
	{
		_fish.Prepare(weather.timeMs, winter, lines);
		// Use the same clock, cloud cover and daylight ramps as the sky.
		const double clear = weather.intensity > 0 ? 0. : 1. - cloud;
		_water->SetSun(season == Seasons::Season::Summer ? (1. - sunless) * clear : 0., weather.timeMs);
	}
	_active = _canvas.pixels && (hour < 7 || hour > 17 || ((cloud > 0 || _scenery.Drifting() || winter) && (!_indoor || _window)));
	if (!_active) return;
	const auto* b = Sky + 1;
	while (b->hour < hour) ++b;
	const auto& a = b[-1];
	const double t = Ramp(a.hour, b->hour, hour);
	_shadeAmount = Channel(255 * (std::max)(sunless, cloud));
	_lamps = Channel(255 * (1. - Ramp(5.4, 6.4, hour) + Ramp(18., 19., hour)));
	// Cool and soften the daylight before rain, keeping night lamps warm.
	const double storm = weather.storm ? weather.intensity : 0.;
	const double dim = cloud * (1. - .56 * sunless) * (1. + .44 * storm);
	// The same brief blue-white light reaches the street and the rooftop
	// window. Keep the room, HUD, and menus at their usual brightness.
	const double age = weather.lightningMs && weather.timeMs >= weather.lightningMs ?
		double(weather.timeMs - weather.lightningMs) : 1000.;
	const double flash = Ramp(0., 58., age) * (1. - Ramp(58., 580., age));
	auto mix = [t, dim, flash](double x, double y, double reduce, double haze) {
		const double base = (x + (y - x) * t) * (1 - reduce * dim) + dim * haze;
		return Channel(base + (224. + haze * 1.7 - base) * .24 * flash);
	};
	for (int i = 0; i < 256; ++i)
	{
		_outside.red[i] = mix(i*a.r + a.addR, i*b->r + b->addR, .33, 9) << 16;
		_outside.green[i] = mix(i*a.g + a.addG, i*b->g + b->addG, .24, 12) << 8;
		_outside.blue[i] = mix(i*a.b + a.addB, i*b->b + b->addB, .12, 18);
		_room.red[i] = Channel(i + sunless * (3 - .08*i)) << 16;
		_room.green[i] = Channel(i + sunless * (2 - .15*i)) << 8;
		_room.blue[i] = Channel(i + sunless * (6 - .21*i));
	}
}

void DayLighting::AfterHomeActor(HDC dc, Actor* actor)
{
	if (actor == _floor && _shade.pixels && _shadeAmount)
	{
		// Restore the original linoleum before edited tiles and furniture.
		const auto r = _floor->GetScreenRect();
		::AlphaBlend(dc, r.left, r.top, r.right - r.left, r.bottom - r.top,
			_shade.dc, 0, 0, r.right - r.left, r.bottom - r.top,
			{ AC_SRC_OVER, 0, BYTE(_shadeAmount), AC_SRC_ALPHA });
	}
	if (actor == _window && !_window->IsPlacementHidden())
		CaptureWindow(dc);
}

void DayLighting::CaptureWindow(HDC dc)
{
	const RECT r = _window->GetScreenRect();
	const int w = r.right - r.left, h = r.bottom - r.top;
	const auto& depth = _window->Depth();
	if (w <= 0 || h <= 0 || w > W || h > H || depth.size() != size_t(w) * h) return;
	// Snapshot the scenery and residents before flowers and foreground actors.
	if (!::BitBlt(_canvas.dc, 0, 0, w, h, dc, r.left, r.top, SRCCOPY)) return;
	::GdiFlush();
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
		{
			const int u = r.left + x, v = r.top + y;
			if (u >= 0 && v >= 0 && u < W && v < H && (depth[y*w + x] & 255) != 255)
			{
				auto& pixel = _canvas.pixels[y*W + x];
				_glass.push_back({ v*W + u, pixel, _outside.Apply(pixel) });
				pixel = _glass.back().outside;
			}
		}

	// Use the actual street coordinates and the existing cutout, so moving
	// the window in the editor also moves the rain behind its glass.
	if (_weather.intensity > 0 || _scenery.Drifting())
	{
		DrawWeather(_window->StreetRect(), VillageMap::Map(VillageMap::HillVillageId), {});
		for (auto& pixel : _glass)
			pixel.outside = _canvas.pixels[(pixel.offset / W - r.top) * W + pixel.offset % W - r.left];
	}
}

// This pass runs after edits and cast shadows but before buildings, creatures
// and all UI. The rooftop panorama and the window use their own sprite banks.
void DayLighting::AfterGround(HDC dc)
{
	const bool full = _scenery.NeedsGround();
	const bool fish = _water && _fish.Visible();
	if (!_canvas.pixels || (!full && !fish)) return;
	auto copy = [&](HDC dst, HDC src) {
		return full ? ::BitBlt(dst, 0, 0, W, H, src, 0, 0, SRCCOPY) != FALSE : _fish.CopyRegions(dst, src);
	};
	if (!copy(_canvas.dc, dc)) return;
	::GdiFlush();
	if (full)
	{
		if (_water && DayClock::SeasonAt(_weather.timeMs) == Seasons::Season::Winter)
			_water->PaintIce(_canvas.pixels);
		_scenery.PaintGround(_canvas.pixels);
	}
	if (fish) _fish.Paint(_canvas.pixels);
	copy(dc, _canvas.dc);
}

void DayLighting::Finish(HDC dc)
{
	if (!_active || !::BitBlt(_canvas.dc, 0, 0, W, H, dc, 0, 0, SRCCOPY)) return;
	::GdiFlush();
	const auto& grade = _indoor ? _room : _outside;
	DWORD* const end = _canvas.pixels + W*H;
	for (auto* pixel = _canvas.pixels; pixel != end; ++pixel)
	{
		const DWORD c = *pixel;
		if (_indoor && (c & 0xffffff) == 0x221e28) continue; // Space outside the walls.
		*pixel = grade.red[(c >> 16) & 255] | grade.green[(c >> 8) & 255] | grade.blue[c & 255];
	}
	// Apply the same outdoor grade exactly once through unobstructed glass.
	for (const auto& [offset, original, outside] : _glass)
		if (_canvas.pixels[offset] == _room.Apply(original))
			_canvas.pixels[offset] = outside;
	if (!_indoor && (_lamps || DayClock::SeasonAt(_weather.timeMs) == Seasons::Season::Winter)) Illuminate();
	if (!_indoor && (_weather.intensity > 0 || _scenery.Drifting()))
	{
		const auto camera = GET(SceneMgr)->GetCameraPos();
		const int left = int(camera.x) - W/2, top = int(camera.y) - H/2;
		DrawWeather({ left, top, left + W, top + H }, _map, _streetOrigin);
	}
	::BitBlt(dc, 0, 0, W, H, _canvas.dc, 0, 0, SRCCOPY);
}

void DayLighting::Illuminate()
{
	_halos.clear();
	const bool winter = DayClock::SeasonAt(_weather.timeMs) == Seasons::Season::Winter;
	// Local activation thresholds come from world coordinates, never the camera.
	for (const auto& [prop, sheet, base] : _sources)
	{
		const auto r = prop->GetScreenRect();
		if (r.right < -96 || r.bottom < -96 || r.left >= W+96 || r.top >= H+96) continue;
		const auto& lights = LightsFor(base ? base : prop->GetSprite(), *sheet);
		const auto anchor = prop->GetPos();
		const unsigned seed = unsigned(int(anchor.x) / 32) * 37u + unsigned(int(anchor.y) / 32) * 71u;
		// Winter window light comes through the glass even on a bright day.
		// Keep the outdoor lamps and light pools on their normal dusk timer.
		const int dusk = std::clamp((_lamps - int(seed % 155)) * 3, 0, 255);
		const int level = (winter && sheet->fixture == Fixture::Pane) ? (std::max)(dusk, 125) : dusk;
		if (!level) continue;
		for (const auto& [x, y, radius] : lights.bulbs)
			if (dusk) _halos.push_back({ r.left + x, r.top + y, radius, dusk, false });
		// Project down to the road, independent of which door frame is playing.
		if (sheet->fixture == Fixture::StreetLamp)
			_halos.push_back({ r.left + 6, r.bottom + 6, 66, level, true });
		else if (sheet->fixture == Fixture::Door)
			_halos.push_back({ (r.left + r.right) / 2, r.bottom + 4, 48, level, true });
		for (const auto& [x, y, original, warm] : lights.glass)
		{
			const int u = r.left + x, v = r.top + y;
			if (u < 0 || v < 0 || u >= W || v >= H) continue;
			auto& dst = _canvas.pixels[v * W + u];
			if (dst != _outside.Apply(original)) continue;
			// PNGs from ReadLayer already have premultiplied colour channels.
			const int keep = 255 - (int(warm >> 24) * level + 127) / 255;
			auto blend = [=](int shift) {
				const int a = int((dst >> shift) & 255), b = int((warm >> shift) & 255);
				return DWORD((a * keep + b * level + 127) / 255) << shift;
			};
			dst = blend(16) | blend(8) | blend(0);
		}
	}
	// All panes are resolved before halos so neighbouring lights can overlap.
	for (const auto& point : _halos)
		Glow(point.x, point.y, point.radius, point.level, point.ground);
}

void DayLighting::Glow(int x, int y, int radius, int strength, bool ground)
{
	// Small, stepped pools of light keep the 1px ink legible.
	const int rr = radius * radius;
	const int x0 = (std::max)(0, x-radius), x1 = (std::min)(W, x+radius+1);
	const int y0 = (std::max)(0, y-radius), y1 = (std::min)(H, y+radius+1);
	for (int j = y0; j < y1; ++j)
	{
		const int dy = (j - y) * (ground ? 2 : 1);
		for (int i = x0; i < x1; ++i)
		{
			const int dx = i - x;
			const int remaining = rr - dx*dx - dy*dy;
			if (remaining <= 0) continue;
			const int band = (remaining * 9) / rr;
			const int amount = (band * band * strength) / (ground ? 188 : 270);
			auto& c = _canvas.pixels[j*W + i];
			const int red = (c >> 16) & 255, green = (c >> 8) & 255, blue = c & 255;
			const int warmth = (std::min)(amount, (red + green) / 2);
			c = (((std::min)(255, red + red*warmth/124)) << 16) |
				(((std::min)(255, green + green*warmth/252)) << 8) | blue;
		}
	}
}
