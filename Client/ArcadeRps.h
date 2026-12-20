#pragma once
#include "../Common/VillageMap.h"

class ArcadeRps
{
public:
	enum class Phase { Closed, Choose, Paying, Rolling, Result, Declined };
	enum class Hand { Scissors, Rock, Paper };

	static bool CanPlay(VillageMap::Id map, Vec2Int cell);
	static void RenderHint(HDC dc);
	bool IsOpen() const { return _phase != Phase::Closed; }
	void Open();
	void Close() { _phase = Phase::Closed; _paid = false; }
	void OnPlay(const Protocol::S_ArcadePlay& reply);
	int DisplayedMoney() const;
	void Update();
	void Render(HDC dc) const;

private:
	static constexpr int Goal = VillageMap::ArcadeGoal;
	bool Finished() const { return _wins == Goal || _losses == Goal; }
	bool ShortOfCash() const;
	void SubmitHand();
	void Roll();
	void NextRound();
	void Reveal();

	Phase _phase = Phase::Closed;
	Hand _player = Hand::Rock;
	Hand _cpu = Hand::Rock;
	uint64 _requestId = 0;
	uint32 _round = 0;
	Protocol::S_ArcadePlay _reply;
	bool _wonRound = false;
	bool _pending = false;
	bool _paid = false;
	int _wins = 0;
	int _losses = 0;
	ULONGLONG _since = 0;
};
