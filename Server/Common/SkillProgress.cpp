#include "pch.h"
#include "Player.h"
#include "../../Common/DayClock.h"
#include "../../Common/Fishing.h"

bool Player::LoadProgress(const std::string& profileId)
{
	auto record = CharacterStore::Load(profileId, info.character(), CharacterStore::Access::Play);
	if (record.status == CharacterStore::Status::Unavailable)
		std::cerr << "Cannot open character progress. Playing without saving.\n";

	_writer = std::move(record.writer);
	if (record.status != CharacterStore::Status::Loaded) return false;
	const auto& data = record.data;
	if (data.has_money())
	{
		info.set_money(data.money());
		_inventory = data.inventory();
		info.set_weapon(data.weapon());
		info.set_top(data.top());
		info.set_bottom(data.bottom());
	}
	// A removed map or a partial location must not invalidate the rest of the character.
	// The room checks the current grid and occupants before using this cell.
	if (data.has_map_id())
	{
		_location.mapId = data.map_id();
		_location.cell = { data.pos_x(), data.pos_y() };
		_location.facing = Protocol::DIR_TYPE_IsValid(data.dir()) ? data.dir() : DIR_UP;
	}
	_experience = data.experience();
	const auto stats = PlayerStats::AtLevel(GetLevel());
	info.set_maxhp(stats.maxHp);
	// A lethal hit can be saved just before the transfer. Let the room
	// finish that revival instead of spawning on the battlefield.
	const int32 hp = data.has_hp() ? data.hp() : stats.maxHp;
	const int32 mp = data.has_mp() ? data.mp() : stats.maxMp;
	info.set_hp(hp == 0 ? 0 : (std::max)(1, (std::min)(hp, stats.maxHp)));
	_mp = (std::max)(0, (std::min)(mp, stats.maxMp));
	RefreshEquipmentStats();

	const auto now = ::GetTickCount64();
	const auto utc = DayClock::UtcMillis();
	for (int i = 0; i < Skills::Count; ++i)
	{
		const auto id = static_cast<Skills::Id>(i);
		_ranks[i] = static_cast<int32>(data.ranks(i));
		// A clock change must not leave a skill locked longer than its full cooldown.
		const auto due = data.ready_at_ms(i);
		if (due > utc)
			_skillReady[i] = now + (std::min)(due - utc, uint64(Skills::CooldownMs(id)));
	}
	// Pre-journal saves only know unsold quantities. Never invent lengths
	// or add the same stack to its lifetime total on a later login.
	_fishRecords = data.fish_records();
	_aquarium = data.aquarium();
	bool migrated = false;
	for (const auto& stack : _inventory)
	{
		if (!Fishing::IsFish(stack.item_type())) continue;
		auto& entry = FishRecordFor(stack.item_type());
		if (entry.count()) continue;
		entry.set_count(stack.count());
		entry.set_imported(stack.count());
		migrated = true;
	}
	if (migrated) SaveProgress();
	return true;
}

void Player::RecordPosition()
{
	// A bed is a temporary pose on blocked furniture. Keep the last standing cell.
	if (_visiting || !_writer || !info.map_id() || info.resting()) return;
	const auto cell = GetCellPos();
	const auto dir = Protocol::DIR_TYPE_IsValid(info.dir()) ? info.dir() : DIR_UP;
	if (_location.mapId == info.map_id() && _location.cell == cell && _location.facing == dir)
		return;

	_location = { info.map_id(), cell, dir };
	const auto now = ::GetTickCount64();
	// A continuous walk produces several packets per second and no final stop packet.
	if (!_positionDue) _positionLimit = now + 1000;
	_positionDue = (std::min)(_positionLimit, now + 300);
}

bool Player::FlushPosition(bool force)
{
	if (force) RecordPosition();
	if (!_positionDue || (!force && ::GetTickCount64() < _positionDue)) return false;
	const bool wasUnavailable = SaveUnavailable();
	SaveProgress();
	return wasUnavailable != SaveUnavailable();
}

void Player::SaveProgress()
{
	if (!_writer) return;
	// A skill, item or wallet change also commits the latest movement.
	RecordPosition();
	Protocol::SkillProgress data;
	if (_location.mapId)
	{
		data.set_map_id(_location.mapId);
		data.set_pos_x(_location.cell.x);
		data.set_pos_y(_location.cell.y);
		data.set_dir(_location.facing);
	}
	data.set_experience(_experience);
	data.set_hp(info.hp());
	data.set_mp(_mp);
	data.set_money(info.money());
	*data.mutable_inventory() = _inventory;
	*data.mutable_fish_records() = _fishRecords;
	if (_aquarium.fish_size() || _aquarium.has_last_fed_day())
		*data.mutable_aquarium() = _aquarium;
	data.set_weapon(info.weapon());
	data.set_top(info.top());
	data.set_bottom(info.bottom());
	const auto now = ::GetTickCount64();
	const auto utc = DayClock::UtcMillis();
	for (int i = 0; i < Skills::Count; ++i)
	{
		data.add_ranks(_ranks[i]);
		data.add_ready_at_ms(_skillReady[i] > now ? utc + (_skillReady[i] - now) : 0);
	}
	_positionDue = 0;
	_saveFailed = !_writer->Save(std::move(data));
	if (_saveFailed) std::cerr << "Unable to write player progress. Keeping the previous save.\n";
}
