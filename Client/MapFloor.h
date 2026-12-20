#pragma once
#include "Actor.h"
#include "../Common/VillageMap.h"

class Sprite;

// A sparse visual layer on top of the original ground, below shadows and map objects.
class MapFloor final : public Actor
{
public:
	MapFloor(VillageMap::Id map, Sprite& source, VillageMap::FloorTiles saved,
		const VillageMap::FloorTiles* draft);
	void Render(HDC dc) override;
	void DrawVisible(HDC dc, bool includeBase);
	void DrawTile(HDC dc, int x, int y, int source);
	const VillageMap::FloorTiles& Tiles() const { return _tiles; }

	// The two outdoor maps supply a clean terrain layer for both brushes and shadow removal.
	static bool ReadLayer(const std::wstring& path, Vec2Int size, std::vector<DWORD>& pixels);
	const std::vector<DWORD>& CleanTerrain();

private:
	VillageMap::Id _map;
	Sprite& _source;
	VillageMap::FloorTiles _saved;
	const VillageMap::FloorTiles& _tiles;
	std::vector<DWORD> _base;
	bool _checked = false;
};
