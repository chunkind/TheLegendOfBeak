#pragma once

class Core
{
	SING(Core)

public:
	void Init(HWND hwnd, bool mapEdit);
	void Shutdown();
	void Update();
	void Render();
	void ToggleIntegerScale() { _integerScale = !_integerScale; }
	bool IsIntegerScale() const { return _integerScale; }

	int32 GetScreenWidth() const { return GWinSizeX; }
	int32 GetScreenHeight() const { return GWinSizeY; }

	HWND GetHwnd() { return _hwnd; }

private:
	HWND _hwnd = {};
	RECT _viewport = {};
	bool _integerScale = false;

	// Fixed-size game back buffer
	HDC hdcBack = {};
	HBITMAP _bmpBack = {};
};

