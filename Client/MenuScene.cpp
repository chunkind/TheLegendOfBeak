#include "pch.h"
#include "MenuScene.h"
#include "Core.h"
#include "InputMgr.h"
#include "ResMgr.h"
#include "SceneMgr.h"
#include "Texture.h"
#include "TimeMgr.h"
#include <cmath>

namespace
{
	struct Choice
	{
		const wchar_t* label;
		SceneType destination;
		RECT bounds;
	};
	constexpr int Center = GWinSizeX / 2;
	constexpr Choice Choices[] = {
		{ L"게임 시작", SceneType::GameScene,    { Center - 122, 384, Center + 122, 440 } },
		{ L"맵 제작",   SceneType::MapEditScene, { Center - 122, 452, Center + 122, 508 } },
	};
	constexpr int Count = _countof(Choices);
	constexpr COLORREF Ink = RGB(23, 17, 27);
	constexpr COLORREF Amber = RGB(245, 188, 88);
	constexpr COLORREF Cream = RGB(255, 242, 177);

	int HitTest(POINT p)
	{
		for (int i = 0; i < Count; ++i)
			if (::PtInRect(&Choices[i].bounds, p)) return i;
		return -1;
	}

	void Pixel(HDC dc, int x, int y, int w, int h, COLORREF color)
	{
		::SetDCBrushColor(dc, color);
		const RECT box = { x, y, x + w, y + h };
		::FillRect(dc, &box, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
	}

	// Stepped cuts give the lacquer and the metal trim a common pixel silhouette.
	void Plaque(HDC dc, int cx, int cy, int w, int h, COLORREF color)
	{
		Pixel(dc, cx-w+8, cy-h, 2*w-16, h*2, color);
		Pixel(dc, cx-w+4, cy-h+2, 2*w-8, 2*h-4, color);
		Pixel(dc, cx-w+2, cy-h+4, 2*w-4, 2*h-8, color);
		Pixel(dc, cx-w, cy-h+8, 2*w, 2*h-16, color);
	}

	void Star(HDC dc, int x, int y, int r, COLORREF color)
	{
		Pixel(dc, x-r, y, 2*r+1, 1, color);
		Pixel(dc, x, y-r, 1, 2*r+1, color);
		if (r > 2) Pixel(dc, x-1, y-1, 3, 3, Cream);
	}

	void DrawChoice(HDC dc, const Choice& choice, bool selected, bool pressed, float seconds)
	{
		const int y = (choice.bounds.top + choice.bounds.bottom) / 2 + (pressed ? 2 : 0);
		const int w = selected ? 122 : 113;
		const int h = selected ? 28 : 25;
		const COLORREF trim = selected ? Amber : RGB(157, 120, 78);
		const COLORREF shine = selected ? Cream : RGB(205, 167, 109);
		const COLORREF edge = selected ? RGB(145, 73, 28) : RGB(73, 47, 41);
		const COLORREF body = selected ? RGB(17, 67, 71) : RGB(23, 31, 46);
		Plaque(dc, Center, y+2, w+2, h+2, RGB(16, 16, 26));
		Plaque(dc, Center, y, w+2, h+1, Ink);
		Plaque(dc, Center, y, w, h, edge);
		Plaque(dc, Center, y-1, w, h-1, trim);
		Plaque(dc, Center, y, w-2, h-3, Ink);
		Plaque(dc, Center, y, w-4, h-5, body);
		// Overlapping bands keep the changing light on the lacquer crisp at 1x.
		Plaque(dc, Center, y-6, w-5, h-11, selected ? RGB(22,78,78) : RGB(32,41,56));
		Plaque(dc, Center, y-12, w-6, h-17, selected ? RGB(29,91,85) : RGB(37,47,63));
		Pixel(dc, Center-w+10, y+h-10, 2*w-20, 4, selected ? RGB(16,56,63) : RGB(21,27,40));
		Pixel(dc, Center-w+9, y-h, 2*w-18, 1, shine);
		Pixel(dc, Center-w+11, y-h+5, 2*w-22, 1, selected ? RGB(62,135,121) : RGB(54,65,77));
		Pixel(dc, Center-w+11, y+h-6, 2*w-22, 1, RGB(12,27,39));

		// Paired gilt fittings and jade inlays echo the ornaments on the village chests.
		for (int side : { -1, 1 })
		{
			const int x = Center + side * (w-7);
			for (int sign : { -1, 1 })
			{
				const int k = y + sign*(h-6);
				const int left = side > 0 ? x-21 : x;
				Pixel(dc, left, k-1, 21, 2, trim);
				Pixel(dc, x-side*4-1, (std::min)(k,k-sign*8), 2, 9, trim);
				Pixel(dc, side > 0 ? x-12 : x+4, k-sign*8, 9, 2, trim);
				Pixel(dc, x-side*12-1, (std::min)(k-sign*3,k-sign*8), 2, 6, trim);
				Pixel(dc, x-side*19-1, k-sign*2, 3, 3, shine);
			}
			const POINT outer[] = {{x-11,y},{x,y-11},{x+11,y},{x,y+11}};
			const POINT inner[] = {{x-7,y},{x,y-7},{x+7,y},{x,y+7}};
			::SetDCBrushColor(dc, Ink);
			::Polygon(dc, outer, 4);
			::SetDCBrushColor(dc, trim);
			::Polygon(dc, inner, 4);
			Pixel(dc, x-3, y-3, 6, 6, edge);
			Pixel(dc, x-2, y-2, 4, 4, selected ? RGB(114,244,204) : shine);
			const int tip = Center + side * (choice.destination == SceneType::GameScene ? 74 : 63);
			const int line = w - abs(tip-Center) - 29;
			Pixel(dc, side > 0 ? tip : tip-line, y, line, 1, trim);
			Pixel(dc, tip-2, y-2, 5, 5, trim);
			Pixel(dc, tip-1, y-1, 3, 3, shine);
		}

		RECT text = { Center-65, y-22, Center+65, y+22 };
		constexpr UINT flags = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
		::SetTextColor(dc, Ink);
		::OffsetRect(&text, 0, 2);
		::DrawTextW(dc, choice.label, -1, &text, flags);
		::OffsetRect(&text, 0, -2);
		::SetTextColor(dc, selected ? RGB(255,245,196) : RGB(223,207,173));
		::DrawTextW(dc, choice.label, -1, &text, flags);
		if (selected)
		{
			const int glint = 2 + int((1 + std::sin(seconds*3.8f))*1.6f);
			Star(dc, Center+w-7, y, glint, Cream);
			Star(dc, Center+w-24, y-h, 6-glint, RGB(255,231,146));
		}
	}

	// Native 32px quill cursor. The top-left nib is the click point.
	HCURSOR MakePointer()
	{
		constexpr const char* pattern[] = {
			"####", "#WWG###", "#WYYWYG##", "#GYWYYWYG##",
			".#YYWYYYGGG#", ".#GYGWYYYGG#", ".#WYGMWYYY#", "..#GYGMWGG#",
			"..#WYYGMG##", "...#GGGG#T#", "...###G#Tt#", "......##t#G#",
			"........##GG#", "..........#GG#", "...........#G#", "............#"
		};
		BITMAPINFO info{};
		info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		info.bmiHeader.biWidth = 32;
		info.bmiHeader.biHeight = -32;
		info.bmiHeader.biPlanes = 1;
		info.bmiHeader.biBitCount = 32;
		void* pixels = nullptr;
		auto dib = ::CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
		if (!dib) return nullptr;
		auto* data = static_cast<DWORD*>(pixels);
		for (int y = 0; y < 32; ++y)
		{
			const std::string_view row(pattern[y/2]);
			for (int x = 0; x < 32; ++x)
			{
				const char dot = x/2 < int(row.size()) ? row[x/2] : '.';
				DWORD color = 0;
				switch (dot)
				{
				case '#': color = 0xff291928; break;
				case 'W': color = 0xffffffff; break;
				case 'Y': color = 0xffffefad; break;
				case 'G': color = 0xffedab47; break;
				case 'M': color = 0xffae5831; break;
				case 'T': color = 0xff75eac6; break;
				case 't': color = 0xff216264; break;
				}
				data[32*y+x] = color;
			}
		}
		DWORD mask[32]{};
		ICONINFO cursor{ FALSE, 1, 1, ::CreateBitmap(32, 32, 1, 1, mask), dib };
		const auto handle = static_cast<HCURSOR>(::CreateIconIndirect(&cursor));
		::DeleteObject(cursor.hbmMask);
		::DeleteObject(dib);
		return handle;
	}

	void DrawGuide(HDC dc, int x, int y, float seconds)
	{
		// A travelling hen drawn at 2x. Keep the beak level with the selected label.
		static const char* bird[] = {
			"..........##.##", ".........#RR#RR#", "........#RrrrrR#",
			"........#r#####r#", ".......##WWWWWW##", "......#WWWWWWWWW#",
			".##...#WWWWWWW#WW#", "#WW###WWWWWWWW#WW###", "#SSWW#WWWWWWPWWW#YYG#",
			".#WWWW##WWWWWWWW#GG#", ".#SWWWTT########r##", "..#SWTTTttttTTTT#",
			"..#t#t#SWWWWWWWS#", ".#TT#WWSSSWWWSSS#", ".#t##SSWWWWWSSS#",
			"..#..##SSSSSS##", ".......######", ".......#Y#.#Y#",
			".......#YG##YG#", "........##..##"
		};
		y += int(std::round(std::sin(seconds*4.f)*2.f));
		for (int row = 0; row < _countof(bird); ++row)
		{
			for (int column = 0; bird[row][column]; ++column)
			{
				COLORREF color = Ink;
				switch (bird[row][column])
				{
				case '.': continue;
				case 'W': color = RGB(255,250,224); break;
				case 'S': color = RGB(223,186,169); break;
				case 'P': color = RGB(255,164,130); break;
				case 'R': color = RGB(255,82,49); break;
				case 'r': color = RGB(158,36,44); break;
				case 'T': color = RGB(47,194,169); break;
				case 't': color = RGB(18,100,108); break;
				case 'Y': color = Cream; break;
				case 'G': color = Amber; break;
				}
				Pixel(dc, x + column*2, y + row*2, 2, 2, color);
			}
		}
	}
}

MenuScene::~MenuScene()
{
	if (_pointer)
	{
		if (::GetCursor() == _pointer)
			::SetCursor(::LoadCursorW(nullptr, IDC_ARROW));
		::DestroyCursor(_pointer);
	}
	if (_font) ::DeleteObject(_font);
	if (_landscape) ::DeleteDC(_landscape);
	if (_backdrop) ::DeleteObject(_backdrop);
}

void MenuScene::Init()
{
	Scene::Init();
	_lastMouse = Mouse();
	_pointer = MakePointer();
	_font = ::CreateFontW(-24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Gungsuh");

	// Resample the artwork once, then composite the two interactive choices at native game resolution.
	auto* image = GET(ResMgr)->LoadTexture(L"MenuNight", L"Sprite\\UI\\Menu\\UI_MenuNight.bmp");
	const auto size = image->GetSize();
	_landscape = ::CreateCompatibleDC(image->GetDC());
	_backdrop = ::CreateCompatibleBitmap(image->GetDC(), GWinSizeX, GWinSizeY);
	::SelectObject(_landscape, _backdrop);
	::SetStretchBltMode(_landscape, HALFTONE);
	::SetBrushOrgEx(_landscape, 0, 0, nullptr);
	::StretchBlt(_landscape, 0, 0, GWinSizeX, GWinSizeY, image->GetDC(), 0, 0, size.x, size.y, SRCCOPY);
}

POINT MenuScene::Mouse() const
{
	auto input = GET(InputMgr);
	return input->IsMouseInViewport() ? input->GetMousePos() : POINT{ -1, -1 };
}

void MenuScene::Update()
{
	_seconds += DT;
	auto* input = GET(InputMgr);
	auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	const POINT mouse = Mouse();
	const int hover = HitTest(mouse);
	// Only a moving pointer takes selection back from the keyboard.
	if (hover >= 0 && (mouse.x != _lastMouse.x || mouse.y != _lastMouse.y))
		_selected = hover;
	_lastMouse = mouse;

	const bool up = down(KeyType::W) || down(KeyType::Up);
	const bool next = down(KeyType::S) || down(KeyType::Down);
	if (up || next)
	{
		_selected = (_selected + Count + (up ? -1 : 1)) % Count;
		_pressed = -1;
	}
	if (down(KeyType::LeftMouse))
	{
		_pressed = hover;
		if (hover >= 0) _selected = hover;
	}
	const bool released = input->GetButtonUp(KeyType::LeftMouse);
	const bool clicked = released && hover >= 0 && hover == _pressed;
	if (released) _pressed = -1;
	if (clicked || down(KeyType::Enter) || down(KeyType::SpaceBar))
	{
		// The scene manager destroys this scene during the call.
		GET(SceneMgr)->ChangeScene(Choices[clicked ? hover : _selected].destination);
		return;
	}
}

void MenuScene::Render(HDC dc)
{
	const int saved = ::SaveDC(dc);
	::BitBlt(dc, 0, 0, GWinSizeX, GWinSizeY, _landscape, 0, 0, SRCCOPY);
	::SelectObject(dc, ::GetStockObject(DC_BRUSH));
	::SelectObject(dc, ::GetStockObject(NULL_PEN));
	::SelectObject(dc, _font);
	::SetTextCharacterExtra(dc, 1);
	::SetBkMode(dc, TRANSPARENT);

	// Small drifting lights along the dark riverbank. Keep the sky and moon unobstructed.
	constexpr POINT bank[] = { {207,444}, {272,361}, {231,514}, {310,543}, {565,518},
		{614,473}, {642,536}, {710,485}, {518,555}, {68,323}, {348,352}, {752,459} };
	for (int i = 0; i < _countof(bank); ++i)
	{
		const float phase = _seconds * (1.15f + 0.07f*i) + i*2.5f;
		const float pulse = std::sin(phase);
		if (pulse < -0.15f) continue;
		const int x = bank[i].x + int(7 * std::cos(phase*0.42f));
		const int y = bank[i].y + int(6 * std::sin(phase*0.63f));
		Star(dc, x, y, int(pulse*2.2f), pulse > 0.65f ? Cream : Amber);
	}
	for (int i = 0; i < Count; ++i)
		DrawChoice(dc, Choices[i], _selected == i, _pressed == i && _selected == i, _seconds);

	const auto& r = Choices[_selected].bounds;
	DrawGuide(dc, r.left - 46, (r.top + r.bottom)/2 - 18, _seconds);
	if (_seconds < 0.32f)
		Utils::DrawRectAlpha(dc, { GWinSizeX / 2.f, GWinSizeY / 2.f }, GWinSizeX, GWinSizeY,
			RGB(0,0,0), BYTE(255.f * (1.f - _seconds / 0.32f)));
	::RestoreDC(dc, saved);
}
