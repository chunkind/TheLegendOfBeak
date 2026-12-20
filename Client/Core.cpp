#include "pch.h"
#include "Core.h"
#include "TimeMgr.h"
#include "InputMgr.h"
#include "SceneMgr.h"
#include "GameScene.h"
#include "MyPlayer.h"
#include "ResMgr.h"
#include "SoundMgr.h"
#include "NetMgr.h"
#include <objbase.h>
#include <algorithm>

Core::Core()
{

}

Core::~Core()
{
	::DeleteDC(hdcBack);
	::DeleteObject(_bmpBack);
	::CoUninitialize();
}

void Core::Init(HWND hwnd, bool mapEdit)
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

	GET(SceneMgr)->ChangeScene(mapEdit ? SceneType::MapEditScene : SceneType::VideoScene);
}

void Core::Shutdown()
{
	GET(NetMgr)->Clear();
	GET(SceneMgr)->Clear();
	GET(ResMgr)->Clear();
}

static RECT GetGameViewport(HWND hwnd, bool integerScale)
{
	RECT client = {};
	if (::IsIconic(hwnd) || !::GetClientRect(hwnd, &client) || ::IsRectEmpty(&client))
		return {};

	int width = client.right;
	int height = client.bottom;
	const int scale = (std::min)(width / GWinSizeX, height / GWinSizeY);
	if (integerScale && scale >= 1)
	{
		width = GWinSizeX * scale;
		height = GWinSizeY * scale;
	}
	else if (width * GWinSizeY > height * GWinSizeX)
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
	auto* scenes = GET(SceneMgr);
	const auto scene = scenes->GetSceneType();
	const bool integerScale = _integerScale && scene == SceneType::GameScene;
	auto viewport = GetGameViewport(_hwnd, integerScale);
	GET(InputMgr)->Update(viewport);
	scenes->Update();

	// Both scene transitions and the settings menu can change scaling this frame.
	const bool renderIntegerScale = _integerScale && scenes->GetSceneType() == SceneType::GameScene;
	if (integerScale != renderIntegerScale)
		viewport = GetGameViewport(_hwnd, renderIntegerScale);

	if (::EqualRect(&_viewport, &viewport))
		return;
	_viewport = viewport;
	if (::IsRectEmpty(&_viewport))
		return;

	// Scene switches and F10 can expose margins even without a window resize.
	RECT client = {};
	::GetClientRect(_hwnd, &client);
	HDC dc = ::GetDC(_hwnd);
	::ExcludeClipRect(dc, viewport.left, viewport.top, viewport.right, viewport.bottom);
	::FillRect(dc, &client, reinterpret_cast<HBRUSH>(::GetStockObject(BLACK_BRUSH)));
	::ReleaseDC(_hwnd, dc);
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
		if (game && game->IsDebuggerVisible())
		{
			const auto drawDebugLine = [this](int y, const wstring& text)
			{
				::TextOut(hdcBack, 180, y, text.c_str(), static_cast<int32>(text.size()));
			};

			const POINT mouse = GET(InputMgr)->GetMousePos();
			drawDebugLine(10, std::format(L"Mouse({}, {})", mouse.x, mouse.y));
			drawDebugLine(30, std::format(L"FPS({}), DT({})", GET(TimeMgr)->GetFps(), DT));
			drawDebugLine(50, std::format(L"ObjectCount: {}", game->GetActorCount()));
			drawDebugLine(70, std::format(L"Map: {}", VillageMap::Map(game->GetMapId()).name));
			if (auto* player = GET(SceneMgr)->GetMyPlayer())
			{
				const auto cell = player->GetCellPos();
				drawDebugLine(90, std::format(L"Player Cell: ({}, {})", cell.x, cell.y));
			}
			if (const auto cell = game->GetMouseCell())
				drawDebugLine(110, std::format(L"Mouse Cell: ({}, {})", cell->x, cell->y));
			else
				drawDebugLine(110, L"Mouse Cell: -");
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
