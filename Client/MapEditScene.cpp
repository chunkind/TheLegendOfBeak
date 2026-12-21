#include "pch.h"
#include "MapEditScene.h"
#include "PlayerArt.h"
#include "MapEditCanvas.h"
#include "MapFloor.h"
#include "MapSettingsDialog.h"
#include "SpriteActor.h"
#include "ResMgr.h"
#include "Core.h"
#include "Actor.h"
#include "SceneMgr.h"
#include "InputMgr.h"
#include <shellapi.h>

#pragma comment(lib, "shell32.lib")

namespace
{
	using MapEditCanvas::View;
	constexpr int Cell = VillageMap::CellSize;
	constexpr int ViewWidth = View.right - View.left;
	constexpr int ViewHeight = View.bottom - View.top;
	using Portal = VillageMap::Portal;

	bool SameSource(const Portal& a, const Portal& b)
	{
		return a.from == b.from && a.x == b.x && a.y == b.y && a.direction == b.direction;
	}

	bool SameLink(const Portal& a, const Portal& b)
	{
		return SameSource(a, b) && a.to == b.to && a.destX == b.destX && a.destY == b.destY;
	}

	Portal Reverse(const Portal& link)
	{
		char dir = link.direction == 'L' ? 'R' : link.direction == 'R' ? 'L' : link.direction == 'U' ? 'D' : 'U';
		return { link.to, link.destX, link.destY, dir, link.from, link.x, link.y };
	}
}

MapEditScene::~MapEditScene()
{
	for (auto font : { _font, _bold, _small })
		if (font) ::DeleteObject(font);
}

void MapEditScene::Init()
{
	auto font = [](int size, int weight) {
		return ::CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Malgun Gothic");
	};
	_font = font(14, FW_SEMIBOLD);
	_bold = font(16, FW_BOLD);
	_small = font(13, FW_NORMAL);
	auto* resources = GET(ResMgr);
	auto* idle = resources->LoadTexture(PlayerArt::Woodi.Key(L"Idle"), PlayerArt::Woodi.Sheet(L"idle"));
	_playerPreview = resources->CreateSprite(L"MapEditPlayer", idle, 0, 64, 64, 64);
	_portals = VillageMap::Data().portals;
	ShowMap(VillageMap::Data().startMap);
	Super::Init();
}

void MapEditScene::ShowMap(Id id)
{
	if (id == _mapId) return;
	auto& draft = _maps[id];
	const auto& data = VillageMap::Data();
	const bool first = draft.tiles.GetMapSize().x == 0;
	if (first)
	{
		VillageMap::LoadMap(draft.tiles, id);
		try
		{
			draft.savedFloor = VillageMap::ReadFloorTiles(id);
			draft.floorTiles = draft.savedFloor;
		}
		catch (const std::exception&)
		{
			draft.floorLoadFailed = true;
		}
		try
		{
			draft.savedOrders = VillageMap::ReadDrawOrders(id);
			draft.orders = draft.savedOrders;
		}
		catch (const std::exception&)
		{
			// Keep collision and portal editing available, but never overwrite a broken file.
			draft.orderLoadFailed = true;
		}
		try
		{
			draft.savedPositions = VillageMap::ReadPlacementLayout(id);
			draft.positions = draft.savedPositions;
		}
		catch (const std::exception&)
		{
			draft.positionLoadFailed = true;
		}
	}

	_selected = nullptr;
	_previewCell = { -1, -1 };
	_placing = nullptr;
	_paletteOpen = false;
	_originals.clear();
	_copies.clear();
	_propKeys.clear();
	_origins.clear();
	_placementOrder.clear();
	for (auto& actors : _actors)
		while (!actors.empty())
			RemoveActor(actors.back());
	const bool switching = _mapId != 0;
	_mapId = id;
	_nextPortal = 0;
	GET(SceneMgr)->SetCameraPos({ GWinSizeX / 2.f, GWinSizeY / 2.f });
	if (first) draft.floorBrush = FloorSamples().front();
	_floorTool = FloorTool::Paint;
	const auto layers = GameResources::AddMap(*this, id, &_propKeys, &draft.floorTiles);
	_floor = layers.floor;
	_shadows = layers.shadows;
	_preview = new SpriteActor();
	_preview->SetPivot({ 32, 48 });
	_preview->SetAlpha(true);
	AddActor(_preview);
	_placementOrder = _actors[LAYER_OBJECT];
	_pos = {};
	_originalCount = _placementOrder.size();
	for (const auto& [prop, key] : _propKeys)
	{
		_origins.emplace(prop, prop->GetPos());
		_originals.emplace(key, static_cast<SpriteActor*>(prop));
	}
	BuildPalette();
	SyncAdditions();
	ApplyPlacements();
	if (!first)
		ScrollTo(draft.scroll);
	else if (id == data.startMap)
		Center(data.spawnX, data.spawnY);
	else
	{
		// Open a new destination near an entrance, even for a one-way connection.
		auto entry = std::find_if(_portals.begin(), _portals.end(), [=](const Portal& p) { return p.to == id; });
		if (entry != _portals.end()) Center(entry->destX, entry->destY);
		else Center(VillageMap::Columns(id) / 2, VillageMap::Rows(id) / 2);
	}
	if (switching)
		for (auto& actors : _actors)
			for (auto* actor : actors) actor->BeginPlay();
}

void MapEditScene::ScrollTo(Vec2 pos)
{
	const int width = VillageMap::Columns(_mapId) * Cell;
	const int height = VillageMap::Rows(_mapId) * Cell;
	pos.x = std::clamp(pos.x, float((std::min)(View.right - width, View.left)), float(View.left));
	pos.y = std::clamp(pos.y, float((std::min)(View.bottom - height, View.top)), float(View.top));
	const Vec2 delta = pos - _pos;
	if (delta.x != 0 || delta.y != 0)
		for (auto& actors : _actors)
			for (auto* actor : actors)
				actor->SetPos(actor->GetPos() + delta);

	_maps.at(_mapId).scroll = _pos = pos;
}

void MapEditScene::Center(int x, int y)
{
	ScrollTo({ float(View.left + ViewWidth / 2 - x * Cell), float(View.top + ViewHeight / 2 - y * Cell) });
}

void MapEditScene::FocusPortal()
{
	for (size_t n = 0; n < _portals.size(); ++n)
	{
		const auto& p = _portals[_nextPortal++ % _portals.size()];
		if (p.from != _mapId) continue;
		Center(p.x, p.y);
		if (!_source)
		{
			_direction = p.direction;
			_message = std::format(L"출발 ({}, {})   →   {} ({}, {})", p.x, p.y, VillageMap::Map(p.to).name, p.destX, p.destY);
		}
		return;
	}
	_message = L"이 맵에는 출발 포탈이 없습니다.";
}

POINT MapEditScene::Mouse() const
{
	auto input = GET(InputMgr);
	return input->IsMouseInViewport() ? input->GetMousePos() : POINT{ -1, -1 };
}

Vec2Int MapEditScene::CursorCell() const
{
	const auto mouse = Mouse();
	if (_menu || _paletteOpen || !::PtInRect(&View, mouse)) return { -1, -1 };
	const int x = (mouse.x - int(_pos.x)) / Cell;
	const int y = (mouse.y - int(_pos.y)) / Cell;
	if (x >= VillageMap::Columns(_mapId) || y >= VillageMap::Rows(_mapId))
		return { -1, -1 };
	return { x, y };
}

bool MapEditScene::HasEdits() const
{
	if (_portalsDirty || !_stroke.cells.empty() || !_stroke.floorCells.empty()) return true;
	if (_drag == Drag::Prop && _dragOffset != _dragStart) return true;
	return std::any_of(_maps.begin(), _maps.end(), [](const auto& entry) {
		return entry.second.dirty || entry.second.floorDirty || entry.second.orderDirty || entry.second.positionDirty;
	});
}

void MapEditScene::History::Push(Change change)
{
	if (undo.size() == 64) undo.erase(undo.begin());
	undo.push_back(std::move(change));
	redo.clear();
}

void MapEditScene::RefreshDirty()
{
	const auto& saved = VillageMap::Data().portals;
	_portalsDirty = !std::equal(saved.begin(), saved.end(), _portals.begin(), _portals.end(), SameLink);

	auto& draft = _maps.at(_mapId);
	const auto& grid = draft.tiles.GetTiles();
	const auto& rows = VillageMap::Map(_mapId).grid;
	draft.dirty = false;
	for (int y = 0; y < VillageMap::Height; ++y)
		for (int x = 0; x < VillageMap::Width; ++x)
			if (grid[y][x].value != rows[y][x] - '0')
			{
				draft.dirty = true;
				return;
			}
}

// Restore placement order before each edit so a reset also restores ties on the same row.
void MapEditScene::ApplyPlacements()
{
	auto& draft = _maps.at(_mapId);
	_actors[LAYER_OBJECT] = _placementOrder;
	for (const auto& [actor, key] : _propKeys)
	{
		const auto it = draft.orders.find(key);
		actor->SetDrawOrder(it == draft.orders.end() ? 0 : it->second);
		const auto origin = _origins.at(actor);
		auto pos = origin;
		auto* prop = static_cast<SpriteActor*>(actor);
		prop->SetPlacementHidden(draft.positions.removed.contains(key));
		if (auto move = draft.positions.offsets.find(key); move != draft.positions.offsets.end())
			pos = GameResources::OffsetPosition(origin, GameResources::ClampOffset(_mapId, *prop, origin, move->second));
		actor->SetPos(pos + _pos);
	}
	// An unused serial is not a visible change when an addition is undone.
	draft.positionDirty = draft.positions.offsets != draft.savedPositions.offsets ||
		draft.positions.added != draft.savedPositions.added || draft.positions.removed != draft.savedPositions.removed;
	draft.orderDirty = draft.orders != draft.savedOrders;
}

void MapEditScene::ChangeOrder(int order)
{
	auto& draft = _maps.at(_mapId);
	if (!_selected || draft.orderLoadFailed || order == _selected->GetDrawOrder() ||
		order < -VillageMap::MaxDrawOrder || order > VillageMap::MaxDrawOrder)
		return;

	Change change;
	change.prop = _propKeys.at(_selected);
	change.order = _selected->GetDrawOrder();
	if (order)
		draft.orders[change.prop] = order;
	else
		draft.orders.erase(change.prop);
	draft.orderHistory.Push(std::move(change));
	ApplyPlacements();
}

void MapEditScene::SaveOrReloadOrders(bool reload)
{
	auto& draft = _maps.at(_mapId);
	if (reload)
	{
		draft.orders = VillageMap::ReadDrawOrders(_mapId);
		draft.orderHistory = {};
		draft.orderLoadFailed = false;
	}
	else
	{
		if (draft.orderLoadFailed || VillageMap::ReadDrawOrders(_mapId) != draft.savedOrders)
		{
			_message = L"순서 파일을 확인하고 다시 불러온 뒤 저장하세요.";
			return;
		}
		VillageMap::SaveDrawOrders(_mapId, draft.orders);
	}
	draft.savedOrders = draft.orders;
	ApplyPlacements();
	_message = reload ? L"이 맵의 그리기 순서를 불러왔습니다." :
		L"순서를 저장했습니다. 게임에서 이 맵에 다시 들어가면 적용됩니다.";
}

MapEditScene::Offset MapEditScene::SelectedOffset() const
{
	if (!_selected) return {};
	if (_drag == Drag::Prop) return _dragOffset;
	const auto& positions = _maps.at(_mapId).positions.offsets;
	const auto it = positions.find(_propKeys.at(_selected));
	return it == positions.end() ? Offset{} : it->second;
}

MapEditScene::Offset MapEditScene::LimitPosition(Offset offset) const
{
	offset = GameResources::ClampOffset(_mapId, *_selected, _origins.at(_selected), offset);
	if (_mapId == VillageMap::HeroHomeId && _propKeys.at(_selected).first == L"hero_home_bed"
		&& !VillageMap::ValidBedOffset(offset))
		return SelectedOffset();
	return offset;
}

void MapEditScene::ChangePosition(Offset offset)
{
	auto& draft = _maps.at(_mapId);
	if (!_selected || draft.positionLoadFailed) return;
	const auto target = LimitPosition(offset);
	const auto before = SelectedOffset();
	if (before == target)
	{
		if (target != offset) _message = L"이 위치에서는 더 옮길 수 없습니다.";
		return;
	}
	Change change;
	change.prop = _propKeys.at(_selected);
	change.offset = before;
	if (target == Offset{}) draft.positions.offsets.erase(change.prop);
	else draft.positions.offsets[change.prop] = target;
	draft.positionHistory.Push(std::move(change));
	ApplyPlacements();
	RevealSelection();
}

void MapEditScene::RevealSelection()
{
	if (!_selected) return;
	auto rect = _selected->GetScreenRect();
	RECT visible;
	if (!::IntersectRect(&visible, &rect, &View))
		Center(((rect.left + rect.right) / 2 - int(_pos.x)) / Cell,
			((rect.top + rect.bottom) / 2 - int(_pos.y)) / Cell);
}

void MapEditScene::SaveOrReloadPositions(bool reload)
{
	auto& draft = _maps.at(_mapId);
	if (reload)
	{
		draft.positions = VillageMap::ReadPlacementLayout(_mapId);
		_selected = nullptr;
		_placing = nullptr;
		SyncAdditions(true);
		draft.positionHistory = {};
		draft.positionLoadFailed = false;
	}
	else
	{
		if (draft.positionLoadFailed || VillageMap::ReadPlacementLayout(_mapId) != draft.savedPositions)
		{
			_message = L"위치 파일을 확인하고 다시 불러온 뒤 저장하세요.";
			return;
		}
		VillageMap::SavePlacementLayout(_mapId, draft.positions);
	}
	draft.savedPositions = draft.positions;
	ApplyPlacements();
	RevealSelection();
	_message = reload ? L"이 맵의 건물과 소품 위치를 불러왔습니다." :
		_mapId == VillageMap::HeroHomeId ? L"위치 저장 완료. 침대를 옮긴 경우 게임과 서버를 다시 시작하세요." :
		L"위치 저장 완료. 맵에 다시 들어가면 적용됩니다. 충돌과 포탈은 별도로 조정하세요.";
}

SpriteActor* MapEditScene::PickProp(POINT mouse, SpriteActor* after) const
{
	// Walk the same list as the renderer, front to back. Repeated clicks cycle through overlaps.
	const auto& actors = _actors[LAYER_OBJECT];
	SpriteActor* first = nullptr;
	for (auto it = actors.rbegin(); it != actors.rend(); ++it)
	{
		if (!_propKeys.contains(*it)) continue;
		auto* prop = static_cast<SpriteActor*>(*it);
		if (!prop->HitTestPixel(mouse)) continue;
		if (!first) first = prop;
		if (!after) return prop;
		if (after == prop) after = nullptr;
	}
	return first;
}

void MapEditScene::DrawSelection(HDC hdc) const
{
	auto outline = [hdc](const SpriteActor* prop, COLORREF color)
	{
		auto r = prop->GetScreenRect();
		const auto brush = static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
		::SetDCBrushColor(hdc, RGB(20, 34, 44));
		::InflateRect(&r, 2, 2);
		::FrameRect(hdc, &r, brush);
		::InflateRect(&r, -1, -1);
		::SetDCBrushColor(hdc, color);
		::FrameRect(hdc, &r, brush);
	};
	if (!_pan && !_menu && _drag == Drag::None && CursorCell().x >= 0)
	{
		if (auto* hover = PickProp(Mouse(), nullptr); hover && hover != _selected)
			outline(hover, RGB(102, 226, 195));
	}
	if (_selected)
		outline(_selected, RGB(255, 208, 114));
}

void MapEditScene::Undo(bool redo)
{
	auto& draft = _maps.at(_mapId);
	auto& history = _mode == Mode::Portals ? _linkHistory :
		_mode == Mode::Floor ? draft.floorHistory :
		_mode == Mode::Order ? draft.orderHistory :
		_mode == Mode::Position ? draft.positionHistory : draft.history;
	auto& from = redo ? history.redo : history.undo;
	auto& to = redo ? history.undo : history.redo;
	if (from.empty()) return;
	auto& change = from.back();
	if (_mode == Mode::Order || _mode == Mode::Position)
	{
		if (change.togglePlacement)
			TogglePlacement(change);
		else if (_mode == Mode::Position)
		{
			auto& offset = draft.positions.offsets[change.prop];
			std::swap(offset, change.offset);
			if (offset == Offset{}) draft.positions.offsets.erase(change.prop);
		}
		else
		{
			std::swap(draft.orders[change.prop], change.order);
			if (draft.orders.at(change.prop) == 0) draft.orders.erase(change.prop);
		}
		ApplyPlacements();
		SelectProp(change.prop);
		if (_mode == Mode::Position) RevealSelection();
	}
	else if (_mode == Mode::Floor)
		SwapFloorStroke(change);
	else if (_mode == Mode::Portals)
		_portals.swap(change.links);
	else
		for (auto cell : change.cells)
			draft.tiles.GetTileAt(cell)->value ^= 1;
	to.push_back(std::move(change));
	from.pop_back();
	_source.reset();
	if (_mode == Mode::Collision || _mode == Mode::Portals) RefreshDirty();
	_message = redo ? L"다시 실행했습니다." : L"실행을 취소했습니다.";
}

void MapEditScene::PaintCell(Vec2Int cell)
{
	if (_mode == Mode::Floor)
	{
		PaintFloor(cell);
		return;
	}
	auto& draft = _maps.at(_mapId);
	Tile* tile = draft.tiles.GetTileAt(cell);
	if (!tile || tile->value == _paintValue) return;
	if (_paintValue)
	{
		const auto& map = VillageMap::Map(_mapId);
		const auto& world = VillageMap::Data();
		if ((world.startMap == _mapId && world.spawnX == cell.x && world.spawnY == cell.y) ||
			(map.merchantX == cell.x && map.merchantY == cell.y && !VillageMap::IsMarket(_mapId)) ||
			map.AtCounter(cell.x, cell.y))
		{
			_message = L"시작점과 상점 이용에 필요한 칸은 막을 수 없습니다.";
			return;
		}
		for (const auto& p : _portals)
			if ((p.from == _mapId && p.x == cell.x && p.y == cell.y) ||
				(p.to == _mapId && p.destX == cell.x && p.destY == cell.y))
			{
				_message = L"포탈이 있는 칸입니다. 연결을 먼저 삭제하고 저장하세요.";
				return;
			}
	}
	_stroke.cells.push_back(cell);
	tile->value = _paintValue;
	draft.dirty = true;
}

// Rendering and picking must use the same whole number of pixels per cell.
RECT MapEditScene::MiniBounds() const
{
	const int w = VillageMap::Columns(_mapId), h = VillageMap::Rows(_mapId);
	const int scale = (std::min)((Mini.right - Mini.left) / w, (Mini.bottom - Mini.top) / h);
	const int x = (Mini.left + Mini.right - w * scale) / 2;
	const int y = (Mini.top + Mini.bottom - h * scale) / 2;
	return { x, y, x + w * scale, y + h * scale };
}

void MapEditScene::DragMouse()
{
	const auto mouse = Mouse();
	if (mouse.x < 0 || mouse.y < 0)
	{
		_previous = { -1, -1 };
		return;
	}
	if (_drag == Drag::Mini)
	{
		const auto bounds = MiniBounds();
		const int w = VillageMap::Columns(_mapId), h = VillageMap::Rows(_mapId);
		const int scale = (bounds.right - bounds.left) / w;
		Center(std::clamp<int>((mouse.x - bounds.left) / scale, 0, w - 1),
			std::clamp<int>((mouse.y - bounds.top) / scale, 0, h - 1));
	}
	else if (_drag == Drag::Pan)
		ScrollTo({ _startScroll.x + mouse.x - _anchor.x, _startScroll.y + mouse.y - _anchor.y });
	else if (_drag == Drag::Prop && CursorCell().x >= 0)
	{
		// Snap from the grab point. Picking up a roof must not move the building's pivot to the mouse.
		const int dx = mouse.x - _anchor.x, dy = mouse.y - _anchor.y;
		if (abs(dx) > 3 || abs(dy) > 3) _cycleOnClick = false;
		const auto next = LimitPosition({ _dragStart.x + ::MulDiv(dx, 1, Cell),
			_dragStart.y + ::MulDiv(dy, 1, Cell) });
		if (_dragOffset != next)
		{
			_dragOffset = next;
			_selected->SetPos(GameResources::OffsetPosition(_origins.at(_selected), next) + _pos);
			_actors[LAYER_OBJECT] = _placementOrder;
		}
	}
	else if (_drag == Drag::Paint)
	{
		// Fill skipped cells when the mouse moves several tiles in one frame.
		const auto cell = CursorCell();
		if (cell.x >= 0)
		{
			if (_previous.x < 0) _previous = cell;
			const int dx = cell.x - _previous.x, dy = cell.y - _previous.y;
			const int steps = (std::max)(abs(dx), abs(dy));
			for (int i = 1; i < steps; ++i)
				PaintCell({ _previous.x + ::MulDiv(dx, i, steps), _previous.y + ::MulDiv(dy, i, steps) });
			PaintCell(cell);
		}
		_previous = cell;
	}
}

// A drag previews the actor directly and commits exactly one history entry on release.
void MapEditScene::FinishPropDrag(bool cancel)
{
	_drag = Drag::None;
	if (cancel)
	{
		ApplyPlacements();
		_message = L"위치 이동을 취소했습니다.";
	}
	else if (_cycleOnClick && _dragStart == _dragOffset)
		_selected = PickProp(Mouse(), _selected);
	else
		ChangePosition(_dragOffset);
}

void MapEditScene::FinishDrag()
{
	if (!_stroke.floorCells.empty())
	{
		auto& draft = _maps.at(_mapId);
		draft.floorHistory.Push(std::move(_stroke));
		_stroke = {};
		draft.floorDirty = draft.floorTiles != draft.savedFloor;
	}
	else if (!_stroke.cells.empty())
	{
		_maps.at(_mapId).history.Push(std::move(_stroke));
		_stroke = {};
		RefreshDirty();
	}
	_previous = { -1, -1 };
	_drag = Drag::None;
}

void MapEditScene::EditPortal(Vec2Int cell, bool remove)
{
	if (remove && _source)
	{
		_source.reset();
		_message = L"연결을 취소했습니다.";
		return;
	}

	Portal link = _source.value_or(Portal{ _mapId, cell.x, cell.y, _direction, 0, 0, 0 });
	link.direction = _direction;
	auto existing = std::find_if(_portals.begin(), _portals.end(), [&](const Portal& p) { return SameSource(p, link); });
	const bool found = existing != _portals.end();
	if (remove && !found)
	{
		_message = L"이 방향의 출발 포탈이 없습니다. 먼저 화살표 방향을 선택하세요.";
		return;
	}
	if (!remove)
	{
		const auto& map = VillageMap::Map(_mapId);
		if (_maps.at(_mapId).tiles.GetTileAt(cell)->value || (map.merchantX == cell.x && map.merchantY == cell.y))
		{
			_message = L"이동 가능한 빈 칸을 선택하세요.";
			return;
		}
		if (!_source)
		{
			_source = link;
			return;
		}
		if (link.from == _mapId && link.x == cell.x && link.y == cell.y)
		{
			_message = L"출발 칸과 다른 도착 칸을 선택하세요.";
			return;
		}
		link.to = _mapId;
		link.destX = cell.x;
		link.destY = cell.y;
		if (_pair)
		{
			const auto back = Reverse(link);
			for (const auto& p : _portals)
				if (SameSource(p, back) && !SameLink(p, back))
				{
					_message = L"도착 칸의 반대 방향에 다른 연결이 있습니다. 다른 칸을 선택하세요.";
					return;
				}
		}
	}

	Change change;
	change.links = _portals;
	// A paired edit may only remove the exact return link, never a different exit.
	if (found)
	{
		const auto oldBack = Reverse(*existing);
		if (remove) _portals.erase(existing);
		else *existing = link;
		if (_pair && (remove || !SameLink(oldBack, Reverse(link))))
			std::erase_if(_portals, [&](const Portal& p) { return SameLink(p, oldBack); });
	}
	else
		_portals.push_back(link);
	if (!remove && _pair)
	{
		const auto back = Reverse(link);
		if (std::none_of(_portals.begin(), _portals.end(), [&](const Portal& p) { return SameLink(p, back); }))
			_portals.push_back(back);
	}

	_source.reset();
	if (std::equal(change.links.begin(), change.links.end(), _portals.begin(), _portals.end(), SameLink))
	{
		_message = L"이미 같은 포탈이 있습니다.";
		return;
	}
	_linkHistory.Push(std::move(change));
	RefreshDirty();
	_message = remove ? L"연결을 삭제했습니다. 포탈 저장을 눌러 적용하세요." :
		_pair ? L"왕복 포탈을 연결했습니다. 포탈 저장을 눌러 적용하세요." :
		L"단방향 포탈을 연결했습니다. 포탈 저장을 눌러 적용하세요.";
}

void MapEditScene::SaveOrReload(bool reload)
{
	auto& draft = _maps.at(_mapId);
	bool& dirty = _mode == Mode::Portals ? _portalsDirty :
		_mode == Mode::Floor ? draft.floorDirty :
		_mode == Mode::Order ? draft.orderDirty :
		_mode == Mode::Position ? draft.positionDirty : draft.dirty;
	if (reload && (dirty || _source) && !_confirmReload)
	{
		_confirmReload = true;
		_message = L"저장하지 않은 변경을 버리려면 불러오기를 한 번 더 누르세요.";
		return;
	}
	_confirmReload = false;
	if (_mode == Mode::Floor)
	{
		SaveOrReloadFloor(reload);
		return;
	}
	if (_mode == Mode::Order)
	{
		SaveOrReloadOrders(reload);
		return;
	}
	if (_mode == Mode::Position)
	{
		SaveOrReloadPositions(reload);
		return;
	}
	if (_mode == Mode::Portals)
	{
		if (reload)
		{
			_portals = VillageMap::ReadPortals();
			_source.reset();
			_nextPortal = 0;
			_linkHistory = {};
		}
		else
		{
			if (_source)
			{
				_message = L"도착 칸을 선택하거나 연결을 취소한 뒤 저장하세요.";
				return;
			}
			VillageMap::SavePortals(_portals);
		}
	}
	else if (reload)
	{
		VillageMap::ReloadMap(draft.tiles, _mapId);
		draft.history = {};
	}
	else
		VillageMap::SaveMap(draft.tiles, _mapId);

	dirty = false;
	_message = _mode == Mode::Portals ? L"Portals.txt" : VillageMap::Map(_mapId).CollisionPath();
	_message += reload ? L" 불러오기 완료" : L" 저장 완료. 게임에 적용하려면 서버와 클라이언트를 다시 시작하세요.";
}

void MapEditScene::CancelTool()
{
	_source.reset();
	_selected = nullptr;
	_previewOn = false;
	_placing = nullptr;
	_paletteOpen = false;
	_previewCell = { -1, -1 };
	_floorTool = FloorTool::Paint;
	_pan = _erase = _menu = _confirmReload = false;
	_message.clear();
}

void MapEditScene::Activate(Action action, unsigned value)
{
	_message.clear();
	if (action != Action::Reload) _confirmReload = false;
	const auto& world = VillageMap::Data();
	const auto& map = VillageMap::Map(_mapId);
	if (action != Action::Grid && action != Action::Overlay && action != Action::OpenPalette)
		_placing = nullptr;
	switch (action)
	{
	case Action::MainMenu:
		if ((HasEdits() || _source) && ::MessageBoxW(GET(Core)->GetHwnd(),
			L"저장하지 않은 변경을 버리고 메인 화면으로 돌아갈까요?",
			L"맵 편집기", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
			break;
		_returnToMenu = true;
		break;
	case Action::MapList:
		_menu = !_menu;
		for (size_t i = 0; i < world.maps.size(); ++i)
			if (world.maps[i].id == _mapId) _page = i / PageSize;
		break;
	case Action::Previous: if (_page) --_page; break;
	case Action::Next: ++_page; break;
	case Action::PickMap:
		_menu = false;
		ShowMap(value);
		break;
	case Action::OpenFile:
	{
		_menu = false;
		// Keep the raw map list available for adding map art and new map IDs.
		const auto file = L"\"" + VillageMap::ResourceRoot() + L"Data\\Maps.txt\"";
		wchar_t system[MAX_PATH];
		const UINT n = ::GetSystemDirectoryW(system, _countof(system));
		_message = L"Maps.txt를 열 수 없습니다.";
		if (n > 0 && n < _countof(system))
		{
			const auto editor = std::wstring(system) + L"\\notepad.exe";
			if (reinterpret_cast<INT_PTR>(::ShellExecuteW(nullptr, L"open", editor.c_str(), file.c_str(), nullptr, SW_SHOWNORMAL)) > 32)
				_message = L"Maps.txt 수정 후 편집기와 서버, 게임을 다시 시작하세요.";
		}
		break;
	}
	case Action::Settings:
		if (MapSettingsDialog::Show(GET(Core)->GetHwnd(), _mapId))
			_message = L"맵 설정을 저장했습니다. 게임에 적용하려면 서버와 클라이언트를 다시 시작하세요.";
		break;
	case Action::Undo: case Action::Redo: Undo(action == Action::Redo); break;
	case Action::Reload: case Action::Save: SaveOrReload(action == Action::Reload); break;
	case Action::Collision: case Action::Portals: case Action::Order: case Action::Position: case Action::Floor:
	{
		auto* selection = _selected;
		CancelTool();
		_mode = action == Action::Floor ? Mode::Floor : action == Action::Order ? Mode::Order : action == Action::Position ? Mode::Position :
			action == Action::Portals ? Mode::Portals : Mode::Collision;
		if (_mode == Mode::Order || _mode == Mode::Position) _selected = selection;
		break;
	}
	case Action::FloorSample:
		_pan = false;
		_floorTool = FloorTool::Paint;
		_maps.at(_mapId).floorBrush = FloorSamples().at(value);
		break;
	case Action::FloorPick: case Action::FloorReset:
	{
		_pan = false;
		const auto tool = action == Action::FloorPick ? FloorTool::Pick : FloorTool::Reset;
		_floorTool = _floorTool == tool ? FloorTool::Paint : tool;
		break;
	}
	case Action::OpenPalette:
		if (!_maps.at(_mapId).positionLoadFailed && !_palette.empty())
		{
			_pan = false;
			_paletteOpen = true;
		}
		break;
	case Action::CancelPlacement: _placing = nullptr; break;
	case Action::Duplicate: DuplicateProp(); break;
	case Action::DeleteProp: DeleteProp(); break;
	case Action::Nudge:
	{
		_pan = false;
		auto offset = SelectedOffset();
		offset.x += (value == 'R') - (value == 'L');
		offset.y += (value == 'D') - (value == 'U');
		ChangePosition(offset);
		break;
	}
	case Action::ResetPosition: ChangePosition({}); break;
	case Action::Overlay: _overlay = !_overlay; break;
	case Action::Lower: case Action::Raise: case Action::AutoOrder:
		if (_selected)
			ChangeOrder(action == Action::AutoOrder ? 0 : _selected->GetDrawOrder() + (action == Action::Raise ? 1 : -1));
		break;
	case Action::Preview:
		_previewOn = !_previewOn;
		_pan = false;
		break;
	case Action::Brush:
		_pan = false;
		_brush = int(value) - 1;
		break;
	case Action::Direction:
		_pan = false;
		_direction = char(value);
		if (_source) _source->direction = _direction;
		break;
	case Action::Pair: _pair = !_pair; break;
	case Action::Erase:
		_source.reset();
		_pan = false;
		_erase = !_erase;
		break;
	case Action::Focus: FocusPortal(); break;
	case Action::Cancel: CancelTool(); break;
	case Action::Spawn:
		ShowMap(world.startMap);
		Center(world.spawnX, world.spawnY);
		break;
	case Action::Merchant: Center(map.merchantX, map.merchantY); break;
	case Action::Pan: _pan = !_pan; break;
	case Action::Grid: _grid = !_grid; break;
	}
}

void MapEditScene::HandleInput()
{
	auto* input = GET(InputMgr);
	auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	const auto mid = static_cast<KeyType>(VK_MBUTTON);
	if (_paletteOpen)
	{
		HandlePaletteInput();
		return;
	}
	if (_drag != Drag::None)
	{
		if (_mode == Mode::Floor && _drag == Drag::Paint && down(KeyType::Esc))
		{
			SwapFloorStroke(_stroke);
			_stroke = {};
			FinishDrag();
			_message = L"바닥 편집을 취소했습니다.";
			return;
		}
		if (_drag == Drag::Prop && (down(KeyType::Esc) || down(KeyType::RightMouse)))
		{
			FinishPropDrag(true);
			return;
		}
		const auto key = _middle ? mid : KeyType::LeftMouse;
		if (input->GetButton(key))
		{
			DragMouse();
			return;
		}
		if (input->GetButtonUp(key)) DragMouse();
		if (_drag == Drag::Prop)
		{
			FinishPropDrag(!input->GetButtonUp(key) || CursorCell().x < 0);
			return;
		}
		FinishDrag();
	}

	const auto mouse = Mouse();
	if (down(KeyType::Esc))
	{
		if (_menu) _menu = false;
		else CancelTool();
		return;
	}
	if (_placing && down(KeyType::RightMouse))
	{
		Activate(Action::CancelPlacement);
		return;
	}
	if (down(KeyType::LeftMouse) || down(KeyType::RightMouse) || down(mid))
	{
		if (mouse.x < 0) return;
		const bool left = down(KeyType::LeftMouse);
		if (left)
		{
			for (const auto& button : Buttons(_menu))
				if (::PtInRect(&button.rect, mouse))
				{
					if (button.enabled) Activate(button.action, button.value);
					return;
				}
		}
		// A click closing the map list must never reach the grid behind it.
		if (_menu)
		{
			_menu = false;
			return;
		}
		_confirmReload = false;
		_message.clear();
		_middle = down(mid);
		const auto cell = CursorCell();
		if (left && ::PtInRect(&Mini, mouse))
			_drag = Drag::Mini;
		else if (cell.x < 0)
			return;
		else if (_middle || (left && _pan))
		{
			_anchor = mouse;
			_startScroll = _pos;
			_drag = Drag::Pan;
		}
		else if (_placing && left)
		{
			const auto shift = static_cast<KeyType>(VK_SHIFT);
			PlaceProp(cell, down(shift) || input->GetButton(shift));
			return;
		}
		else if (_mode == Mode::Position)
		{
			if (!left) { _selected = nullptr; return; }
			_cycleOnClick = _selected && _selected->HitTestPixel(mouse);
			if (!_cycleOnClick) _selected = PickProp(mouse, nullptr);
			if (!_selected || _maps.at(_mapId).positionLoadFailed) return;
			_anchor = mouse;
			_dragOffset = _dragStart = SelectedOffset();
			_drag = Drag::Prop;
		}
		else if (_mode == Mode::Order)
		{
			_selected = left ? PickProp(mouse, _selected) : nullptr;
			_previewCell = cell;
			if (left && !_selected) _message = L"건물이나 소품의 그림을 클릭하세요.";
		}
		else if (_mode == Mode::Floor)
		{
			if (_maps.at(_mapId).floorLoadFailed || !_floor) return;
			if (!left || _floorTool == FloorTool::Pick)
			{
				PickFloor(cell);
				return;
			}
			_drag = Drag::Paint;
		}
		else if (_mode == Mode::Portals)
			EditPortal(cell, !left || _erase);
		else if (left)
		{
			_paintValue = _brush < 0 ? 1 - _maps.at(_mapId).tiles.GetTileAt(cell)->value : _brush;
			_drag = Drag::Paint;
		}
		DragMouse();
		return;
	}
	if (_menu) return;
	if (down(static_cast<KeyType>(VK_TAB)))
	{
		const auto& maps = VillageMap::Data().maps;
		auto it = std::find_if(maps.begin(), maps.end(), [&](const auto& m) { return m.id == _mapId; });
		if (it == maps.end() || ++it == maps.end()) it = maps.begin();
		Activate(Action::PickMap, it->id);
	}
	else if (down(KeyType::M)) Activate(Action::OpenFile);
	else if (down(KeyType::P)) Activate(_mode == Mode::Portals ? Action::Collision : Action::Portals);
	else if (down(KeyType::O)) Activate(_mode == Mode::Order ? Action::Collision : Action::Order);
	else if (down(KeyType::T)) Activate(_mode == Mode::Floor ? Action::Collision : Action::Floor);
	else if (_mode == Mode::Floor && down(KeyType::R)) Activate(Action::FloorReset);
	else if (_mode == Mode::Floor && down(KeyType::KEY_1)) Activate(Action::FloorSample, 0);
	else if (_mode == Mode::Floor && down(KeyType::KEY_2)) Activate(Action::FloorSample, 1);
	else if (_mode == Mode::Floor && down(KeyType::KEY_3)) Activate(Action::FloorSample, 2);
	else if (_mode == Mode::Floor && down(KeyType::KEY_4)) Activate(Action::FloorSample, 3);
	else if (_mode == Mode::Floor && down(KeyType::KEY_5)) Activate(Action::FloorSample, 4);
	else if (down(KeyType::B)) Activate(_mode == Mode::Position ? Action::Collision : Action::Position);
	else if (_mode == Mode::Position && down(KeyType::A)) Activate(Action::OpenPalette);
	else if (_mode == Mode::Position && !_placing && down(static_cast<KeyType>(VK_DELETE))) Activate(Action::DeleteProp);
	else if (_mode == Mode::Position && !_placing && down(KeyType::D) &&
		(down(static_cast<KeyType>(VK_CONTROL)) || input->GetButton(static_cast<KeyType>(VK_CONTROL)))) Activate(Action::Duplicate);
	else if (_mode == Mode::Position && !_placing && down(KeyType::R)) Activate(Action::ResetPosition);
	else if (_mode == Mode::Order && down(KeyType::KEY_1)) Activate(Action::Lower);
	else if (_mode == Mode::Order && down(KeyType::KEY_2)) Activate(Action::AutoOrder);
	else if (_mode == Mode::Order && down(KeyType::KEY_3)) Activate(Action::Raise);
	else if (_mode == Mode::Order && down(KeyType::H)) Activate(Action::Preview);
	else if (down(KeyType::L)) Activate(Action::Reload);
	else if (down(KeyType::S)) Activate(Action::Save);
	else if (down(KeyType::F)) Activate(Action::Focus);
	else if (down(KeyType::G)) Activate(Action::Grid);
	else if (input->GetButton(static_cast<KeyType>(VK_CONTROL)) && down(KeyType::Z)) Activate(Action::Undo);
	else if (input->GetButton(static_cast<KeyType>(VK_CONTROL)) && down(KeyType::Y)) Activate(Action::Redo);
	else if (_mode == Mode::Portals && down(KeyType::KEY_1)) Activate(Action::Direction, 'L');
	else if (_mode == Mode::Portals && down(KeyType::KEY_2)) Activate(Action::Direction, 'R');
	else if (_mode == Mode::Portals && down(KeyType::KEY_3)) Activate(Action::Direction, 'U');
	else if (_mode == Mode::Portals && down(KeyType::KEY_4)) Activate(Action::Direction, 'D');
	else if (_mode == Mode::Position && _selected && !_placing && !_pan)
	{
		if (down(KeyType::Left)) Activate(Action::Nudge, 'L');
		else if (down(KeyType::Right)) Activate(Action::Nudge, 'R');
		else if (down(KeyType::Up)) Activate(Action::Nudge, 'U');
		else if (down(KeyType::Down)) Activate(Action::Nudge, 'D');
	}
	else
	{
		Vec2 pos = _pos;
		if (input->GetButton(KeyType::Up)) pos.y += 10;
		else if (input->GetButton(KeyType::Down)) pos.y -= 10;
		else if (input->GetButton(KeyType::Left)) pos.x += 10;
		else if (input->GetButton(KeyType::Right)) pos.x -= 10;
		else return;
		ScrollTo(pos);
	}
}

void MapEditScene::Update()
{
	try
	{
		HandleInput();
	}
	catch (const std::exception& e)
	{
		const int length = ::MultiByteToWideChar(CP_UTF8, 0, e.what(), -1, nullptr, 0);
		std::wstring detail(length, L'\0');
		::MultiByteToWideChar(CP_UTF8, 0, e.what(), -1, detail.data(), length);
		const std::string_view reason(e.what());
		if (reason.starts_with("Portal "))
			_message = L"포탈과 충돌 정보를 확인하세요. 통로를 먼저 저장하고, 닫을 때는 포탈을 먼저 삭제하세요.";
		else if (reason.starts_with("Not enough monster"))
			_message = L"몬스터를 배치할 빈 칸이 부족합니다. 맵 설정에서 수를 줄이세요.";
		else if (reason.starts_with("Arcade "))
			_message = L"오락실의 기철과 점주 자리는 막고, 두 사람 앞 대화 칸은 비워 두세요.";
		else if (reason.starts_with("Merchant") || reason.starts_with("Spawn") || reason == "Invalid merchant location")
			_message = L"시작점과 상점 이용에 필요한 칸을 비워 두세요.";
		else
			_message = L"파일 오류  " + std::wstring(detail.c_str());
	}
	// Changing scenes destroys the editor. Let input handling finish first.
	if (_returnToMenu)
	{
		GET(SceneMgr)->ChangeScene(SceneType::MenuScene);
		return;
	}
	Super::Update();
}

void MapEditScene::Render(HDC hdc)
{
	const int clip = ::SaveDC(hdc);
	::IntersectClipRect(hdc, View.left, View.top, View.right, View.bottom);
	const bool orderMode = _mode == Mode::Order;
	const auto cell = CursorCell();
	if (orderMode && _previewOn && !_pan && cell.x >= 0)
		_previewCell = cell;
	const bool showPlayer = orderMode && _previewOn && _previewCell.x >= 0;
	_preview->SetSprite(showPlayer ? _playerPreview : nullptr);
	if (showPlayer)
	{
		// Match the player foot anchor. A fractional tie-break draws the player after scenery on the same row.
		_preview->SetPos({ _pos.x + (_previewCell.x + 0.5f) * Cell,
			_pos.y + (_previewCell.y + 0.5f) * Cell + 0.25f });
	}
	if (_mode == Mode::Floor)
	{
		// Match the playable backdrop, especially through transparent cells along room edges.
		if (VillageMap::IsInterior(_mapId))
		{
			const auto old = ::SetDCBrushColor(hdc, RGB(34, 30, 40));
			::FillRect(hdc, &View, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
			::SetDCBrushColor(hdc, old);
		}
		::IntersectClipRect(hdc, int(_pos.x), int(_pos.y), int(_pos.x) + VillageMap::Columns(_mapId) * Cell,
			int(_pos.y) + VillageMap::Rows(_mapId) * Cell);
	}
	if (_mode == Mode::Floor && _floor && GET(InputMgr)->GetButton(KeyType::SpaceBar))
		_floor->DrawVisible(hdc, true);
	else
		Super::Render(hdc);
	const bool overlayMode = _mode == Mode::Position || _mode == Mode::Floor;
	MapEditCanvas::Paint(hdc, _maps.at(_mapId).tiles, _mapId, _portals, _source ? &*_source : nullptr,
		cell, _pos, _mode == Mode::Portals, _grid, orderMode || (overlayMode && !_overlay),
		overlayMode && _overlay);
	if (_mode == Mode::Floor) DrawFloorCursor(hdc, cell);
	if (!_paletteOpen)
	{
		if (_placing) DrawPlacementPreview(hdc, cell);
		else if (orderMode || _mode == Mode::Position) DrawSelection(hdc);
	}
	::RestoreDC(hdc, clip);
	const int panel = ::SaveDC(hdc);
	DrawPanel(hdc);
	if (_paletteOpen) DrawPalette(hdc);
	::RestoreDC(hdc, panel);
}
