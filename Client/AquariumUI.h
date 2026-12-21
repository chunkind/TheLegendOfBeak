#pragma once

class AquariumUI
{
public:
	AquariumUI();
	~AquariumUI();
	AquariumUI(const AquariumUI&) = delete;
	AquariumUI& operator=(const AquariumUI&) = delete;

	bool IsOpen() const { return _open; }
	void Open();
	void Close() { _open = false; }
	void Reset();
	void Update();
	void Render(HDC dc) const;
	void Receive(const Protocol::S_Aquarium& packet);

	const Protocol::AquariumState& Tank() const { return _tank; }
	uint64 FedAt() const { return _fedAt; }

private:
	enum class Page { Tank, Choose, Take };
	void Show(Page page);
	void Send(Protocol::AquariumAction action, Protocol::ITEM_TYPE item = Protocol::ITEM_TYPE_NONE);
	const Protocol::AquariumFish* At(int slot) const;
	bool FedToday() const;

	Protocol::AquariumState _tank;
	bool _open = false;
	bool _ready = false;
	bool _readOnly = true;
	bool _pending = false;
	uint64 _fedAt = 0;
	uint64 _noticeUntil = 0;
	const wchar_t* _notice = nullptr;
	Page _page = Page::Tank;
	int _slot = 0;
	int _species = 0;
	int _hot = -1;
	int _pressed = -1;
	HDC _shade = nullptr;
	HBITMAP _pixel = nullptr;
	HFONT _title = nullptr;
	HFONT _body = nullptr;
	HFONT _detail = nullptr;
};
