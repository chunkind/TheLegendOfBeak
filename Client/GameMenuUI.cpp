#include "pch.h"
#include "GameMenuUI.h"
#include "Core.h"
#include "InputMgr.h"
#include "PlayerArt.h"
#include "ServerSession.h"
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
	const int cy = _page == Page::Menu ? 129 + index*46 : 234 + index*52;
	return { Center-123, cy-21, Center+123, cy+21 };
}

void GameMenuUI::Show(Page page, int selected)
{
	if (page == Page::Character || page == Page::Equipment || page == Page::Skill || page == Page::Journal)
	{
		if (!GET(SceneMgr)->GetMyPlayer() || _shop->IsVisible())
			return;
		if (!PlayerPage())
			_fromMenu = _page == Page::Menu;
		_inventory->SetVisible(false);
	}
	if (page == Page::World || _page == Page::World)
	{
		const auto session = GET(NetMgr)->GetSession();
		_worldRevision = session ? session->WorldRevision() : 0;
		_visitCode.clear();
		_worldMessage = nullptr;
	}
	_skillTab = 0;
	_dragSkill = Skills::None;
	_choosingSlot = false;
	_page = page;
	_selected = page == Page::Journal ? JournalStart() : selected;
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
	if ((down(KeyType::C) || down(KeyType::E) || down(KeyType::Tab) || down(KeyType::B)) && !_shop->IsVisible() &&
		(_page == Page::Closed || _page == Page::Menu || playerPage))
	{
		const auto page = down(KeyType::B) ? Page::Journal : down(KeyType::Tab) ? Page::Skill :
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
	if (_page == Page::World)
	{
		UpdateWorld(moved);
		return Action::Consume;
	}
	if (_page == Page::Journal)
	{
		UpdateJournal();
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
		const int dx = int(down(KeyType::Right) || down(KeyType::D)) - int(down(KeyType::Left) || down(KeyType::A));
		const int dy = int(down(KeyType::Down) || down(KeyType::S)) - int(down(KeyType::Up) || down(KeyType::W));
		if (dx || dy)
			_selected = MoveGearSelection(_selected, dx, dy);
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
		if (_page == Page::Journal) RenderJournal(dc);
		else RenderPlayerPage(dc);
		::RestoreDC(dc, saved);
		if (IsSkillOpen()) RenderSkillTray(dc);
		return;
	}
	::SelectObject(dc, _titleFont);
	if (_page == Page::World)
	{
		RenderWorld(dc);
		::RestoreDC(dc, saved);
		return;
	}
	const bool settings = _page == Page::Settings;
	const RECT frame = Confirming() ? RECT{ Center-156,216,Center+156,390 }
		: RECT{ Center-152,settings ? 160 : 59,Center+152,settings ? 386 : 539 };
	const wchar_t* title = settings ? L"환경설정" : _page == Page::Leave ? L"메인 화면"
		: _page == Page::Quit ? L"게임 종료" : L"게임 메뉴";
	Frame(dc, frame, title);
	::SelectObject(dc, _bodyFont);
	if (Confirming())
		Label(dc, { Center-148,256,Center+148,312 },
			_page == Page::Leave ? L"메인 화면으로 돌아갈까요?" : L"게임을 종료할까요?", Ink);
	const wchar_t* menu[]{ L"계속하기", L"캐릭터 정보", L"장비", L"스킬", L"친구 초대 · 방문", L"낚시 도감", L"환경설정", L"메인 화면", L"게임 종료" };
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
		if (_page == Page::Menu && MenuPages[i] == Page::Journal) shortcut = L"B";
		if (settings && i == 0) value = _miniMap->IsVisible() ? L"켜짐" : L"꺼짐";
		if (settings && i == 1) value = GET(Core)->IsIntegerScale() ? L"정수 배율" : L"창에 맞춤";
		DrawRow(dc, Bounds(i), text, i == _selected, i == _pressed && i == _hot, value, shortcut);
	}
	::RestoreDC(dc, saved);
}

namespace
{
	constexpr int InviteDigits = 8;
	constexpr RECT VisitField{ 208, 350, 452, 392 };
	enum class Invite { Issue, Copy, Close, Visit, Return, Back };

	// A list of only the controls currently available, in keyboard focus order.
	struct WorldPanel
	{
		struct Button { Invite action; RECT rect; const wchar_t* label; };
		Button buttons[5]{};
		int count = 0;
		int visit = -1;

		explicit WorldPanel(const Protocol::S_World& world)
		{
			if (world.visiting())
			{
				buttons[count++] = { Invite::Return, { 274,301,526,343 }, L"내 월드로 돌아가기" };
				buttons[count++] = { Invite::Back, { 274,352,526,394 }, L"메뉴로" };
				return;
			}
			if (!world.code().empty())
			{
				buttons[count++] = { Invite::Copy, { 466,181,592,223 }, L"복사" };
				buttons[count++] = { Invite::Issue, { 208,231,394,273 }, L"새 코드 받기" };
				buttons[count++] = { Invite::Close, { 406,231,592,273 }, L"초대 닫기" };
			}
			else
				buttons[count++] = { Invite::Issue, { 274,217,526,259 }, L"초대 코드 받기" };
			if (world.players() == 1)
			{
				visit = count;
				buttons[count++] = { Invite::Visit, { 466,350,592,392 }, L"방문하기" };
			}
			buttons[count++] = { Invite::Back, { 304,446,496,488 }, L"메뉴로" };
		}
	};

	bool CopyInvite(const std::string& code)
	{
		if (code.size() != InviteDigits) return false;
		const auto memory = ::GlobalAlloc(GMEM_MOVEABLE, (InviteDigits+1) * sizeof(wchar_t));
		if (!memory) return false;
		bool copied = false;
		if (auto* digits = static_cast<wchar_t*>(::GlobalLock(memory)))
		{
			for (int i=0; i<InviteDigits; ++i) digits[i] = code[i];
			digits[InviteDigits] = L'\0';
			::GlobalUnlock(memory);
			if (::OpenClipboard(GET(Core)->GetHwnd()))
			{
				copied = ::EmptyClipboard() && ::SetClipboardData(CF_UNICODETEXT, memory);
				::CloseClipboard();
			}
		}
		if (!copied) ::GlobalFree(memory);
		return copied;
	}

	bool PasteInvite(std::string& code)
	{
		if (!::OpenClipboard(GET(Core)->GetHwnd())) return false;
		std::string digits;
		bool valid = false;
		if (const auto memory = ::GetClipboardData(CF_UNICODETEXT))
		{
			if (auto* text = static_cast<const wchar_t*>(::GlobalLock(memory)))
			{
				const auto length = ::GlobalSize(memory) / sizeof(wchar_t);
				for (size_t i=0; i<length && i<32; ++i)
				{
					const wchar_t ch = text[i];
					if (!ch)
					{
						valid = digits.size() == InviteDigits;
						break;
					}
					if (ch == L' ' || ch == L'-' || ch == L'\r' || ch == L'\n') continue;
					if (ch < L'0' || ch > L'9' || digits.size() == InviteDigits) break;
					digits += static_cast<char>(ch);
				}
				::GlobalUnlock(memory);
			}
		}
		::CloseClipboard();
		if (valid) code = digits;
		else code.clear();
		return valid;
	}

	const wchar_t* WorldError(Protocol::WorldResult result)
	{
		switch (result)
		{
		case Protocol::WORLD_OK: return nullptr;
		case Protocol::WORLD_INVALID: return L"초대 코드가 틀렸거나 만료됐어요.";
		case Protocol::WORLD_FULL: return L"친구 월드에 빈자리가 없어요.";
		case Protocol::WORLD_BUSY: return L"지금은 이동할 수 없어요. 잠시 후 다시 시도해 주세요.";
		case Protocol::WORLD_HOST_LEFT: return L"친구가 나가서 내 월드로 돌아왔어요.";
		case Protocol::WORLD_RETRY: return L"입력 횟수를 초과했어요. 잠시 후 다시 시도해 주세요.";
		default: return L"지금은 월드를 이용할 수 없어요.";
		}
	}
}

void GameMenuUI::UpdateWorld(bool moved)
{
	const auto session = GET(NetMgr)->GetSession();
	if (!session || !session->IsConnected() || !session->World().capacity() || session->WorldPending()) return;
	const auto& world = session->World();
	const WorldPanel panel(world);
	if (_worldRevision != session->WorldRevision())
	{
		_worldRevision = session->WorldRevision();
		_hot = _pressed = -1;
		_worldMessage = WorldError(world.result());
		_selected = _worldMessage && panel.visit >= 0 ? panel.visit : 0;
	}

	auto* input = GET(InputMgr);
	auto down = [input](KeyType key) { return input->GetButtonDown(key); };
	const auto ctrl = static_cast<KeyType>(VK_CONTROL);
	const bool control = down(ctrl) || input->GetButton(ctrl);
	const bool click = down(KeyType::LeftMouse);
	_hot = -1;
	for (int i=0; i<panel.count; ++i)
		if (::PtInRect(&panel.buttons[i].rect, _mouse)) _hot = i;
	if (_hot >= 0 && (moved || click)) _selected = _hot;
	if (click) _pressed = _hot;
	const bool released = input->GetButtonUp(KeyType::LeftMouse);
	const bool activate = released && _pressed >= 0 && _pressed == _hot;
	if (released) _pressed = -1;

	const bool prev = down(KeyType::W) || down(KeyType::Up) || down(KeyType::Left);
	const bool next = down(KeyType::S) || down(KeyType::Down) || down(KeyType::Right) || down(KeyType::Tab);
	if (prev || next) _selected = (_selected + panel.count + (prev ? -1 : 1)) % panel.count;

	if (panel.visit >= 0)
	{
		if (click && ::PtInRect(&VisitField, _mouse)) _selected = panel.visit;
		if (control && down(KeyType::V))
		{
			_selected = panel.visit;
			_worldMessage = PasteInvite(_visitCode) ? nullptr : L"숫자 8자리 코드를 복사해 주세요.";
			return;
		}
		if (down(static_cast<KeyType>(VK_BACK)) || down(static_cast<KeyType>(VK_DELETE)))
		{
			_selected = panel.visit;
			_worldMessage = nullptr;
			if (down(static_cast<KeyType>(VK_DELETE))) _visitCode.clear();
			else if (!_visitCode.empty()) _visitCode.pop_back();
		}
		for (int i=0; i<10; ++i)
			if (down(static_cast<KeyType>('0'+i)) || down(static_cast<KeyType>(VK_NUMPAD0+i)))
			{
				_selected = panel.visit;
				_worldMessage = nullptr;
				if (_visitCode.size() < InviteDigits) _visitCode += static_cast<char>('0'+i);
			}
	}

	const bool copy = control && down(KeyType::C) && !world.code().empty();
	if (!activate && !copy && !down(KeyType::Enter) && !down(KeyType::SpaceBar)) return;
	_worldMessage = nullptr;
	_pressed = -1;
	Protocol::WorldAction action;
	switch (copy ? Invite::Copy : panel.buttons[activate ? _hot : _selected].action)
	{
	case Invite::Copy:
		_worldMessage = CopyInvite(world.code()) ? L"초대 코드를 복사했어요." : L"코드를 복사할 수 없어요.";
		return;
	case Invite::Issue: action = Protocol::WORLD_OPEN; break;
	case Invite::Close: action = Protocol::WORLD_CLOSE; break;
	case Invite::Return: action = Protocol::WORLD_RETURN; break;
	case Invite::Visit:
		if (_visitCode.size() != InviteDigits)
		{
			_worldMessage = L"친구의 초대 코드 8자리를 입력하세요.";
			return;
		}
		action = Protocol::WORLD_JOIN;
		break;
	default: return Back();
	}
	if (!session->RequestWorld(action, action == Protocol::WORLD_JOIN ? _visitCode : std::string{}))
		_worldMessage = L"서버에 요청을 보내지 못했어요.";
}

void GameMenuUI::RenderWorld(HDC dc) const
{
	const auto session = GET(NetMgr)->GetSession();
	if (!session || !session->IsConnected() || !session->World().capacity())
	{
		Frame(dc, { 212,221,588,370 }, L"친구 초대");
		::SelectObject(dc, _bodyFont);
		Label(dc, { 215,263,585,311 }, L"서버 연결을 확인해 주세요.", Ink);
		::SelectObject(dc, _detailFont);
		Label(dc, { 215,311,585,346 }, L"Esc   메뉴로", Jade);
		return;
	}
	const auto& world = session->World();
	const WorldPanel panel(world);
	const bool visiting = world.visiting();
	const bool pending = session->WorldPending();
	Frame(dc, { 180,visiting ? 171 : 96,620,visiting ? 446 : 510 }, visiting ? L"친구 월드" : L"친구 초대");
	const int top = visiting ? 217 : 140;
	const RECT status{ 208,top,592,top+30 };
	::SelectObject(dc, _bodyFont);
	const auto name = visiting ? std::format(L"{}의 월드", PlayerArt::Name(world.host())) : L"내 월드";
	Label(dc, status, name.c_str(), Jade, DT_LEFT);
	Label(dc, status, std::format(L"{} / {}명", world.players(), world.capacity()).c_str(), Wood, DT_RIGHT);

	const wchar_t* message = pending ? L"잠시만 기다려 주세요." : _worldMessage;
	if (visiting)
	{
		::SelectObject(dc, _detailFont);
		Label(dc, { 208,254,592,290 }, L"친구가 나가면 내 월드로 돌아갑니다.", Wood);
	}
	else
	{
		auto digits = [&](const std::string& code, int y, bool active) {
			::SelectObject(dc, _titleFont);
			for (int i=0; i<InviteDigits; ++i)
			{
				const int x = VisitField.left + 30*i + (i<4 ? 0 : 8);
				const RECT r{ x,y,x+26,y+42 };
				const bool cursor = active && i == static_cast<int>(code.size());
				PaintPanel(dc, r, active ? Jade : Wood);
				PaintPanel(dc, r, cursor ? Gold : RGB(255,248,220), active ? 2 : 1);
				if (i < static_cast<int>(code.size()))
				{
					const wchar_t digit[]{ static_cast<wchar_t>(code[i]), 0 };
					Label(dc, r, digit, Ink);
				}
				else Fill(dc, x+8, y+28, 10, 2, cursor ? Ink : Amber);
			}
			::SelectObject(dc, _detailFont);
		};
		::SelectObject(dc, _detailFont);
		if (!world.code().empty())
		{
			digits(world.code(), 181, false);
			Label(dc, { 208,275,592,304 }, world.players() > 1 ?
				L"초대를 닫아도 함께 있는 친구는 계속 머물 수 있어요." :
				L"새 코드를 받으면 이전 코드는 만료돼요.", Wood);
		}
		else
		{
			Label(dc, { 208,176,592,209 }, L"같은 서버에 접속한 친구에게 코드를 알려 주세요.", Wood);
			Label(dc, { 208,266,592,298 }, L"현재 초대가 닫혀 있어요.", Jade);
		}
		Fill(dc, 208, 308, 384, 1, Amber);
		Label(dc, { 208,313,592,346 }, L"친구 월드 방문", Jade, DT_LEFT);
		if (panel.visit >= 0)
		{
			Label(dc, { 208,313,592,346 }, L"Ctrl + V  붙여넣기", Wood, DT_RIGHT);
			digits(_visitCode, VisitField.top, panel.visit == _selected);
			if (!message) message = _visitCode.size() == InviteDigits ?
				L"Enter  방문   ·   Backspace  수정   ·   Delete  지우기" :
				L"친구에게 받은 숫자 8자리를 입력하세요.";
		}
		else Label(dc, { 208,351,592,394 }, L"손님이 모두 떠나면 다른 월드에 갈 수 있어요.", Wood);
	}
	const int y = visiting ? 397 : 399;
	Label(dc, { 194,y,606,y+37 }, message ? message : L"", Jade);
	::SelectObject(dc, _bodyFont);
	for (int i=0; i<panel.count; ++i)
	{
		const auto& button = panel.buttons[i];
		DrawRow(dc, button.rect, button.label, !pending && _selected == i,
			_pressed == i && _hot == i, nullptr, nullptr);
	}
}
