#include "pch.h"
#include "Player.h"
#include "../Common/Equipment.h"

namespace
{
	constexpr uint32 SkillsOnlyVersion = 1;
	constexpr uint32 PossessionsVersion = 2;
	constexpr uint32 LocationVersion = 3;
	constexpr uint32 VitalsVersion = 4;
	constexpr uint32 FormatVersion = VitalsVersion;

	uint64 UtcMillis()
	{
		using namespace std::chrono;
		return static_cast<uint64>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
	}

	bool ValidPossessions(const Protocol::SkillProgress& data)
	{
		if (data.version() == SkillsOnlyVersion)
			return !data.has_money() && !data.has_weapon() && !data.has_armor() && data.inventory_size() == 0;
		if (data.version() < PossessionsVersion || data.version() > FormatVersion ||
			!data.has_money() || data.money() < 0 ||
			!data.has_weapon() || !data.has_armor() || data.inventory_size() > Player::InventoryCapacity)
			return false;
		if (data.weapon() != Protocol::GEAR_NONE && !Equipment::IsWeapon(data.weapon()))
			return false;
		if (data.armor() != Protocol::GEAR_NONE && !Equipment::IsArmor(data.armor()))
			return false;

		// A bag has one nonempty stack per type, in its original slot order.
		bool seen[Protocol::ITEM_TYPE_ARRAYSIZE]{};
		for (const auto& stack : data.inventory())
		{
			const auto type = stack.item_type();
			if (!Protocol::ITEM_TYPE_IsValid(type) || type == Protocol::ITEM_TYPE_NONE ||
				!stack.count() || seen[type])
				return false;
			seen[type] = true;
		}
		return true;
	}

	bool ValidProgress(const Protocol::SkillProgress& data)
	{
		if (data.ranks_size() != Skills::Count || data.ready_at_ms_size() != Skills::Count ||
			!ValidPossessions(data))
			return false;

		int32 points = static_cast<int32>(PlayerStats::LevelFromExperience(data.experience())) - 1;
		for (int i = 0; i < Skills::Count; ++i)
		{
			const auto id = static_cast<Skills::Id>(i);
			if (data.ranks(i) < uint32(Skills::InitialRank(id)) || data.ranks(i) > uint32(Skills::MaxRank(id)))
				return false;
			points -= static_cast<int32>(data.ranks(i)) - Skills::InitialRank(id);
		}
		return points >= 0;
	}
}

void Player::LoadProgress(const std::string& profileId)
{
	// Only called for a newly created player, before the initial room snapshot.
	const auto key = SaveFile::ProfileName(profileId);
	if (key.empty()) return;
	const auto dir = SaveFile::Directory(L"Server");
	if (dir.empty() || !_profileLease.Acquire(dir + key + L".lock"))
	{
		std::cerr << "Profile storage is unavailable or already in use. Playing as a guest.\n";
		return;
	}

	const auto path = dir + key + L".skills";
	std::string bytes;
	const auto result = SaveFile::Read(path, bytes);
	if (result == SaveFile::Result::Missing)
	{
		_progressPath = path;
		return;
	}

	Protocol::SkillProgress data;
	if (result != SaveFile::Result::Ok || !data.ParseFromString(bytes) || !ValidProgress(data))
	{
		// Do not let a default character overwrite a damaged or newer record.
		std::cerr << "Cannot read player progress. The existing save will be preserved.\n";
		return;
	}

	_progressPath = path;
	// Version 1 keeps the normal new-player wallet, bag and outfit until the
	// next successful change. Never add starting money to a restored balance.
	if (data.version() >= PossessionsVersion)
	{
		info.set_money(data.money());
		_inventory = data.inventory();
		info.set_weapon(data.weapon());
		info.set_armor(data.armor());
	}
	// A removed map or a partial location must not invalidate the rest of the character.
	// The room checks the current grid and occupants before using this cell.
	if (data.version() >= LocationVersion && data.has_map_id() && data.has_pos_x() && data.has_pos_y())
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
	const bool hasVitals = data.version() >= VitalsVersion;
	const int32 hp = hasVitals && data.has_hp() ? data.hp() : stats.maxHp;
	const int32 mp = hasVitals && data.has_mp() ? data.mp() : stats.maxMp;
	info.set_hp(hp == 0 ? 0 : (std::max)(1, (std::min)(hp, stats.maxHp)));
	_mp = (std::max)(0, (std::min)(mp, stats.maxMp));
	RefreshEquipmentStats();

	const auto now = ::GetTickCount64();
	const auto utc = UtcMillis();
	for (int i = 0; i < Skills::Count; ++i)
	{
		const auto id = static_cast<Skills::Id>(i);
		_ranks[i] = static_cast<int32>(data.ranks(i));
		// A clock change must not leave a skill locked longer than its full cooldown.
		const auto due = data.ready_at_ms(i);
		if (due > utc)
			_skillReady[i] = now + (std::min)(due - utc, uint64(Skills::CooldownMs(id)));
	}
}

void Player::RecordPosition()
{
	// A bed is a temporary pose on blocked furniture. Keep the last standing cell.
	if (_progressPath.empty() || !info.map_id() || info.resting()) return;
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
	if (_progressPath.empty()) return;
	// A skill, item or wallet change also commits the latest movement.
	RecordPosition();
	Protocol::SkillProgress data;
	data.set_version(FormatVersion);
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
	data.set_weapon(info.weapon());
	data.set_armor(info.armor());
	const auto now = ::GetTickCount64();
	const auto utc = UtcMillis();
	for (int i = 0; i < Skills::Count; ++i)
	{
		data.add_ranks(_ranks[i]);
		data.add_ready_at_ms(_skillReady[i] > now ? utc + (_skillReady[i] - now) : 0);
	}
	_positionDue = 0;
	_saveFailed = !SaveFile::Write(_progressPath, data.SerializeAsString());
	if (_saveFailed) std::cerr << "Unable to write player progress. Keeping the previous save.\n";
}
