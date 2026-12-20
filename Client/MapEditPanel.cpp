#include "pch.h"
#include "MapEditScene.h"
#include "MapEditCanvas.h"
#include "SpriteActor.h"

namespace
{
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
	const auto& history = portals ? _linkHistory : ordering ? draft.orderHistory :
		positioning ? draft.positionHistory : draft.history;
	const bool readOnly = (ordering && draft.orderLoadFailed) || (positioning && draft.positionLoadFailed);
	const auto saveLabel = portals ? L"포탈 저장" : ordering ? L"순서 저장" : positioning ? L"위치 저장" : L"충돌 저장";
	std::vector<Button> buttons = {
		{ Action::MapList, {138, 9, 292, 43}, map.name, 0, _menu },
	};
	if (menu)
	{
		const size_t first = _page * PageSize;
		int y = 50;
		for (size_t i = first; i < world.maps.size() && i < first + PageSize; ++i, y += 36)
		{
			const auto& item = world.maps[i];
			const auto it = _maps.find(item.id);
			const bool dirty = it != _maps.end() && (it->second.dirty || it->second.orderDirty || it->second.positionDirty);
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
		{ Action::Settings, {300, 9, 390, 43}, L"맵 설정" },
		{ Action::Undo, {408, 9, 450, 43}, L"", 0, false, !history.undo.empty() },
		{ Action::Redo, {454, 9, 496, 43}, L"", 0, false, !history.redo.empty() },
		{ Action::Reload, {526, 9, 644, 43}, _confirmReload ? L"변경 버리기" : L"불러오기" },
		{ Action::Save, {652, 9, 788, 43}, saveLabel, 0, false, !readOnly },
		{ Action::Collision, {588,304,635,340}, draft.dirty ? L"충돌*" : L"충돌", 0, _mode == Mode::Collision },
		{ Action::Portals, {639,304,686,340}, _portalsDirty ? L"포탈*" : L"포탈", 0, portals },
		{ Action::Order, {690,304,737,340}, draft.orderDirty ? L"순서*" : L"순서", 0, ordering },
		{ Action::Position, {741,304,788,340}, draft.positionDirty ? L"위치*" : L"위치", 0, positioning },
		{ Action::Pan, {588,514,692,550}, L"화면 이동", 0, _pan },
		{ Action::Grid, {696,514,788,550}, L"격자", 0, _grid },
	});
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
			buttons.push_back({ portals ? Action::Direction : Action::Nudge, {x,378,x+47,414}, L"",
				unsigned(dirs[i]), portals && dirs[i] == _direction, portals || (_selected && !readOnly) });
		}
	}
	if (positioning)
	{
		const auto offset = _selected ? SelectedOffset() : VillageMap::PlacementOffset{};
		buttons.insert(buttons.end(), {
			{ Action::ResetPosition, {588,464,678,498}, L"원위치", 0, false, !readOnly && (offset.x || offset.y) },
			{ Action::Overlay, {682,464,788,498}, L"충돌 표시", 0, _overlay },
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
	if (_mode == Mode::Order || positioning)
	{
		Label(hdc, _font, {588,344,685,378}, positioning ? L"기준점" : L"그리기 순서", Text, DT_LEFT);
		Box(hdc, {588,422,788,456}, Top, 8);
		if (positioning ? draft.positionLoadFailed : draft.orderLoadFailed)
		{
			Label(hdc, _small, {685,344,788,378}, L"저장 불가", Coral, DT_RIGHT);
			Label(hdc, _small, {592,422,784,456}, positioning ? L"위치 파일 읽기 오류" : L"순서 파일 읽기 오류", Coral);
		}
		else if (_selected)
		{
			if (positioning)
			{
				const auto anchor = _selected->GetPos() - _pos;
				const auto value = std::format(L"X {}    Y {}", anchor.x / VillageMap::CellSize - 0.5f,
					anchor.y / VillageMap::CellSize - 0.5f);
				Label(hdc, _font, {638,344,788,378}, value, Gold, DT_RIGHT);
			}
			else
			{
				const int order = _selected->GetDrawOrder();
				const auto value = order == 0 ? L"자동  0" :
					std::format(L"하리 {}  {:+}", order > 0 ? L"위" : L"아래", order);
				Label(hdc, _font, {685,344,788,378}, value, order ? Gold : Mint, DT_RIGHT);
			}
			const auto& [sheet, index] = _propKeys.at(_selected);
			Label(hdc, _small, {596,422,729,456}, sheet, Text, DT_LEFT);
			Label(hdc, _small, {730,422,780,456}, std::format(L"#{}", index + 1), Mint, DT_RIGHT);
		}
		else
		{
			if (positioning) Label(hdc, _small, {660,344,788,378}, L"한 칸씩 이동", Muted, DT_RIGHT);
			Label(hdc, _small, {592,422,784,456}, L"건물이나 소품을 선택하세요", Muted);
		}
	}
	else
	{
		const bool portals = _mode == Mode::Portals;
		Label(hdc, _font, {588,344,685,378}, portals ? L"출발 방향" : L"충돌 브러시", Text, DT_LEFT);
		Label(hdc, _small, {683,344,788,378}, portals ? Direction(_direction) : L"드래그로 칠하기", Muted, DT_RIGHT);
	}
	Box(hdc, {588,505,788,506}, Border);

	auto drawButton = [&](const Button& b) {
		auto r = b.rect;
		const auto a = b.action;
		const bool hover = b.enabled && ::PtInRect(&r, mouse) && (!_menu || a == Action::PickMap || a == Action::OpenFile || a == Action::Previous || a == Action::Next);
		const bool modeTab = a == Action::Collision || a == Action::Portals || a == Action::Order || a == Action::Position;
		const bool primary = (a == Action::Save && b.enabled) || (modeTab && b.selected);
		const bool danger = (a == Action::Erase && b.selected) || (a == Action::Reload && _confirmReload)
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
			Label(hdc, _small, {r.left+7,r.top,r.left+41,r.bottom}, std::format(L"{:02}", _mapId), Mint);
			Label(hdc, _font, {r.left+45,r.top,r.right-28,r.bottom}, b.label, Text, DT_LEFT);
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
		Label(hdc, primary ? _bold : _font, r, b.label, fg, a == Action::PickMap ? DT_LEFT : DT_CENTER);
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
	else if (mouse.y >= 304 && mouse.y < 340 && mouse.x >= 741 && mouse.x < 788)
		hint = L"위치 편집   B   ·   드래그 또는 방향키로 한 칸씩 이동   ·   R 원위치";
	else if (::PtInRect(&Mini, mouse))
		hint = L"미니맵을 클릭하거나 드래그해서 원하는 위치로 이동하세요.";
	else if (mouse.y >= 9 && mouse.y < 43 && mouse.x >= 408 && mouse.x < 496)
		hint = mouse.x < 452 ? L"실행 취소   Ctrl + Z" : L"다시 실행   Ctrl + Y";
	else if (hint.empty() && ((_mode == Mode::Order && draft.orderLoadFailed) || (positioning && draft.positionLoadFailed)))
	{
		hintColor = Coral;
		hint = positioning ? L"위치 파일을 읽지 못했습니다. 파일을 확인하고 불러오기를 누르세요." :
			L"순서 파일을 읽지 못했습니다. 파일을 확인하고 불러오기를 누르세요.";
	}
	else if (hint.empty() && _source)
		hint = std::format(L"{} ({}, {}) {}   →   도착 칸을 선택하세요. 맵을 바꿔도 출발 칸은 유지됩니다.",
			VillageMap::Map(_source->from).name, _source->x, _source->y, Direction(_direction));
	else if (hint.empty())
	{
		hintColor = Muted;
		if (_pan) hint = L"지도를 드래그하세요. 화면 이동 버튼을 한 번 더 누르면 편집으로 돌아갑니다.";
		else if (positioning)
		{
			if (_drag == Drag::Prop && _selected)
			{
				const auto offset = SelectedOffset();
				hint = std::format(L"원래 위치에서 X {:+}칸   Y {:+}칸     ·     충돌과 포탈은 별도로 조정하세요.", offset.x, offset.y);
			}
			else if (_selected)
				hint = L"드래그 또는 방향키로 한 칸씩 이동   ·   R 원위치   ·   충돌과 포탈은 따로 조정하세요.";
			else
				hint = L"건물이나 소품을 드래그해 32px씩 옮기세요. 그림만 이동하며 충돌과 포탈은 그대로입니다.";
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
			if (!positioning && _mode != Mode::Order && p.from == _mapId && p.x == cell.x && p.y == cell.y)
			{
				hint = std::format(L"{}   ({}, {})   {}   →   {}   ({}, {})", map.name, p.x, p.y, Direction(p.direction),
					VillageMap::Map(p.to).name, p.destX, p.destY);
				if (p.direction == _direction) break;
			}
	}
	Label(hdc, _small, {134,564,792,600}, hint, hintColor, DT_LEFT);
}
