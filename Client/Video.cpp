#include "pch.h"
#include "Video.h"
#include "Core.h"

namespace
{
	bool Mci(const wstring& command, wchar_t* reply = nullptr, UINT length = 0)
	{
		const MCIERROR error = ::mciSendStringW(command.c_str(), reply, length, nullptr);
		if (!error)
			return true;

		// The intro is optional. A missing codec should never block the main menu.
		wchar_t detail[256]{};
		::mciGetErrorStringW(error, detail, _countof(detail));
		::OutputDebugStringW(std::format(L"MCI {} ({}) {}\n", command, error, detail).c_str());
		return false;
	}
}

Video::~Video()
{
	Stop();
}

bool Video::Load(fs::path fullPath)
{
	Stop();
	_parent = GET(Core)->GetHwnd();
	_fullPath = fullPath;
	const auto alias = Utils::GetFileName(fullPath);
	if (!Mci(std::format(L"open \"{}\" type mpegvideo alias {}", fullPath.wstring(), alias)))
		return false;

	_alias = alias;
	_rc = {};
	_videoWnd = ::CreateWindowW(L"STATIC", nullptr, WS_CHILD | WS_VISIBLE | WS_DISABLED | SS_BLACKRECT,
		0, 0, 1, 1, _parent, nullptr, ::GetModuleHandleW(nullptr), nullptr);

	wchar_t source[64]{}, length[32]{};
	int x, y;
	if (!_videoWnd || !Mci(std::format(L"window {} handle {}", _alias, (UINT_PTR)_videoWnd)) ||
		!Mci(L"where " + _alias + L" source", source, _countof(source)) ||
		swscanf_s(source, L"%d %d %d %d", &x, &y, &_width, &_height) != 4 || _width <= 0 || _height <= 0 ||
		!Mci(L"set " + _alias + L" time format milliseconds") ||
		!Mci(L"status " + _alias + L" length", length, _countof(length)) || !FitWindow())
	{
		Stop();
		return false;
	}
	_lengthMs = wcstoul(length, nullptr, 10);
	_isEnd = false;
	return true;
}

bool Video::FitWindow()
{
	RECT client;
	if (!::GetClientRect(_parent, &client))
		return false;
	if (::IsRectEmpty(&client) || ::EqualRect(&client, &_rc))
		return true;

	const int cx = client.right, cy = client.bottom;
	// In a maximized or borderless game, fill the height without stretching the video.
	// Keep the whole frame when the user restores or narrows the window.
	const bool expanded = ::IsZoomed(_parent) || (::GetWindowLongPtrW(_parent, GWL_STYLE) & WS_POPUP);
	const bool fillHeight = expanded && cx * GWinSizeY >= cy * GWinSizeX;
	int h = cy, w = ::MulDiv(cy, _width, _height);
	if (!fillHeight && w > cx)
	{
		w = cx;
		h = ::MulDiv(cx, _height, _width);
	}
	if (w <= 0 || h <= 0)
		return true;

	// The parent clips the centered child, so MCI always receives a positive destination.
	if (!::MoveWindow(_videoWnd, (cx - w) / 2, (cy - h) / 2, w, h, TRUE))
		return false;

	_rc = client;
	return Mci(std::format(L"put {} destination at 0 0 {} {}", _alias, w, h));
}

void Video::Play()
{
	if (_isPlay || _isEnd)
		return;
	if (!Mci(L"play " + _alias))
	{
		Stop();
		return;
	}
	_isPlay = true;
	_deadline = ::GetTickCount64() + _lengthMs + 2000; // Escape a stalled decoder.
}

void Video::Stop()
{
	if (!_alias.empty())
	{
		Mci(L"close " + _alias);
		_alias.clear();
	}
	if (_videoWnd && ::IsChild(_parent, _videoWnd))
		::DestroyWindow(_videoWnd);
	_videoWnd = nullptr;
	_isPlay = false;
	_isEnd = true;
}

void Video::CheckEnd()
{
	if (!_isPlay)
		return;

	wchar_t mode[32]{};
	if (!FitWindow() || !Mci(L"status " + _alias + L" mode", mode, _countof(mode)) ||
		wcscmp(mode, L"stopped") == 0 || ::GetTickCount64() >= _deadline)
		Stop();
}
