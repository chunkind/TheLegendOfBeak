#include "pch.h"
#include "Player.h"
#include "../Common/Equipment.h"
#include "../Common/CharacterSave.h"

namespace
{
	constexpr uint32 SkillsOnlyVersion = 1;
	constexpr uint32 PossessionsVersion = 2;
	constexpr uint32 LocationVersion = 3;
	constexpr uint32 VitalsVersion = 4;
	constexpr uint32 OutfitVersion = 5;
	constexpr uint32 ClothingVersion = 6;
	constexpr uint32 FormatVersion = ClothingVersion;

	uint64 UtcMillis()
	{
		using namespace std::chrono;
		return static_cast<uint64>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
	}

	struct Clothing
	{
		Protocol::GearItem top;
		Protocol::GearItem bottom;
	};

	bool ReadClothing(const Protocol::SkillProgress& data, Clothing& clothes)
	{
		clothes = { data.top(), data.bottom() };
		if (data.version() >= ClothingVersion)
			return data.has_bottom() && !data.has_legacy_outfit() &&
				(clothes.top == Protocol::GEAR_NONE || Equipment::IsTop(clothes.top)) &&
				(clothes.bottom == Protocol::GEAR_NONE || Equipment::IsBottom(clothes.bottom));

		// Field 8 used to be armor. Only the original two pieces could be saved there.
		if (data.has_bottom() || data.has_legacy_outfit() != (data.version() == OutfitVersion))
			return false;
		if (clothes.top != Protocol::GEAR_NONE && clothes.top != Protocol::GEAR_DENIM &&
			clothes.top != Protocol::GEAR_CATCHER)
			return false;

		// Retain the visible v5 outfit. Its hidden armor remains available in the wardrobe.
		switch (data.legacy_outfit())
		{
		case Protocol::GEAR_NONE: return true;
		case Protocol::GEAR_SPRING: clothes = { Protocol::GEAR_WINDBREAKER, Protocol::GEAR_JEANS }; break;
		case Protocol::GEAR_SUMMER: clothes = { Protocol::GEAR_NONE, Protocol::GEAR_NONE }; break;
		case Protocol::GEAR_AUTUMN: clothes = { Protocol::GEAR_SWEATSHIRT, Protocol::GEAR_TRACK_PANTS }; break;
		case Protocol::GEAR_WINTER: clothes = { Protocol::GEAR_PARKA, Protocol::GEAR_QUILTED_PANTS }; break;
		default: return false;
		}
		return true;
	}

	bool ValidPossessions(const Protocol::SkillProgress& data)
	{
		if (data.version() == SkillsOnlyVersion)
			return !data.has_money() && !data.has_weapon() && !data.has_top() && data.inventory_size() == 0;
		if (data.version() < PossessionsVersion || data.version() > FormatVersion ||
			!data.has_money() || data.money() < 0 ||
			!data.has_weapon() || !data.has_top() || data.inventory_size() > Player::InventoryCapacity)
			return false;
		if (data.weapon() != Protocol::GEAR_NONE && !Equipment::IsWeapon(data.weapon()))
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

	// SaveFile::Write replaces a complete record atomically. A preview can
	// read the same validated snapshot as login without taking a writer lease.
	SaveFile::Result ReadProgress(const std::wstring& path, Protocol::SkillProgress& data, Clothing& clothes)
	{
		std::string bytes;
		const auto result = SaveFile::Read(path, bytes);
		if (result != SaveFile::Result::Ok) return result;
		if (!data.ParseFromString(bytes) || !ValidProgress(data) || !ReadClothing(data, clothes))
			return SaveFile::Result::Error;
		return SaveFile::Result::Ok;
	}
}

bool Player::ReadPreview(const Protocol::C_CharacterPreview& request, Protocol::S_CharacterPreview& preview)
{
	const auto key = CharacterSave::Key(request.profile_id(), request.character());
	if (key.empty()) return false;

	preview.set_character(request.character());
	const auto dir = SaveFile::Directory(L"Server");
	Protocol::SkillProgress data;
	Clothing clothes{};
	// Reply with available=false on an I/O or format error. A missing file
	// is a new character with zero XP and no equipment.
	if (dir.empty() || ReadProgress(dir + key + L".skills", data, clothes) == SaveFile::Result::Error)
		return true;

	preview.set_available(true);
	preview.set_level(PlayerStats::LevelFromExperience(data.experience()));
	if (data.version() >= PossessionsVersion)
	{
		preview.set_weapon(data.weapon());
		preview.set_top(clothes.top);
		preview.set_bottom(clothes.bottom);
	}
	return true;
}

void Player::LoadProgress(const std::string& profileId)
{
	// Only called for a newly created player, before the initial room snapshot.
	const auto key = CharacterSave::Key(profileId, info.character());
	if (key.empty()) return;
	const auto dir = SaveFile::Directory(L"Server");
	if (dir.empty() || !_profileLease.Acquire(dir + key + L".lock"))
	{
		std::cerr << "Profile storage is unavailable or already in use. Playing as a guest.\n";
		return;
	}

	const auto path = dir + key + L".skills";
	Protocol::SkillProgress data;
	Clothing clothes{};
	const auto result = ReadProgress(path, data, clothes);
	if (result == SaveFile::Result::Error)
	{
		// Do not let a default character overwrite a damaged or newer record.
		std::cerr << "Cannot read player progress. The existing save will be preserved.\n";
		return;
	}

	_progressPath = path;
	if (result == SaveFile::Result::Missing) return;
	// Version 1 keeps the normal new-player wallet, bag and equipment until the
	// next successful change. Never add starting money to a restored balance.
	if (data.version() >= PossessionsVersion)
	{
		info.set_money(data.money());
		_inventory = data.inventory();
		info.set_weapon(data.weapon());
		info.set_top(clothes.top);
		info.set_bottom(clothes.bottom);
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
	data.set_top(info.top());
	data.set_bottom(info.bottom());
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
