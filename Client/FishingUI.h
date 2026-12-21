#pragma once

class MyPlayer;

// A line belongs to its player, so it disappears with the remote actor.
class FishingUI
{
public:
	bool Active() const { return _line.phase() == Protocol::FISH_WAIT || _line.phase() == Protocol::FISH_BITE; }
	// Include the short wait for server confirmation after casting or reeling.
	bool CastInProgress() const { return Active() || _pendingUntil > ::GetTickCount64(); }
	void Receive(const Protocol::S_Fish& state, const MyPlayer* owner);
	Protocol::ITEM_TYPE LastCatch() const { return _lastCatch; }
	bool Update(MyPlayer& player);
	bool ChoosingBait() const { return _choosing; }
	void RenderTackle(HDC dc, const MyPlayer& player, bool storm, bool rain) const;
	void Render(HDC dc, Vec2 position, bool local) const;
	void RenderHint(HDC dc, MyPlayer& player) const;

	const Protocol::S_Fish& State() const { return _line; }
	uint64 CastAge(uint64 now) const { return now >= _castAt ? now - _castAt : 0; }

private:
	bool Rising(uint64 now) const;
	void UpdateTackle(MyPlayer& player);
	bool _choosing = false;
	int _bait = 0;
	int _pressed = -1;
	Protocol::S_Fish _line;
	Protocol::ITEM_TYPE _lastCatch = Protocol::ITEM_TYPE_NONE;
	const wchar_t* _milestone = nullptr;
	uint64 _castAt = 0;
	uint64 _received = 0;
	uint64 _pendingUntil = 0;
};
