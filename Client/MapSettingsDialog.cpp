#include "pch.h"
#include "MapSettingsDialog.h"
#include <commctrl.h>

#pragma comment(lib, "comctl32.lib")

namespace
{
	enum
	{
		MapName = 3101, MonsterCount, Merchant, MerchantX, MerchantY,
		StartHere, StartX, StartY, Feedback, SpinnerOffset = 100
	};

	// A standard empty DLGTEMPLATE followed by its variable-length fields.
	// Child positions use dialog units so the chosen font determines the scale.
	struct alignas(DWORD) SettingsTemplate
	{
		DLGTEMPLATE dialog = { WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_CENTER | DS_SETFONT,
			0, 0, 0, 0, 254, 216 };
		WORD menu = 0, windowClass = 0, title = 0;
		WORD pointSize = 10;
		wchar_t font[14] = L"Malgun Gothic";
	};

	void EnableCoordinates(HWND dialog, int check)
	{
		const bool enabled = ::IsDlgButtonChecked(dialog, check) == BST_CHECKED;
		for (int id : { check + 1, check + 2 })
		{
			::EnableWindow(::GetDlgItem(dialog, id), enabled);
			::EnableWindow(::GetDlgItem(dialog, id + SpinnerOffset), enabled);
		}
	}

	void BuildControls(HWND dialog, VillageMap::Id id)
	{
		const auto& map = VillageMap::Map(id);
		const auto& world = VillageMap::Data();
		const bool start = world.startMap == id;
		::SetWindowTextW(dialog, std::format(L"맵 설정   #{}", id).c_str());
		const auto font = ::SendMessageW(dialog, WM_GETFONT, 0, 0);

		auto add = [&](LPCWSTR type, int code, LPCWSTR text, int x, int y, int w, int h,
			DWORD style, DWORD extended = 0)
		{
			RECT bounds = { x, y, x + w, y + h };
			::MapDialogRect(dialog, &bounds);
			HWND child = ::CreateWindowExW(extended, type, text, WS_CHILD | WS_VISIBLE | style,
				bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
				dialog, reinterpret_cast<HMENU>(static_cast<INT_PTR>(code)), ::GetModuleHandleW(nullptr), nullptr);
			::SendMessageW(child, WM_SETFONT, font, FALSE);
			return child;
		};
		auto number = [&](int code, int x, int y, int value, int upper)
		{
			auto edit = add(L"EDIT", code, L"", x, y, 57, 17, WS_TABSTOP | ES_NUMBER | ES_CENTER, WS_EX_CLIENTEDGE);
			auto spin = add(UPDOWN_CLASSW, code + SpinnerOffset, L"", x, y, 12, 17,
				UDS_ALIGNRIGHT | UDS_SETBUDDYINT | UDS_ARROWKEYS | UDS_NOTHOUSANDS);
			::SendMessageW(spin, UDM_SETBUDDY, reinterpret_cast<WPARAM>(edit), 0);
			::SendMessageW(spin, UDM_SETRANGE32, 0, upper);
			::SendMessageW(spin, UDM_SETPOS32, 0, value);
			::SetDlgItemInt(dialog, code, value, FALSE);
		};
		auto coordinates = [&](int check, LPCWSTR label, int y, bool enabled, int xCell, int yCell)
		{
			add(L"BUTTON", check, label, 12, y, 77, 17, WS_TABSTOP | BS_AUTOCHECKBOX);
			::CheckDlgButton(dialog, check, enabled ? BST_CHECKED : BST_UNCHECKED);
			add(L"STATIC", -1, L"X", 90, y + 2, 10, 13, SS_LEFT);
			number(check + 1, 101, y, xCell, VillageMap::Columns(id) - 1);
			add(L"STATIC", -1, L"Y", 174, y + 2, 10, 13, SS_LEFT);
			number(check + 2, 185, y, yCell, VillageMap::Rows(id) - 1 - (check == Merchant ? VillageMap::MerchantOffset(id) : 0));
			EnableCoordinates(dialog, check);
		};

		add(L"STATIC", -1, L"맵 이름", 12, 12, 55, 14, SS_LEFT);
		auto name = add(L"EDIT", MapName, map.name.c_str(), 70, 9, 172, 17,
			WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE);
		add(L"STATIC", -1, L"몬스터 수", 12, 34, 55, 14, SS_LEFT);
		number(MonsterCount, 70, 31, map.monsters, 100);
		add(L"STATIC", -1, L"0 ~ 100마리", 136, 34, 105, 14, SS_LEFT);

		for (int y : { 54, 105, 148 })
			add(L"STATIC", -1, L"", 12, y, 230, 1, SS_ETCHEDHORZ);
		const bool merchant = map.merchantX >= 0;
		coordinates(Merchant, L"상인 배치", 61, merchant,
			merchant ? map.merchantX : 0, merchant ? map.merchantY : 0);
		coordinates(StartHere, L"여기서 시작", 83, start, world.spawnX, world.spawnY);
		if (start)
			::EnableWindow(::GetDlgItem(dialog, StartHere), FALSE);

		add(L"STATIC", -1, L"배경", 12, 112, 55, 14, SS_LEFT);
		add(L"STATIC", -1, map.background.c_str(), 70, 112, 172, 14, SS_NOPREFIX | SS_PATHELLIPSIS);
		add(L"STATIC", -1, L"충돌", 12, 129, 55, 14, SS_LEFT);
		add(L"STATIC", -1, map.collision.c_str(), 70, 129, 172, 14, SS_NOPREFIX | SS_PATHELLIPSIS);
		add(L"STATIC", Feedback, id == VillageMap::EunhaMarketId
			? L"점주에서 세 칸 아래, 계산대 앞 가로 세 칸을 비워 두세요."
			: L"좌표는 0부터 시작합니다. 상인 아래 한 칸은 비워 두세요.",
			12, 155, 230, 28, SS_NOPREFIX);
		add(L"BUTTON", IDOK, L"저장", 110, 187, 63, 20, WS_TABSTOP | BS_DEFPUSHBUTTON);
		add(L"BUTTON", IDCANCEL, L"취소", 179, 187, 63, 20, WS_TABSTOP | BS_PUSHBUTTON);
		::SetFocus(name);
		::SendMessageW(name, EM_SETSEL, 0, -1);
	}

	void Save(HWND dialog)
	{
		const auto id = static_cast<VillageMap::Id>(::GetWindowLongPtrW(dialog, DWLP_USER));
		auto error = [&](const wchar_t* message)
		{
			::SetWindowLongPtrW(dialog, GWLP_USERDATA, TRUE);
			::SetDlgItemTextW(dialog, Feedback, message);
		};
		auto read = [&](int code)
		{
			std::wstring value(::GetWindowTextLengthW(::GetDlgItem(dialog, code)) + 1, 0);
			value.resize(::GetDlgItemTextW(dialog, code, value.data(), static_cast<int>(value.size())));
			return value;
		};
		auto number = [&](int code)
		{
			const auto text = read(code);
			if (text.empty() || text.size() > 3 || text.find_first_not_of(L"0123456789") != std::wstring::npos)
				return -1;
			return std::stoi(text);
		};

		auto name = read(MapName);
		name.erase(0, name.find_first_not_of(L" \t"));
		if (name.empty())
			return error(L"맵 이름을 입력하세요.");
		name.erase(name.find_last_not_of(L" \t") + 1);
		const int monsters = number(MonsterCount);
		if (monsters < 0 || monsters > 100)
			return error(L"몬스터 수는 0부터 100까지 입력하세요.");

		const bool merchant = ::IsDlgButtonChecked(dialog, Merchant) == BST_CHECKED;
		const int mx = merchant ? number(MerchantX) : -1;
		const int my = merchant ? number(MerchantY) : -1;
		if (merchant && !VillageMap::ValidMerchant(id, mx, my))
			return error(L"상인과 상점 이용 칸이 모두 맵 안에 있어야 합니다.");

		const bool start = ::IsDlgButtonChecked(dialog, StartHere) == BST_CHECKED;
		const int sx = number(StartX), sy = number(StartY);
		if (start && (sx < 0 || sx >= VillageMap::Columns(id) || sy < 0 || sy >= VillageMap::Rows(id)))
			return error(L"시작 위치를 맵 안에 지정하세요.");

		try
		{
			VillageMap::SaveSettings(id, name, monsters, mx, my, start, sx, sy);
			::EndDialog(dialog, IDOK);
		}
		catch (const std::exception& e)
		{
			const std::string_view reason(e.what());
			if (reason.starts_with("Spawn blocked"))
				return error(L"시작 위치를 상인이나 장애물이 없는 칸으로 옮기세요.");
			if (reason.starts_with("Arcade "))
				return error(L"기철과 오락실 주인 앞은 대화할 수 있도록 비워 두세요.");
			if (reason.starts_with("Merchant event") || reason == "Invalid merchant location")
				return error(id == VillageMap::EunhaMarketId
					? L"점주에서 세 칸 아래, 계산대 앞 가로 세 칸이 모두 통행 가능해야 합니다."
					: L"상인 자리와 그 아래쪽에 통행 가능한 두 칸이 필요합니다.");
			if (reason.starts_with("Portal "))
				return error(L"포탈의 출발 칸과 도착 칸에는 상인을 놓을 수 없습니다.");
			if (reason.starts_with("Not enough monster"))
				return error(L"몬스터를 배치할 빈 칸이 부족합니다. 수를 줄이세요.");
			if (reason.starts_with("Maps.txt changed"))
				return error(L"다른 곳에서 맵 목록을 바꿨습니다. 편집기를 다시 실행하세요.");
			if (reason == "Invalid map name")
				return error(L"맵 이름을 확인하세요. 줄바꿈이나 제어 문자는 사용할 수 없습니다.");
			error(L"저장할 수 없습니다. Maps.txt 파일과 쓰기 권한을 확인하세요.");
		}
	}

	INT_PTR CALLBACK HandleDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
	{
		switch (message)
		{
		case WM_INITDIALOG:
			::SetWindowLongPtrW(dialog, DWLP_USER, lParam);
			BuildControls(dialog, static_cast<VillageMap::Id>(lParam));
			return FALSE; // BuildControls selected the name field.
		case WM_CLOSE:
			::EndDialog(dialog, IDCANCEL);
			return TRUE;
		case WM_CTLCOLORSTATIC:
			if (::GetDlgCtrlID(reinterpret_cast<HWND>(lParam)) == Feedback && ::GetWindowLongPtrW(dialog, GWLP_USERDATA))
			{
				HDC dc = reinterpret_cast<HDC>(wParam);
				::SetTextColor(dc, RGB(172, 40, 25));
				::SetBkColor(dc, ::GetSysColor(COLOR_3DFACE));
				return reinterpret_cast<INT_PTR>(::GetSysColorBrush(COLOR_3DFACE));
			}
			break;
		case WM_COMMAND:
			switch (LOWORD(wParam))
			{
			case Merchant:
			case StartHere:
				EnableCoordinates(dialog, LOWORD(wParam));
				return TRUE;
			case IDOK:
				Save(dialog);
				return TRUE;
			case IDCANCEL:
				::EndDialog(dialog, IDCANCEL);
				return TRUE;
			}
		}
		return FALSE;
	}
}

bool MapSettingsDialog::Show(HWND owner, VillageMap::Id id)
{
	const INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_UPDOWN_CLASS };
	::InitCommonControlsEx(&controls);
	SettingsTemplate layout;
	const auto result = ::DialogBoxIndirectParamW(::GetModuleHandleW(nullptr), &layout.dialog,
		owner, HandleDialog, static_cast<LPARAM>(id));
	if (result == -1)
		throw std::runtime_error("Cannot open map settings");
	return result == IDOK;
}
