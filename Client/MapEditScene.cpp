#include "pch.h"
#include "MapEditScene.h"
#include "MapEditCanvas.h"
#include "MapSettingsDialog.h"
#include "GameResources.h"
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
		VillageMap::LoadMap(draft.tiles, id);

	auto& background = _actors[LAYER_BACKGROUND];
	while (!background.empty())
	{
		Actor* actor = background.back();
		RemoveActor(actor);
	}
	const bool switching = _mapId != 0;
	_mapId = id;
	_nextPortal = 0;
	GET(SceneMgr)->SetCameraPos({ GWinSizeX / 2.f, GWinSizeY / 2.f });
	GameResources::AddMap(*this, LAYER_BACKGROUND, id);
	_pos = {};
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
		for (auto* layer : background) layer->BeginPlay();
}

void MapEditScene::ScrollTo(Vec2 pos)
{
	const int width = VillageMap::Columns(_mapId) * Cell;
	const int height = VillageMap::Rows(_mapId) * Cell;
	pos.x = std::clamp(pos.x, float((std::min)(View.right - width, View.left)), float(View.left));
	pos.y = std::clamp(pos.y, float((std::min)(View.bottom - height, View.top)), float(View.top));
	const Vec2 delta = pos - _pos;
	if (delta.x != 0 || delta.y != 0)
		for (auto* layer : _actors[LAYER_BACKGROUND])
			layer->SetPos(layer->GetPos() + delta);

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
	if (_menu || !::PtInRect(&View, mouse)) return { -1, -1 };
	const int x = (mouse.x - int(_pos.x)) / Cell;
	const int y = (mouse.y - int(_pos.y)) / Cell;
	if (x >= VillageMap::Columns(_mapId) || y >= VillageMap::Rows(_mapId))
		return { -1, -1 };
	return { x, y };
}

bool MapEditScene::HasEdits() const
{
	if (_portalsDirty || !_stroke.cells.empty()) return true;
	return std::any_of(_maps.begin(), _maps.end(), [](const auto& entry) { return entry.second.dirty; });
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

void MapEditScene::Undo(bool redo)
{
	auto& draft = _maps.at(_mapId);
	auto& history = _portalMode ? _linkHistory : draft.history;
	auto& from = redo ? history.redo : history.undo;
	auto& to = redo ? history.undo : history.redo;
	if (from.empty()) return;
	auto& change = from.back();
	if (_portalMode)
		_portals.swap(change.links);
	else
		for (auto cell : change.cells)
			draft.tiles.GetTileAt(cell)->value ^= 1;
	to.push_back(std::move(change));
	from.pop_back();
	_source.reset();
	RefreshDirty();
	_message = redo ? L"다시 실행했습니다." : L"실행을 취소했습니다.";
}

void MapEditScene::PaintCell(Vec2Int cell)
{
	auto& draft = _maps.at(_mapId);
	Tile* tile = draft.tiles.GetTileAt(cell);
	if (!tile || tile->value == _paintValue) return;
	if (_paintValue)
	{
		const auto& map = VillageMap::Map(_mapId);
		const auto& world = VillageMap::Data();
		if ((world.startMap == _mapId && world.spawnX == cell.x && world.spawnY == cell.y) ||
			(map.merchantX == cell.x && map.merchantY == cell.y && _mapId != VillageMap::EunhaMarketId) ||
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
	if (mouse.x < 0 || mouse.y < 0) return;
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

void MapEditScene::FinishDrag()
{
	if (!_stroke.cells.empty())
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
	bool& dirty = _portalMode ? _portalsDirty : draft.dirty;
	if (reload && (dirty || _source) && !_confirmReload)
	{
		_confirmReload = true;
		_message = L"저장하지 않은 변경을 버리려면 불러오기를 한 번 더 누르세요.";
		return;
	}
	_confirmReload = false;
	if (_portalMode)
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
	_message = _portalMode ? L"Portals.txt" : VillageMap::Map(_mapId).CollisionPath();
	_message += reload ? L" 불러오기 완료" : L" 저장 완료. 게임에 적용하려면 서버와 클라이언트를 다시 시작하세요.";
}

void MapEditScene::CancelTool()
{
	_source.reset();
	_pan = _erase = _menu = _confirmReload = false;
	_message.clear();
}

void MapEditScene::Activate(Action action, unsigned value)
{
	_message.clear();
	if (action != Action::Reload) _confirmReload = false;
	const auto& world = VillageMap::Data();
	const auto& map = VillageMap::Map(_mapId);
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
	case Action::Collision: case Action::Portals:
		CancelTool();
		_portalMode = action == Action::Portals;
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
	if (_drag != Drag::None)
	{
		const auto key = _middle ? mid : KeyType::LeftMouse;
		if (input->GetButton(key))
		{
			DragMouse();
			return;
		}
		if (input->GetButtonUp(key)) DragMouse();
		FinishDrag();
	}

	const auto mouse = Mouse();
	if (down(KeyType::Esc))
	{
		if (_menu) _menu = false;
		else CancelTool();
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
		else if (_portalMode)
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
	else if (down(KeyType::P)) Activate(_portalMode ? Action::Collision : Action::Portals);
	else if (down(KeyType::L)) Activate(Action::Reload);
	else if (down(KeyType::S)) Activate(Action::Save);
	else if (down(KeyType::F)) Activate(Action::Focus);
	else if (down(KeyType::G)) Activate(Action::Grid);
	else if (input->GetButton(static_cast<KeyType>(VK_CONTROL)) && down(KeyType::Z)) Activate(Action::Undo);
	else if (input->GetButton(static_cast<KeyType>(VK_CONTROL)) && down(KeyType::Y)) Activate(Action::Redo);
	else if (_portalMode && down(KeyType::KEY_1)) Activate(Action::Direction, 'L');
	else if (_portalMode && down(KeyType::KEY_2)) Activate(Action::Direction, 'R');
	else if (_portalMode && down(KeyType::KEY_3)) Activate(Action::Direction, 'U');
	else if (_portalMode && down(KeyType::KEY_4)) Activate(Action::Direction, 'D');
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
	Super::Render(hdc);
	MapEditCanvas::Paint(hdc, _maps.at(_mapId).tiles, _mapId, _portals, _source ? &*_source : nullptr,
		CursorCell(), _pos, _portalMode, _grid);
	::RestoreDC(hdc, clip);
	const int panel = ::SaveDC(hdc);
	DrawPanel(hdc);
	::RestoreDC(hdc, panel);
}
