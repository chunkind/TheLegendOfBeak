#include "pch.h"
#include "InputMgr.h"

InputMgr::InputMgr()
{

}

InputMgr::~InputMgr()
{

}

void InputMgr::Init(HWND hwnd)
{
	_hwnd = hwnd;
	_states.resize(KEY_TYPE_COUNT, KeyState::None);
}

void InputMgr::Update(const RECT& viewport)
{
	POINT cursor = {};
	_mouseInViewport = ::GetCursorPos(&cursor) && ::ScreenToClient(_hwnd, &cursor)
		&& ::PtInRect(&viewport, cursor);
	if (_mouseInViewport)
	{
		// Keep the last valid point outside the game so panel drags don't jump.
		_mousePos.x = (cursor.x - viewport.left) * GWinSizeX / (viewport.right - viewport.left);
		_mousePos.y = (cursor.y - viewport.top) * GWinSizeY / (viewport.bottom - viewport.top);
	}

	BYTE asciiKeys[KEY_TYPE_COUNT] = {};
	if (::GetKeyboardState(asciiKeys) == false)
		return;

	for (uint32 key = 0; key < KEY_TYPE_COUNT; key++)
	{
		KeyState& state = _states[key];
		const bool wasDown = state == KeyState::Press || state == KeyState::Down;
		if (!(asciiKeys[key] & 0x80))
		{
			state = wasDown ? KeyState::Up : KeyState::None;
			continue;
		}

		// Ignore presses that began in a margin until their physical release.
		if (state == KeyState::Blocked)
			continue;

		if ((key == VK_LBUTTON || key == VK_RBUTTON) && !wasDown && !_mouseInViewport)
			state = KeyState::Blocked;
		else
			state = wasDown ? KeyState::Press : KeyState::Down;
	}
}
