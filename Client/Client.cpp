#include "pch.h"
#include "framework.h"
#include "Client.h"
#include "Core.h"
#include "MapEditScene.h"
#include "MenuScene.h"
#include "SceneMgr.h"
#include <shellapi.h>

#pragma comment(lib, "shell32.lib")

HINSTANCE hInst;
HWND g_hWnd;

ATOM                MyRegisterClass(HINSTANCE hInstance);
BOOL                InitInstance(HINSTANCE, int);
LRESULT CALLBACK    WndProc(HWND, UINT, WPARAM, LPARAM);

void OnDebugMode(bool isOn)
{
    if (isOn) {
        // 디버그용 콘솔 창 띄우기
        AllocConsole();
        FILE* fp;
        freopen_s(&fp, "CONOUT$", "w", stdout);
    }
}

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR    lpCmdLine,
    _In_ int       nCmdShow)
{
    // Keep the compositor from resampling pixel art at fractional desktop DPI.
    ::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    OnDebugMode(false); // 디버그용 콘솔
    
    // 1) 윈도우 창 정보 등록
    MyRegisterClass(hInstance);

    int count = 0;
    LPWSTR* args = ::CommandLineToArgvW(::GetCommandLineW(), &count);
    bool mapEdit = false, serverSet = false;
    bool valid = args && count >= 1;
    constexpr std::wstring_view serverOption = L"--server=";
    for (int i = 1; valid && i < count; ++i)
    {
        const std::wstring_view option(args[i]);
        if (!mapEdit && option == L"--mapedit")
            mapEdit = true;
        else if (!serverSet && option.starts_with(serverOption))
            valid = serverSet = GET(NetMgr)->SetServerAddress(args[i] + serverOption.size());
        else
            valid = false;
    }
    ::LocalFree(args);
    if (!valid)
    {
        ::MessageBoxW(nullptr,
            L"다른 PC의 서버에 접속하려면 IPv4 주소를 한 번만 입력하세요.\n"
            L"Client.exe --server=192.168.0.5\n\n"
            L"이 PC에서 실행하려면 인수를 생략하세요. 맵 편집기는 --mapedit으로 실행합니다.",
            L"실행 옵션을 확인하세요", MB_OK | MB_ICONERROR);
        return 1;
    }

    // Maximize normal game launches, keeping the editor and explicit hidden/minimized starts intact.
    if (!mapEdit && (nCmdShow == SW_SHOWNORMAL || nCmdShow == SW_SHOW || nCmdShow == SW_SHOWDEFAULT))
        nCmdShow = SW_SHOWMAXIMIZED;

    // 2) 윈도우 창 생성
    if (!InitInstance(hInstance, nCmdShow))
        return FALSE;

    try
    {
        VillageMap::ValidateClientAssets();
        GET(Core)->Init(g_hWnd, mapEdit);
    }
    catch (const std::exception& error)
    {
        ::MessageBoxA(g_hWnd, error.what(), "Map initialization failed", MB_OK | MB_ICONERROR);
        return 1;
    }

    MSG msg = {};
    uint64 prevTick = 0;

    // 3) 메인 루프
    // - 입력
    // - 로직
    // - 렌더링
    while (WM_QUIT != msg.message)
    {
        if (::PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
        {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
        }
        else
        {
            uint64 now = ::GetTickCount64();

            if (now - prevTick >= 10) {
                GET(Core)->Update();
                GET(Core)->Render();

                prevTick = now;
            }
        }
    }

    GET(Core)->Shutdown();
    google::protobuf::ShutdownProtobufLibrary();
    return (int)msg.wParam;
}

ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex;

    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = WndProc;
    wcex.cbClsExtra = 0;
    wcex.cbWndExtra = 0;
    wcex.hInstance = hInstance;
    wcex.hIcon = ::LoadIcon(hInstance, MAKEINTRESOURCE(IDI_Client));
    wcex.hCursor = ::LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground = reinterpret_cast<HBRUSH>(::GetStockObject(BLACK_BRUSH));
    wcex.lpszMenuName = nullptr;
    wcex.lpszClassName = L"key";
    wcex.hIconSm = ::LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_SMALL));

    return ::RegisterClassExW(&wcex);
}

BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
    hInst = hInstance;

    RECT windowRect = { 0, 0, GWinSizeX, GWinSizeY };
    ::AdjustWindowRectExForDpi(&windowRect, WS_OVERLAPPEDWINDOW, false, 0, ::GetDpiForSystem());

    g_hWnd = ::CreateWindowW(L"key", GAME_TITLE.c_str(), WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, 0, windowRect.right - windowRect.left, windowRect.bottom - windowRect.top, nullptr, nullptr, hInstance, nullptr);

    if (!g_hWnd)
    {
        return FALSE;
    }

    ::ShowWindow(g_hWnd, nCmdShow);
    ::UpdateWindow(g_hWnd);

    return TRUE;
}

static void ToggleFullscreen(HWND hWnd)
{
    static WINDOWPLACEMENT windowedPlacement = { sizeof(WINDOWPLACEMENT) };
    constexpr UINT frameFlags = SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE;
    const LONG_PTR style = ::GetWindowLongPtr(hWnd, GWL_STYLE);

    if (style & WS_POPUP)
    {
        ::SetWindowLongPtr(hWnd, GWL_STYLE, (style & ~WS_POPUP) | WS_OVERLAPPEDWINDOW);
        ::SetWindowPlacement(hWnd, &windowedPlacement);
        ::SetWindowPos(hWnd, nullptr, 0, 0, 0, 0, frameFlags | SWP_NOMOVE | SWP_NOSIZE);
        return;
    }

    MONITORINFO monitor = { sizeof(MONITORINFO) };
    if (!::GetMonitorInfo(::MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST), &monitor) ||
        !::GetWindowPlacement(hWnd, &windowedPlacement))
        return;

    // Save the maximized state before switching to a normal, borderless window.
    if (windowedPlacement.showCmd == SW_SHOWMAXIMIZED)
        ::ShowWindow(hWnd, SW_RESTORE);

    const RECT& bounds = monitor.rcMonitor;
    ::SetWindowLongPtr(hWnd, GWL_STYLE, (style & ~(WS_OVERLAPPEDWINDOW | WS_MAXIMIZE)) | WS_POPUP);
    ::SetWindowPos(hWnd, nullptr, bounds.left, bounds.top,
        bounds.right - bounds.left, bounds.bottom - bounds.top, frameFlags);
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_COMMAND:
    {
        int wmId = LOWORD(wParam);
        switch (wmId)
        {
        case IDM_EXIT:
            ::DestroyWindow(hWnd);
            break;
        default:
            return ::DefWindowProc(hWnd, message, wParam, lParam);
        }
    }
    break;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = ::BeginPaint(hWnd, &ps);
        ::EndPaint(hWnd, &ps);
    }
    break;
    case WM_SYSKEYDOWN:
        // Windows can deliver F10 as a system key. Leave Alt shortcuts intact.
        if (wParam != VK_F10 || (lParam & (1L << 29)))
            return ::DefWindowProc(hWnd, message, wParam, lParam);
        [[fallthrough]];
    case WM_KEYDOWN:
        if (wParam == VK_F10 && GET(SceneMgr)->GetSceneType() == SceneType::GameScene)
        {
            if ((lParam & (1L << 30)) == 0)
                GET(Core)->ToggleIntegerScale();
            return 0;
        }
        if (wParam != VK_F11)
            return ::DefWindowProc(hWnd, message, wParam, lParam);

        if ((lParam & (1L << 30)) == 0) // Ignore keyboard auto-repeat.
            ToggleFullscreen(hWnd);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT)
        {
            auto* menu = dynamic_cast<MenuScene*>(GET(SceneMgr)->GetCurrentScene());
            if (menu && menu->Pointer())
            {
                ::SetCursor(menu->Pointer());
                return TRUE;
            }
        }
        return ::DefWindowProc(hWnd, message, wParam, lParam);
    case WM_CLOSE:
        if (auto* editor = dynamic_cast<MapEditScene*>(GET(SceneMgr)->GetCurrentScene()))
        {
            if (editor->HasEdits() && ::MessageBoxW(hWnd, L"저장하지 않은 변경을 버리고 닫으시겠습니까?",
                L"맵 편집기", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
                return 0;
        }
        return ::DefWindowProc(hWnd, message, wParam, lParam);
    case WM_DESTROY:
        ::PostQuitMessage(0);
        break;
    default:
        return ::DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}
