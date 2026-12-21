#pragma once
#include <array>

class TownResident;

class ResidentDialogue
{
public:
	bool HasSpeaker() const { return _speaker != nullptr; }
	bool IsTalking() const { return HasSpeaker() && !_pending; }
	TownResident* Speaker() const { return _speaker; }
	void Start(TownResident& speaker, uint32 mapId, bool storm);
	void OnReply(const Protocol::S_ResidentTalk& reply);
	void Close();
	void Update();
	void Render(HDC dc, TownResident* nearby, bool shop) const;

private:
	void Notice(const wchar_t* text);

	TownResident* _speaker = nullptr; // Cleared by GameScene before actor removal.
	bool _pending = false;
	std::array<const wchar_t*, 2> _pages{};
	size_t _page = 0;
	const wchar_t* _notice = nullptr;
	uint64 _deadline = 0;
};
