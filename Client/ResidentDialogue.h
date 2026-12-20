#pragma once

class TownResident;

class ResidentDialogue
{
public:
	bool HasSpeaker() const { return _speaker != nullptr; }
	bool IsTalking() const { return HasSpeaker() && !_pending; }
	TownResident* Speaker() const { return _speaker; }
	void Start(TownResident& speaker);
	void OnReply(const Protocol::S_ResidentTalk& reply);
	void Close();
	void Update();
	void Render(HDC dc, TownResident* nearby, bool shop) const;

private:
	void Notice(const wchar_t* text);

	TownResident* _speaker = nullptr; // Cleared by GameScene before actor removal.
	bool _pending = false;
	int _page = 0;
	const wchar_t* _notice = nullptr;
	uint64 _deadline = 0;
};
