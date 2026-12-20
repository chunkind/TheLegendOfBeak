#pragma once
#include "Res.h"

class Video : public Res
{
public:
	~Video() override;

	bool Load(fs::path fullPath);
	void Play();
	void Stop();
	void CheckEnd();

	bool IsPlay() const { return _isPlay; }
	bool IsEnd() const { return _isEnd; }
	wstring getFullPath() const { return _fullPath.wstring(); }
	wstring GetAlias() const { return _alias; }

private:
	void LoadFile(const wstring& path) override {}
	void SaveFile(const wstring& path) override {}
	bool FitWindow();

	fs::path _fullPath;
	wstring _alias;
	HWND _videoWnd = nullptr;
	HWND _parent = nullptr;
	RECT _rc{};
	int _width = 0, _height = 0;
	DWORD _lengthMs = 0;
	ULONGLONG _deadline = 0;
	bool _isEnd = true;
	bool _isPlay = false;
};
