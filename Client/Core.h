#pragma once

class Core
{
	SING(Core)

public:
	void Init(HWND hwnd);
	void Shutdown();
	void Update();
	void Render();

	int32 GetScreenWidth() const { return GWinSizeX; }
	int32 GetScreenHeight() const { return GWinSizeY; }

	HWND GetHwnd() { return _hwnd; }

private:
	HWND _hwnd = {};
	RECT _viewport = {};

	// Fixed-size game back buffer
	HDC hdcBack = {};
	HBITMAP _bmpBack = {};
};

