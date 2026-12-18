#include "pch.h"
#include "Core.h"
#include "TimeMgr.h"
#include "InputMgr.h"
#include "SceneMgr.h"
#include "GameScene.h"
#include "ResMgr.h"
#include "SoundMgr.h"
#include "NetMgr.h"
#include <objbase.h>

Core::Core()
{

}

Core::~Core()
{
	::DeleteDC(hdcBack);
	::DeleteObject(_bmpBack);
	::CoUninitialize();
}

void Core::Init(HWND hwnd)
{
#ifdef _DEBUG
	// Report after static managers have also been destroyed.
	_CrtSetDbgFlag(_CrtSetDbgFlag(_CRTDBG_REPORT_FLAG) | _CRTDBG_LEAK_CHECK_DF);
#endif
	::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);   // 시작 시 1회

	_hwnd = hwnd;
	HDC hdc = ::GetDC(hwnd);
	hdcBack = ::CreateCompatibleDC(hdc);
	_bmpBack = ::CreateCompatibleBitmap(hdc, GWinSizeX, GWinSizeY);
	::SelectObject(hdcBack, _bmpBack);
	::ReleaseDC(hwnd, hdc);

	GET(TimeMgr)->Init();
	GET(InputMgr)->Init(hwnd);
	GET(SceneMgr)->Init();
	GET(ResMgr)->Init(hwnd, VillageMap::ResourceRoot());

	//GET(SoundMgr)->Init(hwnd);

	//GET(SceneMgr)->ChangeScene(SceneType::VideoScene);
	GET(SceneMgr)->ChangeScene(SceneType::GameScene);

	//GET(NetMgr)->Init();
}

void Core::Shutdown()
{
	GET(NetMgr)->Clear();
	GET(SceneMgr)->Clear();
	GET(ResMgr)->Clear();
}

static RECT GetGameViewport(HWND hwnd)
{
	RECT client = {};
	if (::IsIconic(hwnd) || !::GetClientRect(hwnd, &client) || ::IsRectEmpty(&client))
		return {};

	// Fit the game inside the client area, rounding only the scaled dimension.
	int width = client.right;
	int height = client.bottom;
	if (width * GWinSizeY > height * GWinSizeX)
		width = ::MulDiv(height, GWinSizeX, GWinSizeY);
	else
		height = ::MulDiv(width, GWinSizeY, GWinSizeX);

	const int left = (client.right - width) / 2;
	const int top = (client.bottom - height) / 2;
	return { left, top, left + width, top + height };
}

void Core::Update()
{
	GET(TimeMgr)->Update();
	_viewport = GetGameViewport(_hwnd);
	GET(InputMgr)->Update(_viewport);
	GET(SceneMgr)->Update();
	//GET(NetMgr)->Update();
}

void Core::Render()
{
	if (::IsRectEmpty(&_viewport))
		return;

	::PatBlt(hdcBack, 0, 0, GWinSizeX, GWinSizeY, WHITENESS);
	GET(SceneMgr)->Render(hdcBack);

	SceneType currScene = GET(SceneMgr)->GetSceneType();

	// VideoScene에서만 그려주지말자
	if (currScene != SceneType::VideoScene)
	{
		GameScene* game = GET(SceneMgr)->GetGameScene();
		if (!game || game->IsDebuggerVisible())
		{
			const POINT mouse = GET(InputMgr)->GetMousePos();
			const wstring position = std::format(L"Mouse({0}, {1})", mouse.x, mouse.y);
			const wstring timing = std::format(L"FPS({0}), DT({1})", GET(TimeMgr)->GetFps(), DT);
			::TextOut(hdcBack, game ? 180 : 20, 10, position.c_str(), static_cast<int32>(position.size()));
			::TextOut(hdcBack, game ? 180 : 550, game ? 30 : 10, timing.c_str(), static_cast<int32>(timing.size()));
		}

		// The black window background fills the margins when the window is resized.
		HDC hdc = ::GetDC(_hwnd);
		::SetStretchBltMode(hdc, COLORONCOLOR);
		::StretchBlt(hdc, _viewport.left, _viewport.top,
			_viewport.right - _viewport.left, _viewport.bottom - _viewport.top,
			hdcBack, 0, 0, GWinSizeX, GWinSizeY, SRCCOPY);
		::ReleaseDC(_hwnd, hdc);
	}
}
