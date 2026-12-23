#pragma once
#include "GameObject.h"
#include "../../Common/PlayerStats.h"
#include "../../Common/Skills.h"
#include "CharacterStore.h"

class Player : public GameObject
{
public:
	Player();
	virtual ~Player();

public:
	uint32 GetExperience() const { return _experience; }
	uint32 GetLevel() const { return PlayerStats::LevelFromExperience(_experience); }
	uint32 GetLevelExperience() const { return PlayerStats::LevelExperience(_experience); }
	int32 GetMaxMp() const { return PlayerStats::AtLevel(GetLevel()).maxMp; }
	void TakeDamage(int32 damage);
	uint32 Revive(); // Returns the experience lost on this death.
	void RecoverAtBed(int32 amount);
	struct Location
	{
		uint32 mapId = 0;
		Vec2Int cell{};
		Dir facing = DIR_UP;
	};
	const Location& LastLocation() const { return _location; }
	void RecordPosition();
	bool FlushPosition(bool force);
	bool LoadProgress(const std::string& profileId);
	bool IsVisiting() const { return _visiting; }
	void SetVisiting(bool visiting) { _visiting = visiting; }
	bool SaveUnavailable() const { return !_temporary && (!_writer || _saveFailed); }
	void SendSkillState() const;
	void TryUpgradeSkill(Skills::Id id);
	bool TryCastSkill(Skills::Id id);
	int32 SkillPower(Skills::Id id) const { return Skills::Power(id, _ranks[id]); }
	bool IsDodging() const { return ::GetTickCount64() < _dodgeUntil; }
	Protocol::S_MonsterReward GrantMonsterReward();
	bool TryEquip(const Protocol::C_Equip& request);
	Protocol::S_ArcadePlay PlayArcade(const Protocol::C_ArcadePlay& request);
	void LeaveArcade() { _arcade.set_success(false); }
	bool TryBuy(Protocol::ITEM_TYPE itemType);
	int32 TrySellFish(Protocol::ITEM_TYPE itemType);
	Protocol::FishPhase TryUseBait(Protocol::ITEM_TYPE bait);
	Protocol::FishPhase TryCatch(Protocol::ITEM_TYPE itemType, int lengthCm);
	bool HasRod() const;
	void SendFishInventory() const;
	Protocol::AquariumResult TryAquarium(const Protocol::C_Aquarium& request, uint64 day);
	const auto& GetAquarium() const { return _aquarium; }
	bool TryUseItem(uint32 slotIndex, Protocol::ITEM_TYPE& outItemType);
	const auto& GetInventory() const { return _inventory; }
	const auto& GetFishRecords() const { return _fishRecords; }

	GameSessionRef session;

private:
	friend struct UnityBridge;
	bool _temporary = false;
	void SaveProgress();
	using Inventory = google::protobuf::RepeatedPtrField<Protocol::InventoryItem>;
	int BagSlot(Protocol::ITEM_TYPE type) const;
	Protocol::InventoryItem* AddItem(Protocol::ITEM_TYPE type, uint32 amount = 1, uint32 limit = UINT32_MAX);
	void RemoveOne(int slot, bool mature = false);
	bool CommitInventory(Inventory& previous, int32 moneyDelta = 0);
	Protocol::FishRecord& FishRecordFor(Protocol::ITEM_TYPE species);
	std::unique_ptr<CharacterStore::Writer> _writer;
	bool _saveFailed = false;
	Location _location; // Standing cell in the personal world.
	bool _visiting = false;
	uint64 _positionDue = 0;
	uint64 _positionLimit = 0;

	void RecoverHp(int32 amount);
	void RecoverMp(int32 amount);
	void RefreshEquipmentStats();
	int32 SkillPoints() const;
	uint32 _experience = 0;
	int32 _mp = PlayerStats::Base.maxMp;
	int32 _ranks[Skills::Count] = {};
	uint64 _skillReady[Skills::Count] = {};
	uint64 _dodgeUntil = 0;

	// Keep the last accepted throw across retries. Leaving invalidates play but preserves the ID.
	Protocol::S_ArcadePlay _arcade;
	Protocol::ArcadeHand _lastHand = Protocol::ARCADE_NONE;

	Inventory _inventory;
	google::protobuf::RepeatedPtrField<Protocol::FishRecord> _fishRecords;
	Protocol::AquariumState _aquarium;

	// Next time (ms, GetTickCount64) each item type can be used again.
	unordered_map<int32, uint64> _useItemReadyTick;
};

