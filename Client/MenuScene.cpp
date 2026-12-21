#include "pch.h"
#include "MenuScene.h"
#include "PlayerArt.h"
#include "../Common/VillageMap.h"
#include "ServerSession.h"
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
	constexpr COLORREF Ink = RGB(38, 31, 41);
	constexpr COLORREF Amber = RGB(255, 213, 123);
	constexpr COLORREF Cream = RGB(255, 240, 191);
	constexpr COLORREF Paper = RGB(255, 246, 227);
	constexpr COLORREF Teal = RGB(49, 116, 124);
	constexpr COLORREF DarkTeal = RGB(31, 69, 63);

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

	// Stepped corners keep the outlines crisp on the pixel grid.
	void Plaque(HDC dc, int cx, int cy, int w, int h, COLORREF color)
	{
		Pixel(dc, cx-w+8, cy-h, 2*w-16, h*2, color);
		Pixel(dc, cx-w+4, cy-h+2, 2*w-8, 2*h-4, color);
		Pixel(dc, cx-w+2, cy-h+4, 2*w-4, 2*h-8, color);
		Pixel(dc, cx-w, cy-h+8, 2*w, 2*h-16, color);
	}

	constexpr BLENDFUNCTION Alpha{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };

	void Caption(HDC dc, int x, int y, const wchar_t* label, COLORREF color)
	{
		RECT r{ x - 110, y - 16, x + 110, y + 16 };
		::SetTextColor(dc, color);
		::DrawTextW(dc, label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	}

	// Painted enamel, like the cream and blue destination plates on a village bus.
	void DrawChoice(HDC dc, const Choice& choice, bool selected, bool pressed, float seconds)
	{
		const int y = (choice.bounds.top + choice.bounds.bottom) / 2 + (pressed ? 3 : 0);
		const int w = (choice.bounds.right - choice.bounds.left) / 2;
		const COLORREF edge = selected ? Amber : RGB(228, 191, 146);
		const COLORREF fill = selected ? Teal : Paper;
		const COLORREF line = selected ? RGB(78, 172, 170) : RGB(192, 141, 89);
		Plaque(dc, Center, y+3, w+1, 28, Ink);
		Plaque(dc, Center, y+3, w-1, 26, RGB(132, 80, 62));
		Plaque(dc, Center, y-1, w+1, 27, Ink);
		Plaque(dc, Center, y-1, w-1, 25, edge);
		Plaque(dc, Center, y-1, w-4, 22, selected ? Ink : line);
		Plaque(dc, Center, y-1, w-5, 21, fill);
		Pixel(dc, Center-w+9, y-25, 2*w-18, 1, Paper);
		Pixel(dc, Center-w+10, y-21, 2*w-20, 1, selected ? line : Cream);
		Pixel(dc, Center-w+10, y+18, 2*w-20, 2, selected ? DarkTeal : Cream);
		for (int side : { -1, 1 })
		{
			const int x = Center + side*93;
			if (selected)
			{
				const int tip = x - side*(3 + int(std::sin(seconds*5.f)*2.f));
				for (int i = 0; i < 8; ++i)
					Pixel(dc, tip+side*i, y-i-1, 2, 2*i+1, i == 7 ? Cream : Amber);
			}
			else
			{
				Pixel(dc, x-10, y-1, 21, 1, line);
				Pixel(dc, x-6, y+2, 13, 1, line);
			}
		}
		Caption(dc, Center, y+1, choice.label, selected ? DarkTeal : Cream);
		Caption(dc, Center, y-1, choice.label, selected ? Paper : Ink);
	}

	// Inset photographs and captions line up with the two ruled pages of UI_MenuAlbum.
	constexpr RECT Cards[]{ { 174, 206, 392, 484 }, { 408, 206, 626, 484 } };
	constexpr int Back = int(std::size(Cards));
	constexpr RECT BackButton{ 594, 162, 632, 200 };
	static_assert(std::size(Cards) == std::size(PlayerArt::Characters));

	int CharacterAt(POINT mouse)
	{
		if (::PtInRect(&BackButton, mouse)) return Back;
		for (int i = 0; i < Back; ++i)
			if (::PtInRect(&Cards[i], mouse)) return i;
		return -1;
	}

	// School pencil. The lead at the upper left is the click point.
	HCURSOR MakePointer()
	{
		constexpr const char* pattern[] = {
			"###", "####", "##YY##", ".#YYWG#", "..#WWGG#", "..#WGGGM#",
			"...#YGGGM#", "....#YGGGM#", ".....#YGGGM#", "......#YGGGM#",
			".......#YGGMt#", "........#GMtWT#", ".........#tWTRR#",
			"..........#TRrr#", "...........#rr#", "............##"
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
				case 'R': color = 0xffed6550; break;
				case 'r': color = 0xffb44134; break;
				case 'T': color = 0xff84b9bd; break;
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

	// A schoolyard pass. Feet use the standing and stride frames from the village sheet.
	void DrawStreet(HDC dc, Texture* cast, Texture* shadows, float seconds)
	{
		auto person = [&](int x, int y, int column, int row)
		{
			::AlphaBlend(dc, x-16, y-27, 32, 32, shadows->GetDC(), 0, 0, 32, 32, Alpha);
			::AlphaBlend(dc, x-16, y-62, 32, 64, cast->GetDC(), column*32, row*64, 32, 64, Alpha);
		};
		person(148, 470, 6, 6);
		person(188, 473, 5, 3);
		constexpr int left = 584, right = 674, feet = 480;
		const float t = std::fmod(seconds, 3.6f) / 1.8f;
		const float flight = (std::min)(1.f, std::fmod(t, 1.f) * 1.35f);
		const float travel = flight * (1.35f - 0.35f*flight);
		person(left, feet, 9, t < .11f ? 7 : 6);
		person(right, feet, 10, t >= 1.f && t < 1.11f ? 4 : 3);
		const int x = left + 14 + int((right - left - 28) * (t < 1.f ? travel : 1.f - travel));
		const int hop = int(4*flight*(1-flight)*14);
		::AlphaBlend(dc, x-16, feet-21, 32, 32, shadows->GetDC(), 32, 0, 32, 32, Alpha);
		::AlphaBlend(dc, x-16, feet-56-hop, 32, 64, cast->GetDC(), 4*32, 0, 32, 64, Alpha);
	}

	void DrawGuide(HDC dc, Texture* chicken, int x, int y, float seconds)
	{
		// Match the eight idle holds in the in-game chicken sheet.
		constexpr float ends[]{ .42f, .63f, .89f, 1.12f, 1.4f, 1.56f, 1.66f, 2.f };
		const float t = std::fmod(seconds, 2.f);
		int frame = 0;
		while (frame < 7 && t >= ends[frame]) ++frame;
		::AlphaBlend(dc, x-32, y-32, 64, 64, chicken->GetDC(), frame*64, 3*64, 64, 64, Alpha);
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
	if (_detail) ::DeleteObject(_detail);
}

void MenuScene::Init()
{
	Scene::Init();
	_lastMouse = Mouse();
	_pointer = MakePointer();
	_font = ::CreateFontW(-24, 0, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Malgun Gothic");
	_detail = ::CreateFontW(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Malgun Gothic");

	auto* resources = GET(ResMgr);
	_town = resources->LoadTexture(L"MenuTown", L"Sprite\\UI\\Menu\\UI_MenuTown.bmp");
	_album = resources->LoadTexture(L"MenuAlbum", L"Sprite\\UI\\Menu\\UI_MenuAlbum_a.bmp");
	_chicken = resources->LoadTexture(L"chicken_idle", L"Sprite\\Monster\\Chicken\\chicken_idle_a.bmp");
	_cast = resources->LoadTexture(L"NeutiCast", VillageMap::Art::Town);
	_shadows = resources->LoadTexture(L"NeutiShadows", VillageMap::Art::Shadows);
}

POINT MenuScene::Mouse() const
{
	auto input = GET(InputMgr);
	return input->IsMouseInViewport() ? input->GetMousePos() : POINT{ -1, -1 };
}

void MenuScene::Update()
{
	_seconds += DT;
	if (_choosing) GET(NetMgr)->Update();
	auto input = GET(InputMgr);
	auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	const POINT mouse = Mouse();
	const int hover = _choosing ? CharacterAt(mouse) : HitTest(mouse);
	const int count = _choosing ? static_cast<int>(std::size(Cards)) : Count;
	const bool overChoice = hover >= 0 && hover < count;
	if (overChoice && (mouse.x != _lastMouse.x || mouse.y != _lastMouse.y))
		_selected = hover;
	_lastMouse = mouse;

	const bool previous = _choosing ? down(KeyType::A) || down(KeyType::Left) : down(KeyType::W) || down(KeyType::Up);
	const bool next = _choosing ? down(KeyType::D) || down(KeyType::Right) : down(KeyType::S) || down(KeyType::Down);
	if (previous || next)
	{
		_selected = (_selected + count + (previous ? -1 : 1)) % count;
		_pressed = -1;
	}
	if (down(KeyType::LeftMouse))
	{
		_pressed = hover;
		if (overChoice) _selected = hover;
	}
	const bool released = input->GetButtonUp(KeyType::LeftMouse);
	const bool clicked = released && hover >= 0 && hover == _pressed;
	if (released) _pressed = -1;
	if (_choosing && (down(KeyType::Esc) || (clicked && hover == Back)))
	{
		GET(NetMgr)->Clear();
		_pendingStart = -1;
		_choosing = false;
		_selected = 0;
		_pressed = -1;
		return;
	}
	const bool confirm = clicked || down(KeyType::Enter) || down(KeyType::SpaceBar);
	if (!confirm && _pendingStart < 0) return;
	const int index = clicked ? hover : _selected;
	if (!_choosing && Choices[index].destination == SceneType::GameScene)
	{
		_choosing = true;
		BeginPreview();
		_pressed = -1;
		auto* resources = GET(ResMgr);
		_gearIcons = resources->LoadTexture(L"Equipment", L"Sprite\\UI\\Equipment\\ui_equipment_a.bmp");
		for (int i = 0; i < Back; ++i)
		{
			const auto character = PlayerArt::Characters[i];
			if (character == PlayerArt::Selected()) _selected = i;
			const auto& art = PlayerArt::For(character);
			auto& images = _portraits[i];
			images.idle = resources->LoadTexture(art.Key(L"Idle"), art.Sheet(L"idle"));
			images.gear = resources->LoadTexture(art.Key(L"Gear"), art.Sheet(L"gear"));
			images.clothes = resources->LoadTexture(art.Key(L"Clothes"), art.Sheet(art.clothes));
			images.icons = resources->LoadTexture(art.Key(L"Icons"), art.icons);
		}
		return;
	}

	if (_choosing)
	{
		const auto session = GET(NetMgr)->GetSession();
		if (confirm) _pendingStart = index;
		if (!session || !session->IsConnected() || !session->Ready())
		{
			if (TimedOut())
			{
				_pendingStart = -1;
				if (confirm) BeginPreview();
			}
			return;
		}

		const auto character = PlayerArt::Characters[_pendingStart];
		if (!session->EnterGame(character))
		{
			// The selected profile was claimed by another window. Refresh before starting.
			_pendingStart = -1;
			BeginPreview();
			return;
		}
		PlayerArt::Select(character);
	}
	// The scene manager destroys this scene during the call.
	GET(SceneMgr)->ChangeScene(_choosing ? SceneType::GameScene : Choices[index].destination);
}

void MenuScene::BeginPreview()
{
	_previewStart = _seconds;
	GET(NetMgr)->Init();
}

void MenuScene::DrawCard(HDC dc, int i, const Protocol::S_CharacterPreview* preview) const
{
	const auto& hero = PlayerArt::For(PlayerArt::Characters[i]);
	const auto& art = _portraits[i];
	const bool active = _selected == i;
	const int x = (Cards[i].left + Cards[i].right) / 2;
	const int y = Cards[i].top;
	const int top = y+9;
	const COLORREF accent = active ? Teal : RGB(80, 51, 56);
	const int offset = _pressed == i && active ? 2 : 0;
	const bool available = preview && preview->available();
	const int ms = int(std::fmod(_seconds + 0.28f*i, .81f) * 1000);
	const int frame = ms < 540 ? ms/180 : ms < 630 ? 3 : 4;
	auto layer = [&](Texture* source, int block)
	{
		::AlphaBlend(dc, x-32, top+37+offset, 64, 64, source->GetDC(), frame*64, (block*4+1)*64, 64, 64, Alpha);
	};
	layer(art.idle, 0);
	if (available)
	{
		// Match the in-game layering: the hem covers the waistband, and weapons stay in front.
		for (auto item : { preview->bottom(), preview->top(), preview->weapon() })
		{
			const int index = hero.GearIndex(item);
			if (index < 0) continue;
			if (index < PlayerArt::ClothesStart) layer(art.gear, index);
			else layer(art.clothes, index - PlayerArt::ClothesStart);
		}
	}
	if (active)
	{
		const int tip = top + 20 + int(2 * std::sin(_seconds*4.f));
		for (int r = 0; r < 10; ++r)
			Pixel(dc, x-9+r, tip+r, 19-2*r, 2, Ink);
		for (int r = 0; r < 7; ++r)
			Pixel(dc, x-6+r, tip+2+r, 13-2*r, 1, r ? RGB(237, 101, 80) : Cream);
	}

	const int cy = y+143+offset;
	if (active)
	{
		Plaque(dc, x, cy+1, 102, 17, DarkTeal);
		Plaque(dc, x, cy-1, 102, 16, Teal);
		// Small stitched tag at the outer end of the active name strip.
		for (int j = 0; j < 3; ++j)
			Pixel(dc, x-94+j*4, cy-5, 2, 9, Amber);
	}
	::SelectObject(dc, _font);
	Caption(dc, x-47, cy-1, hero.name, active ? Paper : Ink);
	::SelectObject(dc, _detail);
	Plaque(dc, x+50, cy-1, 45, 12, active ? DarkTeal : RGB(228, 220, 196));
	const auto level = available ? std::format(L"Lv. {}", preview->level()) : L"Lv. —";
	Caption(dc, x+50, cy-1, level.c_str(), active ? Amber : accent);
	if (!available)
	{
		Caption(dc, x, y+221, preview ? L"저장 정보 확인 불가" :
			TimedOut() ? L"정보를 불러올 수 없어요" : L"불러오는 중...", Ink);
		return;
	}

	auto row = [&](int line, const wchar_t* label, Protocol::GearItem item)
	{
		const int rowY = y+line;
		const int index = hero.GearIndex(item);
		const bool equipped = index >= 0;
		Caption(dc, x-79, rowY, label, accent);
		if (equipped)
		{
			const bool clothing = index >= PlayerArt::ClothesStart;
			auto* icons = clothing ? art.icons : _gearIcons;
			const int col = clothing ? index - PlayerArt::ClothesStart : index;
			::AlphaBlend(dc, x-52, rowY-16, 32, 32, icons->GetDC(), 32*col, 0, 32, 32, Alpha);
		}
		else
			Pixel(dc, x-40, rowY, 9, 1, RGB(174, 120, 85));
		RECT bounds{ x-15, rowY-13, x+102, rowY+13 };
		::SetTextColor(dc, equipped ? Ink : RGB(115, 97, 80));
		::DrawTextW(dc, equipped ? hero.gear[index].name : L"미착용", -1, &bounds,
			DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
	};
	row(182, L"무기", preview->weapon());
	row(218, L"상의", preview->top());
	row(254, L"하의", preview->bottom());
}

void MenuScene::DrawCharacters(HDC dc, POINT mouse) const
{
	::AlphaBlend(dc, Center-280, 150, 560, 400, _album->GetDC(), 0, 0, 560, 400, Alpha);
	Caption(dc, Center, 181, L"캐릭터 선택", Paper);
	const int x = (BackButton.left + BackButton.right)/2;
	const int y = (BackButton.top + BackButton.bottom)/2;
	Plaque(dc, x, y, 14, 14, ::PtInRect(&BackButton, mouse) ? RGB(237,101,80) : RGB(180,65,52));
	for (int i = -5; i <= 5; ++i)
	{
		Pixel(dc, x-1+i, y-1+i, 3, 3, Paper);
		Pixel(dc, x-1-i, y-1+i, 3, 3, Paper);
	}
	::SetTextCharacterExtra(dc, 0);
	const auto session = GET(NetMgr)->GetSession();
	for (int i = 0; i < Back; ++i)
		DrawCard(dc, i, session ? session->Preview(PlayerArt::Characters[i]) : nullptr);

	Plaque(dc, Center, 536, 201, 22, Ink);
	Plaque(dc, Center, 535, 199, 20, DarkTeal);
	auto hint = [&](int x, int w, const wchar_t* key, const wchar_t* text)
	{
		Plaque(dc, x, 536, w, 13, RGB(192,141,89));
		Plaque(dc, x, 535, w, 12, Cream);
		Caption(dc, x, 535, key, Ink);
		Caption(dc, x+w+25, 535, text, Paper);
	};
	if (TimedOut() && (!session || !session->IsConnected() || !session->Ready()))
	{
		Caption(dc, 273, 535, L"서버 연결 실패", Amber);
		hint(375, 28, L"Enter", L"재시도");
		hint(497, 22, L"Esc", L"뒤로");
	}
	else
	{
		hint(266, 26, L"← →", L"선택");
		hint(381, 28, L"Enter", L"시작");
		hint(493, 22, L"Esc", L"뒤로");
	}
}

void MenuScene::Render(HDC dc)
{
	const int saved = ::SaveDC(dc);
	::SelectObject(dc, ::GetStockObject(DC_BRUSH));
	::SelectObject(dc, ::GetStockObject(NULL_PEN));
	::SelectObject(dc, _font);
	::SetTextCharacterExtra(dc, 1);
	::SetBkMode(dc, TRANSPARENT);

	// Both screens share the native 800 x 600 artwork, without a second scaling pass.
	if (_choosing)
	{
		Pixel(dc, 0, 0, GWinSizeX, GWinSizeY, Ink);
		const BLENDFUNCTION dim{ AC_SRC_OVER, 0, 119, 0 };
		::AlphaBlend(dc, 0, 0, GWinSizeX, GWinSizeY, _town->GetDC(), 0, 0, GWinSizeX, GWinSizeY, dim);
		DrawCharacters(dc, Mouse());
	}
	else
	{
		::BitBlt(dc, 0, 0, GWinSizeX, GWinSizeY, _town->GetDC(), 0, 0, SRCCOPY);
		DrawStreet(dc, _cast, _shadows, _seconds);
		for (int i = 0; i < Count; ++i)
			DrawChoice(dc, Choices[i], _selected == i, _pressed == i && _selected == i, _seconds);

		const auto& r = Choices[_selected].bounds;
		const int x = r.left-34, y = (r.top+r.bottom)/2;
		::AlphaBlend(dc, x-17, y, 32, 32, _shadows->GetDC(), 0, 0, 32, 32, Alpha);
		DrawGuide(dc, _chicken, x, y, _seconds);
		if (_seconds < 0.32f)
			Utils::DrawRectAlpha(dc, { GWinSizeX / 2.f, GWinSizeY / 2.f }, GWinSizeX, GWinSizeY,
				RGB(0,0,0), BYTE(255.f * (1.f - _seconds / 0.32f)));
	}
	::RestoreDC(dc, saved);
}
