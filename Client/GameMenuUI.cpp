#include "pch.h"
#include "GameMenuUI.h"
#include "Core.h"
#include "InputMgr.h"
#include "SceneMgr.h"
#include "UI.h"

namespace
{
	constexpr int Center = GWinSizeX / 2;
	constexpr COLORREF Ink = RGB(52, 29, 33);
	constexpr COLORREF Wood = RGB(117, 55, 36);
	constexpr COLORREF Amber = RGB(230, 160, 73);
	constexpr COLORREF Gold = RGB(255, 211, 104);
	constexpr COLORREF Paper = RGB(255, 236, 191);
	constexpr COLORREF Jade = RGB(28, 80, 76);

	void Fill(HDC dc, int x, int y, int w, int h, COLORREF color)
	{
		const RECT r{ x, y, x+w, y+h };
		::SetDCBrushColor(dc, color);
		::FillRect(dc, &r, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
	}

	void PaintPanel(HDC dc, RECT r, COLORREF color, int inset = 0)
	{
		::InflateRect(&r, -inset, -inset);
		const int w = r.right-r.left, h = r.bottom-r.top;
		Fill(dc, r.left+3, r.top, w-6, h, color);
		Fill(dc, r.left+1, r.top+1, w-2, h-2, color);
		Fill(dc, r.left, r.top+3, w, h-6, color);
	}

	void Label(HDC dc, RECT r, const wchar_t* text, COLORREF color, UINT align = DT_CENTER)
	{
		::SetTextColor(dc, color);
		::DrawTextW(dc, text, -1, &r, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
	}

	void Frame(HDC dc, RECT r, const wchar_t* title)
	{
		RECT shadow = r;
		::OffsetRect(&shadow, 0, 4);
		PaintPanel(dc, shadow, Ink);
		PaintPanel(dc, r, Ink);
		PaintPanel(dc, r, Wood, 2);
		PaintPanel(dc, r, Amber, 4);
		PaintPanel(dc, r, Ink, 6);
		PaintPanel(dc, r, RGB(216,169,110), 8);
		PaintPanel(dc, r, Paper, 10);

		// Matching brass fittings on the frame and the hanging wooden sign.
		for (int x : { int(r.left)+8, int(r.right)-9 })
			for (int y : { int(r.top)+8, int(r.bottom)-9 })
			{
				Fill(dc, x-4, y-4, 9, 9, Ink);
				Fill(dc, x-3, y-3, 7, 7, Gold);
				Fill(dc, x-1, y-1, 3, 3, Wood);
			}
		const RECT sign{ Center-95, r.top-12, Center+95, r.top+35 };
		PaintPanel(dc, sign, Ink);
		PaintPanel(dc, sign, Amber, 2);
		PaintPanel(dc, sign, Ink, 4);
		PaintPanel(dc, sign, Jade, 5);
		Fill(dc, sign.left+8, sign.top+6, 174, 2, RGB(65,121,105));
		for (int dir : { -1, 1 })
		{
			const int x = Center+dir*72, y = r.top+11;
			for (int i=-5; i<=5; ++i)
				Fill(dc, x-5+abs(i), y+i, 11-2*abs(i), 1, Gold);
			Fill(dc, x-1, y-1, 3, 3, Wood);
		}
		Label(dc, sign, title, Paper);
	}

	void DrawRow(HDC dc, RECT r, const wchar_t* label, bool active, bool pressed,
		const wchar_t* value, const wchar_t* shortcut)
	{
		if (pressed) ::OffsetRect(&r, 0, 2);
		PaintPanel(dc, r, active ? Ink : RGB(140,86,51));
		PaintPanel(dc, r, active ? Gold : RGB(209,155,91), 1);
		PaintPanel(dc, r, active ? Wood : RGB(255,246,212), 3);
		PaintPanel(dc, r, active ? Jade : RGB(249,223,172), 4);
		if (active)
		{
			const int mid = (r.top+r.bottom)/2;
			for (int i=0; i<6; ++i)
			{
				Fill(dc, r.left+10+i, mid-5+i, 1, 11-2*i, Gold);
				Fill(dc, r.right-11-i, mid-5+i, 1, 11-2*i, Gold);
			}
		}
		::InflateRect(&r, -23, 0);
		Label(dc, r, label, active ? Paper : Ink, value ? DT_LEFT : DT_CENTER);
		if (value) Label(dc, r, value, active ? Gold : Jade, DT_RIGHT);
		if (shortcut)
		{
			const int mid = (r.top + r.bottom) / 2;
			const RECT key{ r.right-(shortcut[1] ? 40 : 24), mid-12, r.right, mid+12 };
			PaintPanel(dc, key, active ? Gold : Wood);
			PaintPanel(dc, key, active ? Ink : Paper, 1);
			Label(dc, key, shortcut, active ? Gold : Wood);
		}
	}
}

GameMenuUI::GameMenuUI()
{
	_titleFont = ::CreateFontW(-22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Gungsuh");
	_detailFont = ::CreateFontW(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Malgun Gothic");
	_bodyFont = ::CreateFontW(-18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Malgun Gothic");
}

GameMenuUI::~GameMenuUI()
{
	::DeleteObject(_titleFont);
	::DeleteObject(_bodyFont);
	::DeleteObject(_detailFont);
}

void GameMenuUI::Bind(UI* miniMap, UI* inventory, UI* shop, QuickSlots& slots)
{
	_miniMap = miniMap;
	_inventory = inventory;
	_shop = shop;
	_slots = &slots;
}

int GameMenuUI::Count() const
{
	if (IsEquipmentOpen()) return GearAction + 1;
	if (IsCharacterOpen()) return 1;
	return Confirming() ? 2 : (_page == Page::Settings ? 3 : static_cast<int>(std::size(MenuPages)));
}

RECT GameMenuUI::Bounds(int index) const
{
	if (IsEquipmentOpen()) return GearButton(index);
	if (IsCharacterOpen()) return CharacterCloseButton();
	if (Confirming())
	{
		const int cx = Center + (index == 0 ? -65 : 65);
		return { cx-58, 323, cx+58, 365 };
	}
	const int cy = (_page == Page::Menu ? 156 : 234) + index*52;
	return { Center-123, cy-21, Center+123, cy+21 };
}

void GameMenuUI::Show(Page page, int selected)
{
	if (page == Page::Character || page == Page::Equipment || page == Page::Skill)
	{
		if (!GET(SceneMgr)->GetMyPlayer() || _shop->IsVisible())
			return;
		if (!PlayerPage())
			_fromMenu = _page == Page::Menu;
		_inventory->SetVisible(false);
	}
	_skillTab = 0;
	_dragSkill = Skills::None;
	_choosingSlot = false;
	_page = page;
	_selected = selected;
	_hot = _pressed = -1;
}

void GameMenuUI::Back()
{
	if (_page == Page::Menu || (PlayerPage() && !_fromMenu))
	{
		Show(Page::Closed);
		return;
	}
	for (int i = 0; i < static_cast<int>(std::size(MenuPages)); ++i)
		if (MenuPages[i] == _page)
		{
			Show(Page::Menu, i);
			return;
		}
}

GameMenuUI::Action GameMenuUI::Select(int index)
{
	if (IsEquipmentOpen())
	{
		if (index == GearClose) Show(Page::Closed);
		else ToggleEquipment(index == GearAction ? _selected : index);
	}
	else if (IsCharacterOpen())
		Show(Page::Closed);
	else if (Confirming())
	{
		if (index == 1) return _page == Page::Leave ? Action::MainMenu : Action::Quit;
		Back();
	}
	else if (_page == Page::Settings)
	{
		if (index == 0) _miniMap->SetVisible(!_miniMap->IsVisible());
		else if (index == 1) GET(Core)->ToggleIntegerScale();
		else Back();
	}
	else
		Show(MenuPages[index]);
	return Action::Consume;
}

GameMenuUI::Action GameMenuUI::Update()
{
	auto* input = GET(InputMgr);
	auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	const POINT mouse = input->IsMouseInViewport() ? input->GetMousePos() : POINT{ -1,-1 };
	const bool moved = mouse.x != _mouse.x || mouse.y != _mouse.y;
	_mouse = mouse;
	const bool released = input->GetButtonUp(KeyType::LeftMouse);
	const bool playerPage = PlayerPage();
	if (playerPage && (!GET(SceneMgr)->GetMyPlayer() || down(KeyType::I)))
	{
		if (GET(SceneMgr)->GetMyPlayer()) _inventory->SetVisible(true);
		Show(Page::Closed);
		return Action::Consume;
	}
	if ((down(KeyType::C) || down(KeyType::E) || down(KeyType::Tab)) && !_shop->IsVisible() &&
		(_page == Page::Closed || _page == Page::Menu || playerPage))
	{
		const auto page = down(KeyType::Tab) ? Page::Skill :
			down(KeyType::E) ? Page::Equipment : Page::Character;
		Show(_page == page ? Page::Closed : page);
		return Action::Consume;
	}
	if (_page == Page::Closed)
	{
		if (!down(KeyType::Esc) || _shop->IsVisible()) return Action::Pass;
		if (_inventory->IsVisible()) _inventory->SetVisible(false);
		else Show(Page::Menu);
		return Action::Consume;
	}

	if (down(KeyType::Esc))
	{
		Back();
		return Action::Consume;
	}
	if (IsSkillOpen())
	{
		UpdateSkills();
		return Action::Consume;
	}
	_hot = -1;
	for (int i=0; i<Count(); ++i)
	{
		const RECT r = Bounds(i);
		if (::PtInRect(&r, mouse)) _hot = i;
	}
	if (down(KeyType::LeftMouse)) _pressed = _hot;
	if (_hot >= 0 && (!IsEquipmentOpen() || _hot < GearClose) && (moved || down(KeyType::LeftMouse)))
		_selected = _hot;
	if (released)
	{
		const bool clicked = _pressed >= 0 && _pressed == _hot;
		_pressed = -1;
		if (clicked) return Select(_hot);
	}
	// Only the close control is clickable on the read-only character page.
	if (IsCharacterOpen()) return Action::Consume;
	if (IsEquipmentOpen())
	{
		// Two columns, each with two choices. The close and action buttons never take keyboard focus.
		if (down(KeyType::Up) || down(KeyType::Down) || down(KeyType::W) || down(KeyType::S))
			_selected ^= 1;
		if (down(KeyType::Left) || down(KeyType::Right) || down(KeyType::A) || down(KeyType::D))
			_selected ^= 2;
		if (down(KeyType::Enter) || down(KeyType::SpaceBar))
			return Select(_selected);
		return Action::Consume;
	}
	const bool prev = down(KeyType::W) || down(KeyType::Up) || (Confirming() && down(KeyType::Left));
	const bool next = down(KeyType::S) || down(KeyType::Down) || (Confirming() && down(KeyType::Right));
	if (prev || next)
	{
		_selected = (_selected + Count() + (prev ? -1 : 1)) % Count();
		_pressed = -1;
	}
	if (down(KeyType::Enter) || down(KeyType::SpaceBar)) return Select(_selected);
	return Action::Consume;
}

void GameMenuUI::Render(HDC dc) const
{
	if (!IsOpen()) return;
	const int saved = ::SaveDC(dc);
	if (!saved) return;
	Utils::DrawRectAlpha(dc, { GWinSizeX/2.f, GWinSizeY/2.f }, GWinSizeX, GWinSizeY, RGB(19,16,26), 117);
	::SetBkMode(dc, TRANSPARENT);
	if (PlayerPage())
	{
		RenderPlayerPage(dc);
		::RestoreDC(dc, saved);
		if (IsSkillOpen()) RenderSkillTray(dc);
		return;
	}
	::SelectObject(dc, _titleFont);
	const bool settings = _page == Page::Settings;
	const RECT frame = Confirming() ? RECT{ Center-156,216,Center+156,390 }
		: RECT{ Center-152,settings ? 160 : 82,Center+152,settings ? 386 : 516 };
	const wchar_t* title = settings ? L"환경설정" : _page == Page::Leave ? L"메인 화면"
		: _page == Page::Quit ? L"게임 종료" : L"게임 메뉴";
	Frame(dc, frame, title);
	::SelectObject(dc, _bodyFont);
	if (Confirming())
		Label(dc, { Center-148,256,Center+148,312 },
			_page == Page::Leave ? L"메인 화면으로 돌아갈까요?" : L"게임을 종료할까요?", Ink);
	const wchar_t* menu[]{ L"계속하기", L"캐릭터 정보", L"장비", L"스킬", L"환경설정", L"메인 화면", L"게임 종료" };
	static_assert(std::size(menu) == std::size(MenuPages));
	const wchar_t* options[]{ L"미니맵", L"화면 배율", L"돌아가기" };
	const wchar_t* confirm[]{ L"취소", _page == Page::Leave ? L"돌아가기" : L"종료" };
	for (int i=0; i<Count(); ++i)
	{
		const wchar_t* text = Confirming() ? confirm[i] : settings ? options[i] : menu[i];
		const wchar_t* value = nullptr;
		const wchar_t* shortcut = nullptr;
		if (_page == Page::Menu && MenuPages[i] == Page::Character) shortcut = L"C";
		if (_page == Page::Menu && MenuPages[i] == Page::Equipment) shortcut = L"E";
		if (_page == Page::Menu && MenuPages[i] == Page::Skill) shortcut = L"Tab";
		if (settings && i == 0) value = _miniMap->IsVisible() ? L"켜짐" : L"꺼짐";
		if (settings && i == 1) value = GET(Core)->IsIntegerScale() ? L"정수 배율" : L"창에 맞춤";
		DrawRow(dc, Bounds(i), text, i == _selected, i == _pressed && i == _hot, value, shortcut);
	}
	::RestoreDC(dc, saved);
}
