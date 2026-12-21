#pragma once
#include "Player.h"
#include "../Common/PlayerStats.h"
#include "../Common/Skills.h"

class MyPlayer : public Player
{
	using Super = Player;
public:
	explicit MyPlayer(Protocol::PlayerCharacter character);
	virtual ~MyPlayer() override;

	virtual void BeginPlay() override;
	virtual void Tick() override;
	bool CanUseQuickSlots() const
	{
		return !_waitingForTransfer && !info.resting() && info.hp() > 0 &&
			(info.state() == IDLE || info.state() == MOVE || info.state() == SKILL);
	}
	int SkillRank(Skills::Id id) const { return _skillRanks[id]; }
	int SkillPoints() const { return _skillPoints; }
	int CooldownMs(Skills::Id id) const;
	void SyncSkills(const Protocol::S_SkillState& state);
	void QueueSkill(Skills::Id id);
	bool CanUpgrade(Skills::Id id) const;
	void UpgradeSkill(Skills::Id id);
	void ApplyServerPosition(Vec2Int pos);
	void RecoverMp(int32 amount);
	uint32 GetExperience() const { return _experience; }
	uint32 GetLevel() const { return PlayerStats::LevelFromExperience(_experience); }
	uint32 GetLevelExperience() const { return PlayerStats::LevelExperience(_experience); }
	void SetExperience(uint32 value)
	{
		const auto previousLevel = GetLevel();
		_experience = value;
		if (GetLevel() > previousLevel)
			ApplyLevelStats(GetLevel());
	}

	using Inventory = google::protobuf::RepeatedPtrField<Protocol::InventoryItem>;
	const Inventory& GetInventory() const { return _inventory; }
	void SetInventory(const Inventory& items) { _inventory = items; }

	using Journal = google::protobuf::RepeatedPtrField<Protocol::FishRecord>;
	void SetJournal(const Journal& entries) { _journal = entries; }
	const Protocol::FishRecord* FindFish(Protocol::ITEM_TYPE type) const
	{
		for (const auto& entry : _journal)
			if (entry.item() == type && entry.count()) return &entry;
		return nullptr;
	}

private:
	void TickInput();
	void RequestSkill(Skills::Id id, bool upgrade);
	virtual bool TryMove() override;

	virtual void TickIdle() override;
	virtual void TickSkill() override;
	virtual void TickEvent() override;
	virtual void TickDead() override;

private:
	uint32 _experience = 0;
	Inventory _inventory;
	Journal _journal;
	bool _keyPressed = false;
	bool _queuedTalk = false;
	Skills::Id _queuedSkill = Skills::None;
	int _skillRanks[Skills::Count]{};
	int _skillPoints = 0;
	ULONGLONG _skillReady[Skills::Count]{};
	bool _waitingForTransfer = false;
	bool _stopAtLanding = false;

	// A punch was started and the hit has not been sent yet. It is sent on the impact frame.
	bool _punchPending = false;
};
