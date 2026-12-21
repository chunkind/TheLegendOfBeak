#pragma once
#include "../Common/VillageMap.h"
#include "Weather.h"
#include "SeasonScenery.h"
#include "FishShadows.h"
#include <map>
#include <vector>

class Scene;
class Actor;
class Sprite;
class SpriteActor;
class RooftopResidents;
class WaterShimmer;

// One 1x composition pass per frame, between the world and its labels.
class DayLighting final
{
public:
	DayLighting(Scene& scene, VillageMap::Id map, RooftopResidents* view);
	void Begin(double hour, const Weather::Sample& weather, const std::vector<const FishingUI*>& lines);
	void Forget(Actor* actor);
	bool AtHome() const { return _window && _active; }
	void AfterHomeActor(HDC dc, Actor* actor);
	void AfterGround(HDC dc);
	void Finish(HDC dc);

private:
	struct Surface
	{
		Surface() = default;
		~Surface();
		Surface(const Surface&) = delete;
		Surface& operator=(const Surface&) = delete;
		bool Create(int width, int height);
		HDC dc = nullptr;
		HBITMAP bitmap = nullptr;
		DWORD* pixels = nullptr;
	};
	struct Grade
	{
		DWORD red[256], green[256], blue[256];
		DWORD Apply(DWORD c) const { return red[(c >> 16) & 255] | green[(c >> 8) & 255] | blue[c & 255]; }
	};
	struct Bulb { int x, y, radius; };
	struct Glaze { int x, y; DWORD original, warm; };
	struct Lights
	{
		std::vector<Bulb> bulbs;
		std::vector<Glaze> glass;
	};
	enum class Fixture { Pane, StreetLamp, Door };
	struct Sheet
	{
		int width;
		Fixture fixture;
		std::vector<DWORD> mask;
		std::vector<Bulb> bulbs;
	};
	struct Source { SpriteActor* actor; const Sheet* sheet; Sprite* base; };

	void LoadSheet(const std::wstring& key, const std::wstring& name);
	const Lights& LightsFor(Sprite* frame, const Sheet& sheet);
	void Illuminate();
	void Glow(int x, int y, int radius, int strength, bool ground);
	void CaptureWindow(HDC dc);
	void DrawWeather(RECT view, const VillageMap::MapInfo& map, Vec2Int offset);
	void DrawLightning(uint64 strike, int ageMs);
	void DrawRain(RECT view, const VillageMap::MapInfo& map, Vec2Int offset);
	const VillageMap::MapInfo& _map;
	SeasonScenery _scenery;
	FishShadows _fish;
	WaterShimmer* _water = nullptr;
	Weather::Sample _weather;
	Vec2Int _streetOrigin{};
	struct OutdoorPixel { int offset; DWORD original, outside; };
	std::vector<OutdoorPixel> _glass;
	Surface _canvas, _shade;
	Grade _outside{}, _room{};
	bool _indoor = false, _active = false;
	int _shadeAmount = 0, _lamps = 0;
	RooftopResidents* _window = nullptr;
	SpriteActor* _floor = nullptr;
	std::map<HDC, Sheet> _sheets;
	std::map<Sprite*, Lights> _frames;
	std::vector<Source> _sources;
	struct GlowPoint { int x, y, radius, level; bool ground; };
	std::vector<GlowPoint> _halos;
};
