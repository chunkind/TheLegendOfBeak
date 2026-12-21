#include "pch.h"
#include "MapEditScene.h"
#include "MapEditCanvas.h"
#include "SpriteActor.h"
#include "InputMgr.h"
#include "Sprite.h"
#include <algorithm>
#include <array>

namespace
{
	constexpr int DeletedTab = 4;
	constexpr COLORREF Panel = RGB(24, 36, 47), Top = RGB(18, 28, 38), Border = RGB(52, 70, 83);
	constexpr COLORREF Text = RGB(237, 244, 247), Muted = RGB(159, 184, 196), Dim = RGB(100, 122, 134);
	constexpr COLORREF Mint = RGB(102, 226, 195), Gold = RGB(255, 208, 114), Coral = RGB(255, 136, 112);

	void Box(HDC hdc, RECT r, COLORREF color, int radius = 0)
	{
		::SetDCBrushColor(hdc, color);
		if (radius) ::RoundRect(hdc, r.left, r.top, r.right, r.bottom, radius, radius);
		else ::FillRect(hdc, &r, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
	}

	void Label(HDC hdc, HFONT font, RECT r, const std::wstring& value, COLORREF color, UINT align = DT_CENTER)
	{
		::SelectObject(hdc, font);
		::SetTextColor(hdc, color);
		::DrawTextW(hdc, value.c_str(), -1, &r, align | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	}

	void Stroke(HDC hdc, COLORREF color, std::initializer_list<POINT> path)
	{
		::SelectObject(hdc, ::GetStockObject(DC_PEN));
		::SetDCPenColor(hdc, color);
		::Polyline(hdc, path.begin(), int(path.size()));
		::SelectObject(hdc, ::GetStockObject(NULL_PEN));
	}

	// Five equal slots across the 200px panel, leaving a 2px or 3px gap.
	constexpr RECT PanelSlot(unsigned index, int top, int height)
	{
		const int x = 588 + 81 * int(index) / 2;
		return { x, top, x + 38, top + height };
	}

	const wchar_t* Direction(char dir)
	{
		switch (dir)
		{
		case 'L': return L"왼쪽";
		case 'R': return L"오른쪽";
		case 'U': return L"위";
		default: return L"아래";
		}
	}
}

// Picking and rendering use this same layout, including the modal map list.
std::vector<MapEditScene::Button> MapEditScene::Buttons(bool menu) const
{
	const auto& world = VillageMap::Data();
	const auto& map = VillageMap::Map(_mapId);
	const auto& draft = _maps.at(_mapId);
	const bool portals = _mode == Mode::Portals;
	const bool ordering = _mode == Mode::Order;
	const bool positioning = _mode == Mode::Position;
	const bool flooring = _mode == Mode::Floor;
	const auto& history = portals ? _linkHistory : ordering ? draft.orderHistory :
		positioning ? draft.positionHistory : flooring ? draft.floorHistory : draft.history;
	const bool readOnly = (ordering && draft.orderLoadFailed) || (positioning && draft.positionLoadFailed) ||
		(flooring && draft.floorLoadFailed);
	const auto saveLabel = portals ? L"포탈 저장" : ordering ? L"순서 저장" : positioning ? L"위치 저장" :
		flooring ? L"바닥 저장" : L"충돌 저장";
	std::vector<Button> buttons = {
		{ Action::MapList, {138, 9, 311, 43}, map.name, 0, _menu },
	};
	if (menu)
	{
		const size_t first = _page * PageSize;
		int y = 50;
		for (size_t i = first; i < world.maps.size() && i < first + PageSize; ++i, y += 36)
		{
			const auto& item = world.maps[i];
			const auto it = _maps.find(item.id);
			const bool dirty = it != _maps.end() &&
				(it->second.dirty || it->second.orderDirty || it->second.positionDirty || it->second.floorDirty);
			buttons.push_back({Action::PickMap, {138,y,352,y+34},
				std::format(L"{:02}    {}{}", item.id, item.name, dirty ? L"  *" : L""), item.id, item.id == _mapId});
		}
		if (world.maps.size() > PageSize)
		{
			buttons.push_back({Action::Previous, {138,y,242,y+32}, L"이전", 0, false, _page > 0});
			buttons.push_back({Action::Next, {248,y,352,y+32}, L"다음", 0, false, first + PageSize < world.maps.size()});
		}
		if (world.maps.size() > PageSize) y += 36;
		buttons.push_back({ Action::OpenFile, {138,y+4,352,y+38}, L"맵 목록 파일 열기   (M)" });
		return buttons;
	}

	buttons.insert(buttons.end(), {
		{ Action::MainMenu, {12, 9, 126, 43}, L"메인 화면" },
		{ Action::Settings, {319, 9, 397, 43}, L"맵 설정" },
		{ Action::Undo, {408, 9, 450, 43}, L"", 0, false, !history.undo.empty() },
		{ Action::Redo, {454, 9, 496, 43}, L"", 0, false, !history.redo.empty() },
		{ Action::Reload, {526, 9, 644, 43}, _confirmReload ? L"변경 버리기" : L"불러오기" },
		{ Action::Save, {652, 9, 788, 43}, saveLabel, 0, false, !readOnly },
		{ Action::Collision, PanelSlot(0, 304, 36), draft.dirty ? L"충돌*" : L"충돌", 0, _mode == Mode::Collision },
		{ Action::Portals, PanelSlot(1, 304, 36), _portalsDirty ? L"포탈*" : L"포탈", 0, portals },
		{ Action::Order, PanelSlot(2, 304, 36), draft.orderDirty ? L"순서*" : L"순서", 0, ordering },
		{ Action::Position, PanelSlot(3, 304, 36), draft.positionDirty ? L"위치*" : L"위치", 0, positioning },
		{ Action::Floor, PanelSlot(4, 304, 36), draft.floorDirty ? L"바닥*" : L"바닥", 0, flooring },
		{ Action::Pan, {588,514,692,550}, L"화면 이동", 0, _pan },
		{ Action::Grid, {696,514,788,550}, L"격자", 0, _grid },
	});
	if (flooring)
	{
		const auto samples = FloorSamples();
		for (unsigned i = 0; i < samples.size(); ++i)
		{
			const bool active = !_pan && _floorTool == FloorTool::Paint && draft.floorBrush == samples[i];
			buttons.push_back({ Action::FloorSample, PanelSlot(i, 375, 38), L"", i, active, !readOnly });
		}
		buttons.insert(buttons.end(), {
			{ Action::Overlay, {688,421,788,459}, L"충돌 표시", 0, _overlay },
			{ Action::FloorPick, {588,467,686,498}, L"타일 추출", 0, !_pan && _floorTool == FloorTool::Pick, !readOnly },
			{ Action::FloorReset, {690,467,788,498}, L"원본 복원", 0, !_pan && _floorTool == FloorTool::Reset, !readOnly },
		});
		return buttons;
	}
	if (ordering)
	{
		const int order = _selected ? _selected->GetDrawOrder() : 0;
		const bool editable = _selected && !readOnly;
		buttons.insert(buttons.end(), {
			{ Action::Lower, {588,378,652,414}, L"아래로", 0, false, editable && order > -VillageMap::MaxDrawOrder },
			{ Action::AutoOrder, {656,378,720,414}, L"자동", 0, editable && order == 0, editable },
			{ Action::Raise, {724,378,788,414}, L"위로", 0, false, editable && order < VillageMap::MaxDrawOrder },
			{ Action::Preview, {588,464,788,498}, L"하리 미리보기", 0, _previewOn },
		});
		return buttons;
	}

	if (portals || positioning)
	{
		constexpr char dirs[] = "LRUD";
		for (int i = 0; i < 4; ++i)
		{
			const int x = 588 + 51 * i;
			const RECT bounds = portals ? RECT{ x,378,x+47,414 } : RECT{ x,381,x+47,411 };
			buttons.push_back({ portals ? Action::Direction : Action::Nudge, bounds, L"",
				unsigned(dirs[i]), portals && dirs[i] == _direction, portals || (_selected && !_placing && !readOnly) });
		}
	}
	if (positioning)
	{
		const bool canAdd = !readOnly && !_palette.empty();
		if (_placing)
		{
			buttons.insert(buttons.end(), {
				{ Action::OpenPalette, {588,346,686,376}, L"다시 선택", 0, _paletteOpen, canAdd },
				{ Action::CancelPlacement, {690,346,788,376}, L"배치 취소" },
			});
		}
		else
		{
			const bool editable = !readOnly && _selected && CanEditProp();
			buttons.insert(buttons.end(), {
				{ Action::OpenPalette, {588,346,652,376}, L"추가", 0, _paletteOpen, canAdd },
				{ Action::Duplicate, {656,346,720,376}, L"복제", 0, false, editable },
				{ Action::DeleteProp, {724,346,788,376}, L"삭제", 0, false, editable },
			});
		}
		const auto offset = _selected && !_placing ? SelectedOffset() : VillageMap::PlacementOffset{};
		buttons.insert(buttons.end(), {
			{ Action::ResetPosition, {588,468,678,498}, L"원위치", 0, false, !readOnly && (offset.x || offset.y) },
			{ Action::Overlay, {682,468,788,498}, L"충돌 표시", 0, _overlay },
		});
		return buttons;
	}

	const auto count = std::count_if(_portals.begin(), _portals.end(), [&](const auto& p) { return p.from == _mapId; });
	buttons.push_back({ Action::Focus, {588,464,portals ? 710 : 788,498},
		std::format(L"다음 포탈  ·  {}", count), 0, false, count > 0 });
	if (portals)
	{
		buttons.insert(buttons.end(), {
			{ Action::Pair, {588,422,710,456}, L"왕복 연결", 0, _pair },
			{ Action::Erase, {716,422,788,456}, L"삭제", 0, _erase },
			{ Action::Cancel, {716,464,788,498}, L"취소", 0, false, _source.has_value() || _erase || _pan },
		});
	}
	else
	{
		buttons.insert(buttons.end(), {
			{ Action::Brush, {588,378,652,414}, L"전환", 0, _brush == -1 && !_pan },
			{ Action::Brush, {656,378,720,414}, L"차단", 2, _brush == 1 && !_pan },
			{ Action::Brush, {724,378,788,414}, L"통행", 1, _brush == 0 && !_pan },
			{ Action::Spawn, {588,422,686,456}, L"시작점" },
			{ Action::Merchant, {690,422,788,456}, L"상인", 0, false, map.merchantX >= 0 },
		});
	}
	return buttons;
}

void MapEditScene::DrawMiniMap(HDC hdc)
{
	using namespace MapEditCanvas;
	const int w = VillageMap::Columns(_mapId), h = VillageMap::Rows(_mapId);
	const auto bounds = MiniBounds();
	const int scale = (bounds.right - bounds.left) / w;
	const auto& grid = _maps.at(_mapId).tiles.GetTiles();
	const auto& map = VillageMap::Map(_mapId);
	const auto& world = VillageMap::Data();
	constexpr int cell = VillageMap::CellSize;
	const RECT viewport = {
		bounds.left + (View.left - int(_pos.x)) * scale / cell, bounds.top + (View.top - int(_pos.y)) * scale / cell,
		bounds.left + (View.right - int(_pos.x)) * scale / cell,
		(std::min)(bounds.bottom, bounds.top + (View.bottom - int(_pos.y)) * scale / cell)
	};

	// One DIB upload for all cells. The selected viewport is brighter than its surroundings.
	std::array<DWORD, VillageMap::Width * VillageMap::Height> pixels;
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x)
		{
			const int px = bounds.left + scale * x, py = bounds.top + scale * y;
			const bool active = px >= viewport.left && px < viewport.right && py >= viewport.top && py < viewport.bottom;
			pixels[y * w + x] = grid[y][x].value ? (active ? 0x265350 : 0x182e33) : (active ? 0xf3d7a0 : 0x9caa86);
		}
	BITMAPINFO info{};
	auto& header = info.bmiHeader;
	header.biSize = sizeof(header);
	header.biWidth = w;
	header.biHeight = -h;
	header.biPlanes = 1;
	header.biBitCount = 32;
	header.biCompression = BI_RGB;
	Box(hdc, {bounds.left-2, bounds.top-2, bounds.right+2, bounds.bottom+2}, Border, 6);
	::SetStretchBltMode(hdc, COLORONCOLOR);
	::StretchDIBits(hdc, bounds.left, bounds.top, w * scale, h * scale, 0, 0, w, h,
		pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
	auto dot = [&](int x, int y, COLORREF color) {
		const LONG sx = bounds.left + x * scale + scale / 2, sy = bounds.top + y * scale + scale / 2;
		Box(hdc, { sx-4, sy-4, sx+4, sy+4 }, Top, 4);
		Box(hdc, { sx-3, sy-3, sx+3, sy+3 }, color, 3);
	};
	for (const auto& p : _portals)
	{
		if (p.to == _mapId) dot(p.destX, p.destY, RGB(73, 220, 245));
		if (p.from == _mapId) dot(p.x, p.y, RGB(73, 220, 245));
	}
	if (map.merchantX >= 0) dot(map.merchantX, map.merchantY, Gold);
	if (world.startMap == _mapId) dot(world.spawnX, world.spawnY, Mint);
	if (_source && _source->from == _mapId) dot(_source->x, _source->y, RGB(224, 138, 255));
	if (_mode == Mode::Position && _selected)
	{
		const auto anchor = _selected->GetPos() - _pos;
		dot(std::clamp(int(anchor.x / cell), 0, w - 1), std::clamp(int(anchor.y / cell), 0, h - 1), Gold);
	}
	::SetDCBrushColor(hdc, RGB(255, 251, 226));
	::FrameRect(hdc, &viewport, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
}

void MapEditScene::DrawPanel(HDC hdc)
{
	const auto mouse = Mouse();
	const auto cell = CursorCell();
	const auto& map = VillageMap::Map(_mapId);
	::SetBkMode(hdc, TRANSPARENT);
	::SelectObject(hdc, ::GetStockObject(DC_BRUSH));
	::SelectObject(hdc, ::GetStockObject(NULL_PEN));
	Box(hdc, {0,0,800,52}, Top);
	Box(hdc, {576,52,800,564}, Panel);
	Box(hdc, {0,564,800,600}, Top);
	Label(hdc, _font, {588,56,682,85}, L"미니맵", Text, DT_LEFT);
	Label(hdc, _small, {683,56,788,85}, std::format(L"{} × {}", VillageMap::Columns(_mapId), VillageMap::Rows(_mapId)), Muted, DT_RIGHT);
	DrawMiniMap(hdc);
	const auto& draft = _maps.at(_mapId);
	const bool positioning = _mode == Mode::Position;
	const bool flooring = _mode == Mode::Floor;
	std::array<int, 5> samples{};
	if (flooring)
	{
		samples = FloorSamples();
		Label(hdc, _font, {588,344,668,373}, L"바닥 타일", Text, DT_LEFT);
		if (draft.floorLoadFailed)
			Label(hdc, _small, {668,344,788,373}, L"바닥 파일 읽기 오류", Coral, DT_RIGHT);
		else
			Label(hdc, _small, {668,344,788,373}, std::format(L"변경 {}칸", draft.floorTiles.size()),
				draft.floorDirty ? Gold : Muted, DT_RIGHT);

		Box(hdc, {588,418,684,462}, Top, 8);
		const int source = draft.floorBrush;
		if (source >= 0)
		{
			const int w = VillageMap::Columns(_mapId);
			DrawFloorSample(hdc, 594, 424, source);
			const auto tool = _pan ? L"이동" : _floorTool == FloorTool::Pick ? L"추출" :
				_floorTool == FloorTool::Reset ? L"복원" : L"칠하기";
			Label(hdc, _small, {627,419,683,440}, tool, Mint);
			Label(hdc, _small, {627,438,683,459}, std::format(L"{}, {}", source % w, source / w), Text);
		}
	}
	else if (_mode == Mode::Order || positioning)
	{
		const int y = positioning ? 415 : 422;
		const int bottom = positioning ? 463 : 456;
		const int line = positioning ? 439 : y;
		Box(hdc, {588,y,788,bottom}, Top, 8);
		if (!positioning) Label(hdc, _font, {588,344,685,378}, L"그리기 순서", Text, DT_LEFT);
		if (positioning ? draft.positionLoadFailed : draft.orderLoadFailed)
		{
			if (!positioning) Label(hdc, _small, {685,344,788,378}, L"저장 불가", Coral, DT_RIGHT);
			Label(hdc, _small, {592,y,784,bottom}, positioning ? L"위치 파일 읽기 오류" : L"순서 파일 읽기 오류", Coral);
		}
		else if (auto* prop = positioning && _placing ? _placing : _selected)
		{
			if (positioning)
			{
				Label(hdc, _small, {596,y,643,line}, _placing ? L"배치 중" : L"기준점", _placing ? Mint : Muted, DT_LEFT);
				const auto anchor = prop->GetPos() - _pos;
				const auto value = _placing ? (cell.x < 0 ? L"칸을 선택하세요" : std::format(L"X {}    Y {}", cell.x, cell.y))
					: std::format(L"X {}    Y {}", anchor.x / VillageMap::CellSize - 0.5f, anchor.y / VillageMap::CellSize - 0.5f);
				Label(hdc, _small, {644,y,780,line}, value, Gold, DT_RIGHT);
			}
			else
			{
				const int order = prop->GetDrawOrder();
				const auto value = order == 0 ? L"자동  0" :
					std::format(L"하리 {}  {:+}", order > 0 ? L"위" : L"아래", order);
				Label(hdc, _font, {685,344,788,378}, value, order ? Gold : Mint, DT_RIGHT);
			}
			const auto& [sheet, index] = _propKeys.at(prop);
			const auto id = index >= VillageMap::AddedPlacementBase ?
				std::format(L"+{}", index - VillageMap::AddedPlacementBase) : std::format(L"#{}", index + 1);
			Label(hdc, _small, {596,line,729,bottom}, sheet, Text, DT_LEFT);
			Label(hdc, _small, {730,line,780,bottom}, id, Mint, DT_RIGHT);
		}
		else
			Label(hdc, _small, {592,y,784,bottom}, L"건물이나 소품을 선택하세요", Muted);
	}
	else
	{
		const bool portals = _mode == Mode::Portals;
		Label(hdc, _font, {588,344,685,378}, portals ? L"출발 방향" : L"충돌 브러시", Text, DT_LEFT);
		Label(hdc, _small, {683,344,788,378}, portals ? Direction(_direction) : L"드래그로 칠하기", Muted, DT_RIGHT);
	}
	Box(hdc, {588,505,788,506}, Border);

	std::optional<Action> hovered;
	unsigned hoveredSample = 0;
	auto drawButton = [&](const Button& b) {
		auto r = b.rect;
		const auto a = b.action;
		const bool hover = b.enabled && ::PtInRect(&r, mouse) && (!_menu || a == Action::PickMap || a == Action::OpenFile || a == Action::Previous || a == Action::Next);
		if (hover) hovered = a;
		if (a == Action::FloorSample)
		{
			Box(hdc, r, !b.enabled ? Dim : b.selected ? Mint : hover ? Gold : Border, 6);
			if (b.selected && b.enabled)
			{
				::InflateRect(&r, -2, -2);
				Box(hdc, r, Top);
			}
			if (hover) hoveredSample = b.value;
			DrawFloorSample(hdc, b.rect.left + 3, b.rect.top + 3, samples[b.value]);
			return;
		}
		const bool modeTab = a == Action::Collision || a == Action::Portals || a == Action::Order ||
			a == Action::Position || a == Action::Floor;
		const bool primary = (a == Action::Save && b.enabled) || (modeTab && b.selected);
		const bool danger = (a == Action::DeleteProp && b.enabled) || (a == Action::Erase && b.selected) || (a == Action::Reload && _confirmReload)
			|| (a == Action::Brush && b.selected && b.value == 2);
		const COLORREF accent = danger ? Coral : Mint;
		const COLORREF fg = !b.enabled ? Dim : primary ? Top : b.selected || danger ? accent : Text;
		const COLORREF border = primary || danger || b.selected ? accent : hover ? Muted : Border;
		const COLORREF fill = primary ? (hover ? RGB(148,239,213) : Mint) : danger ? RGB(73,47,51) :
			b.selected ? RGB(26,70,70) : hover ? RGB(57,78,94) : RGB(35,50,64);
		Box(hdc, r, border, 10);
		::InflateRect(&r, -1, -1);
		Box(hdc, r, fill, 8);
		const LONG cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
		if (a == Action::MainMenu)
		{
			const LONG x = r.left + 22;
			Stroke(hdc, Mint, {{x,cy-6},{x-6,cy},{x,cy+6}});
			Stroke(hdc, Mint, {{x-6,cy},{x+8,cy}});
			r.left += 22;
			Label(hdc, _font, r, b.label, fg);
			return;
		}
		if (a == Action::MapList)
		{
			Label(hdc, _small, {r.left+5,r.top,r.left+33,r.bottom}, std::format(L"{:02}", _mapId), Mint);
			Label(hdc, _font, {r.left+35,r.top,r.right-32,r.bottom}, b.label, Text, DT_LEFT);
			Stroke(hdc, Text, {{r.right-22,cy-2},{r.right-17,cy+3},{r.right-12,cy-2}});
			if (HasEdits()) Box(hdc, {r.right-31,cy-3,r.right-25,cy+3}, Gold, 6);
			return;
		}
		if (a == Action::Undo || a == Action::Redo)
		{
			const LONG dx = a == Action::Undo ? 1 : -1;
			Stroke(hdc, fg, {{cx-3*dx,cy-8},{cx-9*dx,cy-2},{cx-3*dx,cy+4}});
			Stroke(hdc, fg, {{cx-9*dx,cy-2},{cx+4*dx,cy-2},{cx+8*dx,cy+2},{cx+8*dx,cy+7}});
			return;
		}
		if (a == Action::Direction || a == Action::Nudge)
		{
			const LONG dx = (b.value == 'R') - (b.value == 'L'), dy = (b.value == 'D') - (b.value == 'U');
			const POINT arrow[] = {{cx+9*dx,cy+9*dy},{cx+1*dx-7*dy,cy+1*dy-7*dx},{cx+1*dx+7*dy,cy+1*dy+7*dx}};
			::SetDCBrushColor(hdc, fg);
			::Polygon(hdc, arrow, 3);
			Box(hdc,{cx-1-(dx>0?8:0),cy-1-(dy>0?8:0),cx+2+(dx<0?8:0),cy+2+(dy<0?8:0)},fg);
			return;
		}

		if (a == Action::OpenPalette && !_placing)
		{
			const COLORREF mark = b.enabled ? Mint : Dim;
			Stroke(hdc, mark, {{cx-21,cy},{cx-10,cy}});
			Stroke(hdc, mark, {{cx-16,cy-5},{cx-16,cy+6}});
			r.left += 15;
		}
		const LONG x = r.left + 19;
		if (a == Action::Pair || a == Action::Grid || a == Action::Pan || a == Action::Preview || a == Action::Overlay)
		{
			Box(hdc, {x-6,cy-6,x+7,cy+7}, b.selected ? Mint : Muted, 4);
			Box(hdc, {x-5,cy-5,x+6,cy+6}, fill, 3);
			if (b.selected)
				Stroke(hdc, Mint, {{x-3,cy},{x,cy+3},{x+4,cy-3}});
			r.left += 19;
		}
		if (a == Action::Spawn || a == Action::Merchant)
		{
			Box(hdc,{x-4,cy-4,x+5,cy+5}, b.enabled ? (a == Action::Spawn ? Mint : Gold) : Dim, 4);
			r.left += 16;
		}
		if (a == Action::Save)
		{
			Box(hdc, {x+3,cy-7,x+18,cy+8}, fg, 3);
			Box(hdc, {x+6,cy-6,x+14,cy-2}, fill);
			Box(hdc, {x+6,cy+1,x+15,cy+7}, fill);
			r.left += 20;
		}
		if (a == Action::PickMap) r.left += 12;
		Label(hdc, modeTab ? _small : primary ? _bold : _font, r, b.label, fg, a == Action::PickMap ? DT_LEFT : DT_CENTER);
	};

	// Keep the toolbar visible but inactive behind the map list.
	for (const auto& b : Buttons(false)) drawButton(b);
	if (_menu)
	{
		const auto menu = Buttons(true);
		Box(hdc, {132,45,358,menu.back().rect.bottom+6}, Top, 10);
		for (const auto& b : menu) drawButton(b);
	}

	const auto pos = cell.x < 0 ? L"32 px" : std::format(L"X {:02}    Y {:02}", cell.x, cell.y);
	Label(hdc, _font, {8,564,115,600}, pos, Mint);
	Box(hdc, {120,572,121,592}, Border);
	std::wstring hint = _message;
	COLORREF hintColor = Gold;
	if (_menu)
		hint = L"이동할 맵을 선택하세요. 별표가 있는 맵에는 저장하지 않은 변경이 있습니다.";
	else if (_paletteOpen)
		hint = _paletteTab == DeletedTab ? L"클릭하여 삭제한 원본 복원   ·   좌우 방향키로 페이지 이동   ·   Esc 닫기" :
			L"배치할 그림을 선택하세요.    좌우 방향키로 페이지 이동   ·   Esc 닫기";
	else if (hovered == Action::Position)
		hint = L"B 위치 편집   ·   A 추가   ·   Ctrl+D 복제   ·   Del 삭제   ·   R 원위치";
	else if (hovered == Action::Floor)
		hint = L"T 바닥 편집   ·   1~5 타일 선택   ·   우클릭 추출   ·   R 원본 복원";
	else if (hovered == Action::FloorSample)
	{
		const int source = samples[hoveredSample], w = VillageMap::Columns(_mapId);
		hint = std::format(L"타일 {}   ·   원본 ({}, {})   ·   클릭하거나 숫자 {}로 선택한 뒤 지도에 드래그하세요.",
			hoveredSample + 1, source % w, source / w, hoveredSample + 1);
	}
	else if (hovered == Action::FloorPick)
		hint = L"지도에서 원하는 바닥 한 칸을 클릭하면 그 타일로 칠할 수 있습니다.";
	else if (hovered == Action::FloorReset)
		hint = L"R 원본 복원   ·   드래그한 칸만 원래 바닥으로 되돌립니다.   ·   Esc 칠하기";
	else if (::PtInRect(&Mini, mouse))
		hint = L"미니맵을 클릭하거나 드래그해서 원하는 위치로 이동하세요.";
	else if (mouse.y >= 9 && mouse.y < 43 && mouse.x >= 408 && mouse.x < 496)
		hint = mouse.x < 452 ? L"실행 취소   Ctrl + Z" : L"다시 실행   Ctrl + Y";
	else if (hint.empty() && ((_mode == Mode::Order && draft.orderLoadFailed) ||
		(positioning && draft.positionLoadFailed) || (flooring && draft.floorLoadFailed)))
	{
		hintColor = Coral;
		hint = std::format(L"{} 파일을 읽지 못했습니다. 파일을 확인하고 불러오기를 누르세요.",
			flooring ? L"바닥" : positioning ? L"위치" : L"순서");
	}
	else if (hint.empty() && _source)
		hint = std::format(L"{} ({}, {}) {}   →   도착 칸을 선택하세요. 맵을 바꿔도 출발 칸은 유지됩니다.",
			VillageMap::Map(_source->from).name, _source->x, _source->y, Direction(_direction));
	else if (hint.empty())
	{
		hintColor = Muted;
		if (_pan) hint = L"지도를 드래그하세요. 화면 이동 버튼을 한 번 더 누르면 편집으로 돌아갑니다.";
		else if (flooring)
		{
			if (_drag == Drag::Paint)
				hint = L"마우스를 놓으면 한 번의 작업으로 기록됩니다.   ·   Esc 드래그 취소";
			else if (GET(InputMgr)->GetButton(KeyType::SpaceBar))
				hint = L"바닥만 표시 중   ·   우클릭으로 타일 추출   ·   스페이스바를 놓으면 건물과 소품이 다시 보입니다.";
			else if (_floorTool == FloorTool::Pick)
				hint = L"가져올 바닥 타일을 클릭하세요.   ·   Esc 칠하기";
			else if (_floorTool == FloorTool::Reset)
				hint = L"클릭 또는 드래그로 원래 바닥 복원   ·   Esc 칠하기   ·   Ctrl+Z 실행 취소";
			else
				hint = L"1~5 선택   ·   우클릭 추출   ·   드래그 칠하기   ·   Space 바닥만 보기   ·   R 복원   ·   S 저장";
		}
		else if (positioning)
		{
			if (_placing)
				hint = L"클릭 배치   ·   Shift+클릭 연속 배치   ·   우클릭 또는 Esc 취소";
			else if (_drag == Drag::Prop && _selected)
			{
				const auto offset = SelectedOffset();
				hint = std::format(L"원래 위치에서 X {:+}칸   Y {:+}칸     ·     충돌과 포탈은 별도로 조정하세요.", offset.x, offset.y);
			}
			else if (_selected && !CanEditProp())
				hint = L"회복과 부활에 쓰는 침대는 위치만 옮길 수 있습니다.    드래그 또는 방향키 이동   ·   R 원위치";
			else if (_selected)
				hint = L"드래그 또는 방향키 이동   ·   R 원위치   ·   A 추가   ·   Ctrl+D 복제   ·   Del 삭제";
			else if (_palette.empty())
				hint = L"이 맵에는 추가할 수 있는 그림이 없습니다.";
			else
				hint = L"A 건물과 소품 추가   ·   클릭 선택   ·   드래그 이동   ·   충돌과 포탈은 별도로 편집하세요.";
		}
		else if (_mode == Mode::Order)
		{
			hint = _previewOn ? L"마우스를 움직여 하리와 소품의 앞뒤를 확인하세요." :
				L"같은 곳을 다시 클릭하면 겹친 소품을 차례로 선택합니다.";
			hint += L"    1 아래로   ·   2 자동   ·   3 위로";
		}
		else if (_erase) hint = _pair ? L"출발 칸을 클릭하면 연결된 왕복 포탈이 삭제됩니다." : L"출발 칸을 클릭하면 현재 방향의 포탈이 삭제됩니다.";
		else if (_mode == Mode::Portals) hint = L"방향을 고르고 출발 칸과 도착 칸을 클릭하세요. 우클릭으로 삭제하거나 취소합니다.";
		else hint = L"칸을 클릭하거나 드래그해 통행을 설정하세요. 마우스 가운데 버튼으로 지도를 움직입니다.";
		for (const auto& p : _portals)
			if (!positioning && !flooring && _mode != Mode::Order && p.from == _mapId && p.x == cell.x && p.y == cell.y)
			{
				hint = std::format(L"{}   ({}, {})   {}   →   {}   ({}, {})", map.name, p.x, p.y, Direction(p.direction),
					VillageMap::Map(p.to).name, p.destX, p.destY);
				if (p.direction == _direction) break;
			}
	}
	Label(hdc, _small, {134,564,792,600}, hint, hintColor, DT_LEFT);
}

namespace
{
	constexpr RECT Gallery{ 16,64,560,552 }, GalleryClose{ 476,73,544,103 };
	constexpr RECT GalleryPrev{ 32,498,134,534 }, GalleryNext{ 442,498,544,534 };
	constexpr int CardsPerPage = 12;
	constexpr const wchar_t* GalleryTabs[] = { L"전체", L"건물", L"자연", L"소품", L"삭제함" };

	RECT TabRect(int index)
	{
		const int x = 32 + index * 104;
		return { x,109,x+96,139 };
	}

	RECT CardRect(int index)
	{
		const int x = 32 + index % 4 * 130, y = 148 + index / 4 * 114;
		return { x,y,x+122,y+106 };
	}

	int Category(const std::wstring& sheet, Sprite* sprite)
	{
		if (sheet.ends_with(L"_buildings")) return 1;
		if (sheet == L"neuti95_nature") return 2;
		if (sheet == L"main01_garden")
		{
			const auto p = sprite->GetPos();
			return p.y == 0 && (p.x == 96 || p.x == 160) ? 2 : 3;
		}
		if (sheet == L"northforest_objects")
		{
			const auto p = sprite->GetPos();
			return (p.y == 0 && p.x == 416) || (p.y == 160 && p.x >= 672) ||
				(p.y == 256 && (p.x == 480 || p.x == 800)) ? 3 : 2;
		}
		return 3;
	}

	// Identify pictures by their atlas origin. Several placements can share the same picture.
	std::wstring CardName(const VillageMap::DrawOrderKey& key, Sprite* sprite)
	{
		struct Name { int x, y; const wchar_t* text; };
		static constexpr Name buildings[] = {
			{0,0,L"느티국민학교"}, {576,0,L"은하슈퍼"}, {800,0,L"오락실"},
			{0,256,L"이발관"}, {192,256,L"문방구"}, {0,416,L"푸른 지붕집"},
			{224,416,L"빨간 지붕 집"}, {448,416,L"초록 지붕 집"}, {672,416,L"파란 지붕 집"}
		};
		static constexpr Name nature[] = {
			{0,0,L"다리"}, {192,0,L"느티나무"}, {608,0,L"참나무"}, {0,384,L"나무"}, {128,384,L"소나무"},
			{224,384,L"바위"}, {288,384,L"수풀"}, {352,384,L"들꽃"}, {416,384,L"갈대"},
			{480,384,L"넓은 징검돌"}, {544,384,L"징검돌"}
		};
		static constexpr Name forest[] = {
			{0,0,L"느티나무"}, {416,0,L"나무다리"}, {576,0,L"참나무"}, {736,0,L"나무"},
			{576,160,L"소나무"}, {672,160,L"평상"}, {832,160,L"잠자리채"}, {416,192,L"부들"},
			{480,192,L"바위"}, {544,192,L"하얀 꽃"}, {544,224,L"분홍 꽃"}, {416,256,L"수풀"},
			{480,256,L"자전거"}, {544,256,L"징검돌 1"}, {672,256,L"들꽃"}, {736,256,L"갈대"},
			{800,256,L"종이배"}, {544,288,L"징검돌 2"}, {672,288,L"징검돌 3"},
			{704,288,L"징검돌 4"}, {736,288,L"징검돌 5"}
		};
		static constexpr Name garden[] = {
			{0,0,L"나무 난간"}, {96,0,L"파란 수국"}, {160,0,L"분홍 수국"}, {224,0,L"전망대 표지판"},
			{0,64,L"열린 철대문"}, {96,64,L"수도와 대야"}, {160,64,L"골목 화분"}, {224,64,L"음료수 상자"},
			{0,128,L"벽돌 담장"}, {96,128,L"세로 벽돌 담장"}, {128,128,L"벽돌 담장 끝"},
			{0,160,L"골목 전선"}
		};
		static constexpr Name props[] = {
			{0,0,L"전신주"}, {32,0,L"버스"}, {256,0,L"화단"}, {480,0,L"버스 정류장"},
			{608,0,L"정글짐"}, {704,0,L"교문 기둥"},
			{128,160,L"빨랫줄"}, {256,160,L"게시판"}, {352,160,L"대문"}, {448,160,L"자전거"}, {512,160,L"오락기"},
			{544,160,L"공중전화"}, {576,160,L"우체통"}, {608,160,L"벤치"}, {0,224,L"타이어"}, {96,224,L"담장"},
			{192,224,L"아이스박스"}, {256,224,L"장독"}, {320,224,L"상자"}, {352,224,L"화분"},
			{384,224,L"담장 끝"}, {416,224,L"세로 담장"}, {0,256,L"왼쪽 골대"}, {32,256,L"오른쪽 골대"},
			{64,256,L"왼쪽 문기둥"}, {96,256,L"오른쪽 문기둥"}, {128,256,L"파란 대문"}
		};
		const auto& [sheet, index] = key;
		const auto p = sprite->GetPos();
		auto match = [p](const auto& names) -> const wchar_t* {
			for (const auto& name : names)
				if (name.x == p.x && name.y == p.y) return name.text;
			return nullptr;
		};
		const auto* name = sheet == L"neuti95_buildings" ? match(buildings) :
			sheet == L"neuti95_nature" ? match(nature) : sheet == L"neuti95_props" ? match(props) :
			sheet == L"northforest_objects" ? match(forest) :
			sheet == L"main01_garden" ? match(garden) : nullptr;
		if (name) return name;
		return std::format(L"{} #{}", GalleryTabs[Category(sheet, sprite)], index + 1);
	}

	// Rendering and clicks use the same list. Deleted originals remain available as templates.
	struct GalleryPage
	{
		std::array<int, 5> counts{};
		std::vector<SpriteActor*> cards;
		int page, pages;

		GalleryPage(const std::vector<SpriteActor*>& palette, const GameResources::PropIndex& keys,
			const std::map<VillageMap::DrawOrderKey, SpriteActor*>& originals, int tab, int requested)
		{
			for (auto* prop : palette)
			{
				const int category = Category(keys.at(prop).first, prop->GetSprite());
				++counts[0];
				++counts[category];
				if (tab == 0 || tab == category) cards.push_back(prop);
			}
			for (const auto& [key, prop] : originals)
			{
				if (!prop->IsPlacementHidden()) continue;
				++counts[DeletedTab];
				if (tab == DeletedTab) cards.push_back(prop);
			}
			pages = (std::max)(1, (int(cards.size()) + CardsPerPage - 1) / CardsPerPage);
			page = std::clamp(requested, 0, pages - 1);
		}

		SpriteActor* At(int slot) const
		{
			const int index = page * CardsPerPage + slot;
			return index < int(cards.size()) ? cards[index] : nullptr;
		}
	};

	void DrawThumbnail(HDC dc, RECT area, Sprite& sprite, bool colorKey)
	{
		const auto size = sprite.GetSize(), from = sprite.GetPos();
		const int width = area.right - area.left, height = area.bottom - area.top;
		if (size.x <= 0 || size.y <= 0) return;
		const double scale = (std::min)({ 1.0, double(width) / size.x, double(height) / size.y });
		const int w = (std::max)(1, int(size.x * scale)), h = (std::max)(1, int(size.y * scale));
		const int x = area.left + (width - w) / 2, y = area.top + (height - h) / 2;
		if (colorKey)
			::TransparentBlt(dc, x, y, w, h, sprite.GetDC(), from.x, from.y, size.x, size.y, sprite.GetTransparent());
		else
			::AlphaBlend(dc, x, y, w, h, sprite.GetDC(), from.x, from.y, size.x, size.y, { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA });
	}
}

void MapEditScene::HandlePaletteInput()
{
	auto* input = GET(InputMgr);
	auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	const auto mouse = Mouse();
	const bool click = down(KeyType::LeftMouse);
	if (down(KeyType::Esc) || down(KeyType::RightMouse) ||
		(click && (!::PtInRect(&Gallery, mouse) || ::PtInRect(&GalleryClose, mouse))))
	{
		_paletteOpen = false;
		return;
	}
	const bool prev = down(KeyType::Left) || (click && ::PtInRect(&GalleryPrev, mouse));
	const bool next = down(KeyType::Right) || (click && ::PtInRect(&GalleryNext, mouse));
	if (!click && !prev && !next) return;
	const GalleryPage gallery(_palette, _propKeys, _originals, _paletteTab, _palettePage);
	if (prev || next)
	{
		_palettePage = std::clamp(gallery.page + (next ? 1 : -1), 0, gallery.pages - 1);
		return;
	}
	for (int i = 0; i <= DeletedTab; ++i)
	{
		const auto r = TabRect(i);
		if (::PtInRect(&r, mouse))
		{
			if (gallery.counts[i] || i == DeletedTab)
			{
				_paletteTab = i;
				_palettePage = 0;
			}
			return;
		}
	}
	for (int i = 0; i < CardsPerPage; ++i)
	{
		const auto r = CardRect(i);
		if (auto* prop = gallery.At(i); prop && ::PtInRect(&r, mouse))
		{
			_paletteOpen = false;
			PickPaletteItem(prop, _paletteTab == DeletedTab);
			return;
		}
	}
}

void MapEditScene::DrawPalette(HDC hdc) const
{
	const GalleryPage gallery(_palette, _propKeys, _originals, _paletteTab, _palettePage);
	const bool restoring = _paletteTab == DeletedTab;
	const auto mouse = Mouse();
	const auto& map = VillageMap::Map(_mapId);
	const int saved = ::SaveDC(hdc);
	::SetBkMode(hdc, TRANSPARENT);
	::SelectObject(hdc, ::GetStockObject(DC_BRUSH));
	::SelectObject(hdc, ::GetStockObject(NULL_PEN));
	::SetStretchBltMode(hdc, COLORONCOLOR);
	Box(hdc, Gallery, Border, 12);
	Box(hdc, {17,65,559,551}, Panel, 12);
	Label(hdc, _bold, {32,70,168,106}, restoring ? L"삭제한 물체 복원" : L"건물과 소품 추가", Text, DT_LEFT);
	Label(hdc, _small, {175,70,464,106}, map.name, Muted, DT_LEFT);

	auto button = [&](RECT r, const std::wstring& label, bool enabled, bool active = false)
	{
		const bool hover = enabled && ::PtInRect(&r, mouse);
		Box(hdc, r, active || hover ? Mint : Border, 8);
		::InflateRect(&r, -1, -1);
		Box(hdc, r, active ? Mint : hover ? RGB(57,78,94) : RGB(35,50,64), 8);
		Label(hdc, _font, r, label, active ? Top : enabled ? Text : Dim);
	};
	button(GalleryClose, L"닫기", true);
	for (int i = 0; i <= DeletedTab; ++i)
		button(TabRect(i), std::format(L"{}  {}", GalleryTabs[i], gallery.counts[i]),
			gallery.counts[i] || i == DeletedTab, i == _paletteTab);
	if (gallery.cards.empty())
		Label(hdc, _font, {32,148,544,482}, restoring ? L"삭제한 원본이 없습니다." : L"추가할 수 있는 그림이 없습니다.", Muted);
	for (int i = 0; i < CardsPerPage; ++i)
	{
		auto* prop = gallery.At(i);
		if (!prop) break;
		const auto& key = _propKeys.at(prop);
		auto* sprite = prop->GetSprite();
		auto r = CardRect(i);
		const bool hover = ::PtInRect(&r, mouse);
		const COLORREF accent = restoring ? Gold : Mint;
		Box(hdc, r, hover ? accent : Border, 8);
		::InflateRect(&r, -1, -1);
		Box(hdc, r, hover ? RGB(37,59,72) : Top, 8);
		const bool lantern = std::any_of(map.layers.begin(), map.layers.end(), [&](const auto& layer) {
			return layer.name == key.first && layer.kind == "lanterns";
		});
		const LONG split = r.bottom - (restoring ? 40 : 24);
		DrawThumbnail(hdc, {r.left+5,r.top+5,r.right-5,split-4}, *sprite, lantern);
		if (restoring)
		{
			const auto pos = prop->GetPos() - _pos;
			const int x = int(pos.x / VillageMap::CellSize), y = int(pos.y / VillageMap::CellSize);
			Label(hdc, _small, {r.left,split,r.right,split+19}, std::format(L"복원  #{}", key.second + 1), Gold);
			Label(hdc, _small, {r.left,split+19,r.right,r.bottom}, std::format(L"X {}   Y {}", x, y), Muted);
		}
		else
			Label(hdc, _small, {r.left+3,split,r.right-3,r.bottom}, CardName(key, sprite), hover ? accent : Text);
	}
	button(GalleryPrev, L"이전", gallery.page > 0);
	button(GalleryNext, L"다음", gallery.page + 1 < gallery.pages);
	Label(hdc, _font, {134,498,442,534}, std::format(L"{}   /   {}", gallery.page + 1, gallery.pages), Muted);
	::RestoreDC(hdc, saved);
}
