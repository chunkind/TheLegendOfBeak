#include "pch.h"
#include "Player.h"
#include "GameSession.h"
#include "../../Common/VillageMap.h"
#include "../../Common/Equipment.h"
#include "../../Common/Fishing.h"
#include <algorithm>

Player::Player()
{
	for (int i = 0; i < Skills::Count; ++i)
		_ranks[i] = Skills::InitialRank(static_cast<Skills::Id>(i));
}

Player::~Player()
{
	if (_saveFailed || _positionDue) SaveProgress();
}

namespace
{
	// 상점 판매 가격 (서버가 기준). 0 이하면 판매하지 않는 아이템
	int32 GetItemPrice(Protocol::ITEM_TYPE itemType)
	{
		switch (itemType)
		{
		case Protocol::ITEM_TYPE_HP_POTION:	return 50;
		case Protocol::ITEM_TYPE_MP_POTION:	return 50;
		default: return Fishing::IsSupply(itemType) ? Fishing::Price(itemType) : 0;
		}
	}

	// Items that can be used with right click.
	bool IsUsableItem(Protocol::ITEM_TYPE itemType)
	{
		return itemType == Protocol::ITEM_TYPE_HP_POTION
			|| itemType == Protocol::ITEM_TYPE_MP_POTION;
	}

	// Cooldown per item type in ms. Keep in sync with Inven.cpp on the client.
	constexpr uint64 USE_ITEM_COOLDOWN_MS = 1000;
}

void Player::TakeDamage(int32 damage)
{
	if (damage <= 0 || info.hp() <= 0) return;
	info.set_hp((std::max)(0, info.hp() - damage));
	SaveProgress();
}

uint32 Player::Revive()
{
	if (info.hp() != 0) return 0;

	// Lose 10% of progress in this level, rounding down. The HP-zero save
	// still has the old XP. Commit the deduction and revival together so
	// reconnecting can only complete a pending death once.
	const uint32 lost = GetLevelExperience() / 10;
	_experience -= lost;
	info.set_resting(false);
	info.set_hp(info.maxhp());
	_dodgeUntil = 0;
	SaveProgress(); // Record the standing cell before the bed pose replaces it.
	return lost;
}

void Player::RecoverAtBed(int32 amount)
{
	if (amount <= 0 || info.hp() <= 0 || (info.hp() == info.maxhp() && _mp == GetMaxMp()))
		return;
	RecoverHp(amount);
	RecoverMp(amount);
	SaveProgress();
}

void Player::RecoverHp(int32 amount)
{
	if (info.hp() > 0 && amount > 0)
		info.set_hp(info.hp() + (std::min)(amount, info.maxhp() - info.hp()));
}

void Player::RecoverMp(int32 amount)
{
	if (info.hp() > 0 && amount > 0)
		_mp += (std::min)(amount, GetMaxMp() - _mp);
}

int32 Player::SkillPoints() const
{
	int32 available = static_cast<int32>(GetLevel()) - 1;
	for (int i = 0; i < Skills::Count; ++i)
		available -= _ranks[i] - Skills::InitialRank(static_cast<Skills::Id>(i));
	return available;
}

void Player::SendSkillState() const
{
	Protocol::S_SkillState state;
	const uint64 now = ::GetTickCount64();
	state.set_mp(_mp);
	state.set_points(SkillPoints());
	state.set_save_unavailable(SaveUnavailable());
	for (int i = 0; i < Skills::Count; ++i)
	{
		state.add_ranks(_ranks[i]);
		state.add_remaining_ms(_skillReady[i] > now ? static_cast<uint32>(_skillReady[i] - now) : 0);
	}
	session->Send(ServerPacketHandler::MakeSendBuffer(state, S_SkillState));
}

void Player::TryUpgradeSkill(Skills::Id id)
{
	if (_ranks[id] < Skills::MaxRank(id) && SkillPoints() > 0)
	{
		++_ranks[id];
		SaveProgress();
	}
}

bool Player::TryCastSkill(Skills::Id id)
{
	const uint64 now = ::GetTickCount64();
	if (!_ranks[id] || !Skills::Compatible(id, info.weapon()) || _mp < Skills::Mana(id) ||
		now < _skillReady[id] || (id == Skills::Heal && info.hp() >= info.maxhp()))
		return false;

	_mp -= Skills::Mana(id);
	_skillReady[id] = now + Skills::CooldownMs(id);
	if (id == Skills::Dodge)
		_dodgeUntil = now + SkillPower(id);
	else if (id == Skills::Heal)
		RecoverHp(SkillPower(id));
	SaveProgress();
	return true;
}

Protocol::S_MonsterReward Player::GrantMonsterReward()
{
	constexpr uint32 experiencePerKill = 10;
	constexpr int32 moneyPerKill = 50;
	const auto previousLevel = GetLevel();
	_experience += (std::min)(experiencePerKill, UINT32_MAX - _experience);
	if (GetLevel() > previousLevel)
	{
		const auto stats = PlayerStats::AtLevel(GetLevel());
		const int32 increase = stats.maxHp - info.maxhp();
		info.set_maxhp(stats.maxHp);
		RecoverMp(stats.maxMp - PlayerStats::AtLevel(previousLevel).maxMp);
		RefreshEquipmentStats();
		if (info.hp() > 0)
			info.set_hp(info.hp() + increase);
	}
	info.set_money(info.money() + (std::min)(moneyPerKill, INT32_MAX - info.money()));

	SaveProgress();
	Protocol::S_MonsterReward reward;
	reward.set_player_id(info.objectid());
	reward.set_experience(_experience);
	reward.set_money(info.money());
	return reward;
}

void Player::RefreshEquipmentStats()
{
	info.set_attack(PlayerStats::AtLevel(GetLevel()).attack + Equipment::Bonus(info.weapon()));
	info.set_defence(Equipment::Bonus(info.top()) + Equipment::Bonus(info.bottom()));
}

bool Player::TryEquip(const Protocol::C_Equip& request)
{
	if (info.hp() <= 0 || info.resting())
		return false;

	if (request.has_weapon())
	{
		const auto item = request.weapon();
		if (item == info.weapon() || (item != Protocol::GEAR_NONE && !Equipment::IsWeapon(item)))
			return false;
		info.set_weapon(item);
	}
	else if (request.has_top())
	{
		const auto item = request.top();
		if (item == info.top() || (item != Protocol::GEAR_NONE && !Equipment::IsTop(item)))
			return false;
		info.set_top(item);
	}
	else if (request.has_bottom())
	{
		const auto item = request.bottom();
		if (item == info.bottom() || (item != Protocol::GEAR_NONE && !Equipment::IsBottom(item)))
			return false;
		info.set_bottom(item);
	}
	else
		return false;

	RefreshEquipmentStats();
	SaveProgress();
	return true;
}

Protocol::S_ArcadePlay Player::PlayArcade(const Protocol::C_ArcadePlay& request)
{
	Protocol::S_ArcadePlay reply;
	reply.set_request_id(request.request_id());
	reply.set_round(request.round());
	reply.set_money(info.money());

	const auto hand = request.hand();
	if (!request.request_id() || !request.round() || request.request_id() < _arcade.request_id() ||
		hand < Protocol::ARCADE_SCISSORS || hand > Protocol::ARCADE_PAPER ||
		info.hp() <= 0 || info.resting() || !VillageMap::IsArcadeMachine(info.map_id(), info.posx(), info.posy()))
		return reply;

	const bool starting = request.request_id() > _arcade.request_id();
	if (starting)
	{
		if (request.round() != 1 || info.money() < VillageMap::ArcadePrice)
			return reply;
	}
	else
	{
		if (!_arcade.success())
			return reply;
		if (request.round() == _arcade.round() && hand == _lastHand)
		{
			// Re-send the same outcome without repeating the fee, random draw or prize.
			reply = _arcade;
			reply.set_money(info.money());
			return reply;
		}
		if (request.round() != _arcade.round() + 1 ||
			_arcade.wins() >= VillageMap::ArcadeGoal || _arcade.losses() >= VillageMap::ArcadeGoal)
			return reply;
		reply.set_wins(_arcade.wins());
		reply.set_losses(_arcade.losses());
	}

	const int32 balance = info.money() - (starting ? VillageMap::ArcadePrice : 0);
	if (balance > INT32_MAX - VillageMap::ArcadePrize)
		return reply;

	static thread_local std::mt19937 rng(std::random_device{}());
	const auto cpu = static_cast<Protocol::ArcadeHand>(
		std::uniform_int_distribution<int>(Protocol::ARCADE_SCISSORS, Protocol::ARCADE_PAPER)(rng));
	reply.set_cpu_hand(cpu);
	if ((hand == Protocol::ARCADE_SCISSORS && cpu == Protocol::ARCADE_PAPER) ||
		(hand == Protocol::ARCADE_ROCK && cpu == Protocol::ARCADE_SCISSORS) ||
		(hand == Protocol::ARCADE_PAPER && cpu == Protocol::ARCADE_ROCK))
		reply.set_wins(reply.wins() + 1);
	else if (hand != cpu)
		reply.set_losses(reply.losses() + 1);

	if (reply.wins() == VillageMap::ArcadeGoal)
		reply.set_reward(VillageMap::ArcadePrize);
	info.set_money(balance + reply.reward());
	reply.set_money(info.money());
	reply.set_success(true);
	_lastHand = hand;
	_arcade = reply;
	if (starting || reply.reward() > 0)
		SaveProgress();
	return reply;
}

bool Player::TryBuy(Protocol::ITEM_TYPE itemType)
{
	const int32 price = GetItemPrice(itemType);
	if (price <= 0 || info.money() < price || (itemType == Protocol::ITEM_TYPE_ROD && HasRod()))
		return false;

	auto previous = _inventory;
	const uint32 amount = Fishing::IsSupply(itemType) ? Fishing::Bundle(itemType) : 1;
	if (!AddItem(itemType, amount)) return false;
	return CommitInventory(previous, -price);
}

bool Player::HasRod() const
{
	return BagSlot(Protocol::ITEM_TYPE_ROD) >= 0;
}

int32 Player::TrySellFish(Protocol::ITEM_TYPE itemType)
{
	if (!Fishing::IsFish(itemType)) return 0;
	const int slot = BagSlot(itemType);
	if (slot < 0) return 0;

	// Sell mature fish first. The client can request a species, never a grade or price.
	const bool mature = _inventory.Get(slot).mature_count() > 0;
	const int32 price = Fishing::SalePrice(itemType, mature);
	if (price <= 0 || info.money() > INT32_MAX - price) return 0;
	auto previous = _inventory;
	RemoveOne(slot, mature);
	return CommitInventory(previous, price) ? price : 0;
}

Protocol::FishPhase Player::TryUseBait(Protocol::ITEM_TYPE bait)
{
	if (!Fishing::IsBait(bait)) return Protocol::FISH_NO_BAIT;
	const int slot = BagSlot(bait);
	if (slot < 0) return Protocol::FISH_NO_BAIT;
	auto previous = _inventory;
	RemoveOne(slot);
	return CommitInventory(previous) ? Protocol::FISH_WAIT : Protocol::FISH_SAVE_FAILED;
}

bool Player::CommitInventory(Inventory& previous, int32 moneyDelta)
{
	const int32 balance = info.money();
	info.set_money(balance + moneyDelta);
	SaveProgress();
	if (!SaveUnavailable()) return true;

	info.set_money(balance);
	_inventory.Swap(&previous);
	return false;
}

void Player::SendFishInventory() const
{
	Protocol::S_Catch bag;
	*bag.mutable_inventory() = _inventory;
	*bag.mutable_fish_records() = _fishRecords;
	session->Send(ServerPacketHandler::MakeSendBuffer(bag, S_Catch));
}

Protocol::FishRecord& Player::FishRecordFor(Protocol::ITEM_TYPE species)
{
	for (auto& entry : _fishRecords)
		if (entry.item() == species) return entry;
	auto* entry = _fishRecords.Add();
	entry->set_item(species);
	return *entry;
}

Protocol::FishPhase Player::TryCatch(Protocol::ITEM_TYPE itemType, int lengthCm)
{
	if (!Fishing::IsFish(itemType) || lengthCm < Fishing::MinCm(itemType) ||
		lengthCm > Fishing::MaxCm(itemType)) return Protocol::FISH_STOPPED;

	// Every fish in the tank must still fit back into its stack.
	uint32 limit = UINT32_MAX;
	for (const auto& fish : _aquarium.fish())
		if (fish.item() == itemType) --limit;
	auto previous = _inventory;
	if (!AddItem(itemType, 1, limit)) return Protocol::FISH_FULL;

	// A full bag never awards a record. Commit the catch and its record together.
	auto records = _fishRecords;
	auto& entry = FishRecordFor(itemType);
	if (entry.count() < UINT32_MAX) entry.set_count(entry.count() + 1);
	entry.set_best_cm((std::max)(entry.best_cm(), static_cast<uint32>(lengthCm)));
	if (CommitInventory(previous)) return Protocol::FISH_CAUGHT;
	_fishRecords.Swap(&records);
	return Protocol::FISH_SAVE_FAILED;
}

int Player::BagSlot(Protocol::ITEM_TYPE type) const
{
	for (int i = 0; i < _inventory.size(); ++i)
		if (_inventory.Get(i).item_type() == type) return i;
	return -1;
}

Protocol::InventoryItem* Player::AddItem(Protocol::ITEM_TYPE type, uint32 amount, uint32 limit)
{
	if (!amount || amount > limit) return nullptr;
	const int slot = BagSlot(type);
	Protocol::InventoryItem* stack;
	if (slot < 0)
	{
		if (_inventory.size() >= PlayerStats::InventoryCapacity) return nullptr;
		stack = _inventory.Add();
		stack->set_item_type(type);
	}
	else
	{
		stack = _inventory.Mutable(slot);
		if (stack->count() > limit - amount) return nullptr;
	}
	stack->set_count(stack->count() + amount);
	return stack;
}

void Player::RemoveOne(int slot, bool mature)
{
	auto* stack = _inventory.Mutable(slot);
	if (stack->count() == 1)
		_inventory.DeleteSubrange(slot, 1);
	else
	{
		stack->set_count(stack->count() - 1);
		if (mature) stack->set_mature_count(stack->mature_count() - 1);
	}
}

bool Player::TryUseItem(uint32 slotIndex, Protocol::ITEM_TYPE& outItemType)
{
	if (slotIndex >= static_cast<uint32>(_inventory.size()))
		return false;

	Protocol::InventoryItem& slot = *_inventory.Mutable(static_cast<int>(slotIndex));
	if (slot.count() == 0 || !IsUsableItem(slot.item_type()))
		return false;

	const uint64 now = ::GetTickCount64();
	uint64& readyTick = _useItemReadyTick[slot.item_type()];
	if (now < readyTick)
		return false;
	readyTick = now + USE_ITEM_COOLDOWN_MS;

	outItemType = slot.item_type();
	RemoveOne(static_cast<int>(slotIndex));

	// Commit the consumed item and its effect in the same profile write.
	constexpr int32 potionAmount = 30;
	if (outItemType == Protocol::ITEM_TYPE_HP_POTION)
		RecoverHp(potionAmount);
	else if (outItemType == Protocol::ITEM_TYPE_MP_POTION)
		RecoverMp(potionAmount);
	SaveProgress();
	return true;
}
