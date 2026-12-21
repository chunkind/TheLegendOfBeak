#include "pch.h"
#include "MapEditScene.h"
#include "MapFloor.h"

namespace
{
	// References to the shipped floor art, without any objects, characters or grid marks.
	// New maps can use the eyedropper anywhere, even outside these initial swatches.
	using Samples = std::array<POINT, 5>;
	Samples SamplesFor(VillageMap::Id id)
	{
		using namespace VillageMap;
		switch (id)
		{
		case 1: return {{{6,85}, {10,89}, {34,76}, {82,93}, {34,61}}};
		case 2: return {{{5,59}, {5,65}, {25,42}, {44,14}, {20,20}}};
		case Neuti95Id: return {{{39,44}, {20,30}, {56,73}, {80,15}, {41,54}}};
		case NorthForestId: return {{{9,10}, {16,27}, {22,19}, {9,9}, {24,12}}};
		case BlueHouseId: return {{{9,8}, {14,7}, {4,6}, {16,9}, {3,4}}};
		case HeroHomeId: return {{{9,8}, {13,5}, {4,6}, {16,4}, {5,9}}};
		case OldHouseRoofId: return {{{10,10}, {12,9}, {14,11}, {16,13}, {9,8}}};
		case OldHouseFirstId: return {{{8,6}, {3,3}, {9,7}, {10,8}, {11,9}}};
		case OldHouseSecondId: return {{{8,6}, {3,4}, {9,7}, {10,8}, {11,9}}};
		case SchoolFirstId: return {{{10,7}, {36,8}, {20,19}, {5,9}, {23,16}}};
		case SchoolSecondId: return {{{10,7}, {10,8}, {10,9}, {5,9}, {23,16}}};
		default:
			if (IsShopInterior(id)) return {{{5,5}, {6,5}, {3,7}, {8,7}, {10,10}}};
			if (IsNeighborHome(id))
			{
				POINT tile{15,4};
				if (id == 13 || id == 15 || id == 18 || id == 19) tile = {3,3};
				if (id == 17) tile = {9,10};
				if (IsHillHome(id))
				{
					// Even the shallow kitchens have a complete tile on row 3.
					const bool left = id == 21 || id == 23 || id == 26 || id == 27 || id == 29;
					tile = { left ? 3 : 15, 3 };
				}
				return {{{8,6}, tile, {9,7}, {10,8}, {11,9}}};
			}
			return {{{1,1}, {2,1}, {3,1}, {4,1}, {5,1}}};
		}
	}

	int SourceAt(const VillageMap::FloorTiles& tiles, int dest)
	{
		const auto it = tiles.find(dest);
		return it == tiles.end() ? dest : it->second;
	}

	void SetSource(VillageMap::FloorTiles& tiles, int dest, int source)
	{
		if (dest == source) tiles.erase(dest);
		else tiles[dest] = source;
	}
}

std::array<int, 5> MapEditScene::FloorSamples() const
{
	const auto points = SamplesFor(_mapId);
	std::array<int, 5> result{};
	for (size_t i = 0; i < points.size(); ++i)
		result[i] = points[i].y * VillageMap::Columns(_mapId) + points[i].x;
	return result;
}

void MapEditScene::DrawFloorSample(HDC dc, int x, int y, int source) const
{
	if (_floor) _floor->DrawTile(dc, x, y, source);
}

void MapEditScene::DrawFloorCursor(HDC dc, Vec2Int cell) const
{
	if (_pan || cell.x < 0 || _drag == Drag::Mini || _drag == Drag::Pan) return;
	constexpr int size = VillageMap::CellSize;
	const int x = int(_pos.x) + cell.x * size, y = int(_pos.y) + cell.y * size;
	RECT r{ x, y, x + size, y + size };
	const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
	const auto old = ::SetDCBrushColor(dc, RGB(17, 34, 49));
	::FrameRect(dc, &r, brush);
	::InflateRect(&r, -1, -1);
	::SetDCBrushColor(dc, _floorTool == FloorTool::Reset ? RGB(255, 136, 112) :
		_floorTool == FloorTool::Pick ? RGB(102, 226, 195) : RGB(255, 208, 114));
	::FrameRect(dc, &r, brush);
	::SetDCBrushColor(dc, old);
}

void MapEditScene::PickFloor(Vec2Int cell)
{
	auto& draft = _maps.at(_mapId);
	const int w = VillageMap::Columns(_mapId);
	// Store an immutable source, never a chain of references to other edits.
	draft.floorBrush = SourceAt(draft.floorTiles, cell.y * w + cell.x);
	_floorTool = FloorTool::Paint;
	_pan = false;
	_message = std::format(L"바닥 ({}, {})을 선택했습니다. 드래그해서 칠하세요.", cell.x, cell.y);
}

void MapEditScene::PaintFloor(Vec2Int cell)
{
	auto& draft = _maps.at(_mapId);
	const int dest = cell.y * VillageMap::Columns(_mapId) + cell.x;
	const int source = _floorTool == FloorTool::Reset ? dest : draft.floorBrush;
	const int previous = SourceAt(draft.floorTiles, dest);
	// The brush is fixed for the stroke, so revisiting a cell is a no-op.
	if (previous == source) return;
	_stroke.floorCells.emplace_back(dest, previous);
	SetSource(draft.floorTiles, dest, source);
	draft.floorDirty = true;
}

void MapEditScene::SwapFloorStroke(Change& stroke)
{
	auto& draft = _maps.at(_mapId);
	for (auto& [dest, source] : stroke.floorCells)
	{
		const int before = SourceAt(draft.floorTiles, dest);
		SetSource(draft.floorTiles, dest, source);
		source = before;
	}
	draft.floorDirty = draft.floorTiles != draft.savedFloor;
}

void MapEditScene::SaveOrReloadFloor(bool reload)
{
	auto& draft = _maps.at(_mapId);
	if (reload)
	{
		draft.floorTiles = VillageMap::ReadFloorTiles(_mapId);
		draft.floorHistory = {};
		draft.floorLoadFailed = false;
	}
	else
	{
		if (draft.floorLoadFailed || VillageMap::ReadFloorTiles(_mapId) != draft.savedFloor)
		{
			_message = L"바닥 파일을 확인하고 다시 불러온 뒤 저장하세요.";
			return;
		}
		VillageMap::SaveFloorTiles(_mapId, draft.floorTiles);
	}
	draft.savedFloor = draft.floorTiles;
	draft.floorDirty = false;
	_message = reload ? L"이 맵의 바닥 타일을 불러왔습니다." :
		L"바닥을 저장했습니다. 게임에서 이 맵에 다시 들어가면 적용됩니다.";
}
