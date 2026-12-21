#include "pch.h"
#include "MapEditScene.h"
#include "PlacementShadows.h"
#include "SpriteActor.h"
#include "Sprite.h"
#include <algorithm>
#include <cmath>

namespace
{
	constexpr int Cell = VillageMap::CellSize;
	constexpr unsigned FirstCopy = VillageMap::AddedPlacementBase;

	bool Editable(VillageMap::Id map, const VillageMap::DrawOrderKey& key)
	{
		// The home needs exactly one bed and one aquarium. Residents use their own tables.
		return key.first != L"neuti95_people" && !(map == VillageMap::HeroHomeId &&
			(key.first == L"hero_home_bed" || key.first == L"hill_aquarium"));
	}
}

bool MapEditScene::CanEditProp() const
{
	return _selected && Editable(_mapId, _propKeys.at(_selected));
}

void MapEditScene::BuildPalette()
{
	_palette.clear();
	_palettePage = _paletteTab = 0;
	// Use the sprite cache's identity to list each image once, including deleted originals.
	// Prefer unclipped templates with a pivot near the base over trees cut off at a map edge.
	auto score = [&](SpriteActor* prop) {
		const auto origin = _origins.at(prop);
		const auto r = prop->GetBoundsAt(origin);
		const bool clipped = r.left < 0 || r.top < 0 || r.right > VillageMap::Columns(_mapId) * Cell ||
			r.bottom > VillageMap::Rows(_mapId) * Cell;
		return (clipped ? 10000 : 0) + abs(int(origin.y) + Cell / 2 - int(r.bottom));
	};
	std::unordered_map<Sprite*, size_t> seen;
	for (auto* actor : _placementOrder)
	{
		const auto key = _propKeys.find(actor);
		if (key == _propKeys.end() || !Editable(_mapId, key->second)) continue;
		auto* prop = static_cast<SpriteActor*>(actor);
		const auto [it, fresh] = seen.emplace(prop->GetSprite(), _palette.size());
		if (fresh) _palette.push_back(prop);
		else if (score(prop) < score(_palette[it->second])) _palette[it->second] = prop;
	}
}

void MapEditScene::SyncAdditions(bool reload)
{
	// Keep templates alive even when hidden. Only added actors enter and leave the scene.
	const auto& added = _maps.at(_mapId).positions.added;
	_placementOrder.resize(_originalCount);
	for (auto it = _copies.begin(); it != _copies.end(); )
	{
		if (!reload && added.contains(it->first)) { ++it; continue; }
		auto* prop = it->second;
		if (_selected == prop) _selected = nullptr;
		if (_shadows) _shadows->UnbindCopy(*prop);
		_propKeys.erase(prop);
		_origins.erase(prop);
		RemoveActor(prop);
		it = _copies.erase(it);
	}
	for (const auto& [key, item] : added)
	{
		if (const auto it = _copies.find(key); it != _copies.end())
		{
			_placementOrder.push_back(it->second);
			continue;
		}
		const auto it = _originals.find({ key.first, item.source });
		if (it == _originals.end()) continue;
		auto* source = it->second;
		auto* prop = GameResources::CreatePlacementCopy(_mapId, *source, _origins.at(source), item.shift, _shadows);
		_origins.emplace(prop, prop->GetPos());
		_copies.emplace(key, prop);
		_propKeys.emplace(prop, key);
		AddActor(prop);
		_placementOrder.push_back(prop);
	}
}

void MapEditScene::SelectProp(const PropKey& key)
{
	const auto& lookup = key.second >= FirstCopy ? _copies : _originals;
	const auto it = lookup.find(key);
	_selected = it == lookup.end() || it->second->IsPlacementHidden() ? nullptr : it->second;
}

// The same operation handles undo and redo. A removed copy carries its original and moved positions.
void MapEditScene::TogglePlacement(Change& change)
{
	auto& layout = _maps.at(_mapId).positions;
	const auto& key = change.prop;
	if (key.second < FirstCopy)
	{
		if (!layout.removed.erase(key)) layout.removed.insert(key);
	}
	else if (change.addition)
	{
		layout.added.emplace(key, *change.addition);
		change.addition.reset();
		if (change.offset != Offset{}) layout.offsets[key] = change.offset;
	}
	else
	{
		change.addition = layout.added.at(key);
		layout.added.erase(key);
		auto moved = layout.offsets.extract(key);
		change.offset = moved.empty() ? Offset{} : moved.mapped();
	}
	if (key.second >= FirstCopy) SyncAdditions();
}

void MapEditScene::EditPlacement(Change change)
{
	auto& draft = _maps.at(_mapId);
	if (draft.positionLoadFailed || !Editable(_mapId, change.prop)) return;
	change.togglePlacement = true;
	TogglePlacement(change);
	ApplyPlacements();
	SelectProp(change.prop);
	draft.positionHistory.Push(std::move(change));
	_message.clear();
	_confirmReload = false;
}

void MapEditScene::PickPaletteItem(SpriteActor* source, bool restore)
{
	_pan = false;
	_placing = nullptr;
	if (restore)
	{
		Change change;
		change.prop = _propKeys.at(source);
		if (!source->IsPlacementHidden()) return;
		EditPlacement(std::move(change));
		RevealSelection();
		_message = L"기존 물체를 복원했습니다. 위치 저장을 누르면 게임에 적용됩니다.";
	}
	else
	{
		_selected = nullptr;
		_placing = source;
		_message.clear();
	}
}

void MapEditScene::DuplicateProp()
{
	if (!CanEditProp() || _maps.at(_mapId).positionLoadFailed) return;
	auto key = _propKeys.at(_selected);
	if (key.second >= FirstCopy)
		key.second = _maps.at(_mapId).positions.added.at(key).source;
	PickPaletteItem(_originals.at(key), false);
}

void MapEditScene::DeleteProp()
{
	if (!CanEditProp() || _maps.at(_mapId).positionLoadFailed) return;
	Change change;
	change.prop = _propKeys.at(_selected);
	const bool original = change.prop.second < FirstCopy;
	EditPlacement(std::move(change));
	_message = original ? L"삭제 완료   ·   Ctrl+Z 또는 추가 > 삭제함에서 복원   ·   충돌과 포탈은 남아 있습니다." :
		L"삭제 완료   ·   Ctrl+Z로 복원   ·   충돌과 포탈은 남아 있습니다.";
}

MapEditScene::Offset MapEditScene::PlacementShift(Vec2Int cell) const
{
	// Snap the bottom center of the image to a cell without changing the source's pivot or odd offsets.
	const auto origin = _origins.at(_placing);
	const auto r = _placing->GetBoundsAt(origin);
	const int x = int(std::floor((r.left + r.right) / (2.f * Cell)));
	const int y = int(std::floor((r.bottom - Cell / 2) / float(Cell)));
	return GameResources::ClampOffset(_mapId, *_placing, origin, { cell.x - x, cell.y - y });
}

void MapEditScene::PlaceProp(Vec2Int cell, bool repeat)
{
	auto& draft = _maps.at(_mapId);
	if (!_placing || draft.positionLoadFailed) return;
	auto& layout = draft.positions;
	const auto& source = _propKeys.at(_placing);
	// Saving draw order and saving placement are independent. Never recycle an ID with a saved order.
	while (layout.nextId < FirstCopy && (draft.orders.contains({ source.first, FirstCopy + layout.nextId }) ||
		draft.savedOrders.contains({ source.first, FirstCopy + layout.nextId })))
		++layout.nextId;
	if (layout.nextId >= FirstCopy)
	{
		_message = L"새 물체 번호를 할당할 수 없습니다.";
		return;
	}
	Change change;
	change.prop = { source.first, FirstCopy + layout.nextId++ };
	change.addition = VillageMap::AddedPlacement{ source.second, PlacementShift(cell) };
	EditPlacement(std::move(change));
	if (!repeat)
	{
		_placing = nullptr;
		_message = L"배치 완료   ·   위치 저장을 누르세요. 충돌과 포탈은 별도로 설정합니다.";
	}
}

void MapEditScene::DrawPlacementPreview(HDC dc, Vec2Int cell) const
{
	if (!_placing || cell.x < 0 || _pan || _menu || _drag != Drag::None) return;
	auto anchor = GameResources::OffsetPosition(_origins.at(_placing), PlacementShift(cell)) + _pos;
	_placing->RenderPreview(dc, anchor, 183);
	auto rect = _placing->GetBoundsAt(anchor);
	const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
	::InflateRect(&rect, 2, 2);
	::SetDCBrushColor(dc, RGB(20, 34, 44));
	::FrameRect(dc, &rect, brush);
	::InflateRect(&rect, -1, -1);
	::SetDCBrushColor(dc, RGB(102, 226, 195));
	::FrameRect(dc, &rect, brush);
}
