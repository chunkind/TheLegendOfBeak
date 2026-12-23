#include "pch.h"
#include "CharacterStore.h"
#include "../../Common/CharacterSave.h"
#include "../../Common/Equipment.h"
#include "../../Common/Fishing.h"
#include "../../Common/Aquarium.h"
#include "../../Common/DayClock.h"
#include "../../Common/PlayerStats.h"
#include "../../Common/Skills.h"

namespace
{
	constexpr uint32 SkillsOnlyVersion = 1;
	constexpr uint32 PossessionsVersion = 2;
	constexpr uint32 LocationVersion = 3;
	constexpr uint32 VitalsVersion = 4;
	constexpr uint32 OutfitVersion = 5;
	constexpr uint32 ClothingVersion = 6;
	constexpr uint32 AquariumVersion = 7;
	constexpr uint32 SuppliesVersion = 8;

	uint32 RequiredVersion(const Protocol::SkillProgress& data)
	{
		for (const auto& stack : data.inventory())
			if (stack.mature_count() || stack.item_type() == Protocol::ITEM_TYPE_FISH_FOOD ||
				Fishing::IsBait(stack.item_type()))
				return SuppliesVersion;
		return data.has_aquarium() ? AquariumVersion : ClothingVersion;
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
		const auto required = RequiredVersion(data);
		if ((required > ClothingVersion && data.version() < required) ||
			(data.version() == AquariumVersion && !data.has_aquarium()))
			return false;
		if (data.version() == SkillsOnlyVersion)
			return !data.has_money() && !data.has_weapon() && !data.has_top() &&
				data.inventory_size() == 0 && data.fish_records_size() == 0;
		if (data.version() < PossessionsVersion || data.version() > SuppliesVersion ||
			!data.has_money() || data.money() < 0 ||
			!data.has_weapon() || !data.has_top() || data.inventory_size() > PlayerStats::InventoryCapacity)
			return false;
		if (data.weapon() != Protocol::GEAR_NONE && !Equipment::IsWeapon(data.weapon()))
			return false;

		// A bag has one nonempty stack per type, in its original slot order.
		uint64 held[Protocol::ITEM_TYPE_ARRAYSIZE]{};
		for (const auto& stack : data.inventory())
		{
			const auto type = stack.item_type();
			if (!Protocol::ITEM_TYPE_IsValid(type) || type == Protocol::ITEM_TYPE_NONE ||
				!stack.count() || held[type] || stack.mature_count() > stack.count() ||
				(stack.mature_count() && !Fishing::IsFish(type)))
				return false;
			held[type] = stack.count();
		}

		const auto& tank = data.aquarium();
		if (tank.fish_size() > Aquarium::Capacity || tank.last_fed_day() > UINT64_MAX / DayClock::DayMs)
			return false;
		bool occupied[Aquarium::Capacity]{};
		for (const auto& fish : tank.fish())
		{
			if (fish.slot() >= Aquarium::Capacity || occupied[fish.slot()] ||
				!Fishing::IsFish(fish.item()) || fish.growth() > Aquarium::MaxGrowth)
				return false;
			occupied[fish.slot()] = true;
			++held[fish.item()];
		}

		// A missing record is allowed for old bags. Existing totals include
		// sold fish and can never be smaller than the quantity still held.
		bool recorded[Protocol::ITEM_TYPE_ARRAYSIZE]{};
		for (const auto& entry : data.fish_records())
		{
			const auto type = entry.item();
			if (!Fishing::IsFish(type) || recorded[type] || !entry.count() ||
				entry.count() < held[type] || entry.imported() > entry.count())
				return false;
			recorded[type] = true;
			if (!entry.best_cm())
			{
				if (entry.imported() != entry.count()) return false;
			}
			else if (entry.best_cm() < uint32(Fishing::MinCm(type)) ||
				entry.best_cm() > uint32(Fishing::MaxCm(type)) ||
				(entry.count() != UINT32_MAX && entry.imported() == entry.count()))
				return false;
		}
		// Mature fish and tanks were never available to pre-journal characters.
		for (const auto& stack : data.inventory())
			if (stack.mature_count() && !recorded[stack.item_type()]) return false;
		for (const auto& fish : tank.fish())
			if (!recorded[fish.item()]) return false;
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

	bool Decode(const std::string& bytes, Protocol::SkillProgress& data)
	{
		Clothing clothes{};
		if (!data.ParseFromString(bytes) || !ValidProgress(data) || !ReadClothing(data, clothes))
			return false;

		// Older records may omit the wallet, position or vitals. Preserve
		// absence so defaults come from gameplay, even for a saved zero value.
		if (data.version() >= PossessionsVersion)
		{
			data.set_top(clothes.top);
			data.set_bottom(clothes.bottom);
			data.clear_legacy_outfit();
		}
		if (data.version() < LocationVersion || !data.has_pos_x() || !data.has_pos_y())
			data.clear_map_id();
		if (data.version() < VitalsVersion)
		{
			data.clear_hp();
			data.clear_mp();
		}
		return true;
	}

	class FileWriter final : public CharacterStore::Writer
	{
	public:
		explicit FileWriter(const std::wstring& path) : _path(path) {}

		bool Save(Protocol::SkillProgress snapshot) override
		{
			// Older servers must not silently discard mature counts or new items.
			snapshot.set_version(RequiredVersion(snapshot));
			return SaveFile::Write(_path, snapshot.SerializeAsString());
		}

		SaveFile::Lease lease;

	private:
		std::wstring _path;
	};
}

CharacterStore::Record CharacterStore::Load(const std::string& profileId,
	Protocol::PlayerCharacter character, Access access)
{
	Record record;
	const auto key = CharacterSave::Key(profileId, character);
	if (key.empty())
	{
		record.status = Status::InvalidProfile;
		return record;
	}
	const auto dir = SaveFile::Directory(L"Server");
	if (dir.empty()) return record;

	// Preview reads an atomically replaced snapshot without creating a lock.
	// Play must reserve this character before reading, including on first entry.
	const auto path = dir + key + L".skills";
	std::unique_ptr<FileWriter> writer;
	if (access == Access::Play)
	{
		writer = std::make_unique<FileWriter>(path);
		if (!writer->lease.Acquire(dir + key + L".lock"))
			return record;
	}

	std::string bytes;
	const auto result = SaveFile::Read(path, bytes);
	if (result == SaveFile::Result::Missing)
		record.status = Status::Missing;
	else if (result == SaveFile::Result::Ok && Decode(bytes, record.data))
		record.status = Status::Loaded;
	else
		return record; // No writer for a damaged, newer or inaccessible record.

	record.writer = std::move(writer);
	return record;
}
