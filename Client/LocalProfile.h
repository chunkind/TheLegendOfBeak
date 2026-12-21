#pragma once
#include "../Common/SaveFile.h"
#include "../Common/Skills.h"
#include <array>

// A default store is disabled for guests and sessions without a usable save.
class QuickSlotStore
{
public:
	using ItemTray = std::array<Protocol::ITEM_TYPE, 4>;
	using SkillTray = std::array<Skills::Id, 4>;

	bool Available() const { return !_path.empty(); }
	bool Load(ItemTray& items, SkillTray& skills);
	bool Save(const ItemTray& items, const SkillTray& skills) const;

private:
	friend class LocalProfile;
	std::wstring _path;
};

// Probe does not create IDs or lock either hero. Only the chosen profile
// holds a writer lease, released with the owning server session.
class LocalProfile
{
public:
	enum class Status { Existing, Fresh, Unavailable };
	Status Probe(Protocol::PlayerCharacter character);
	bool Open();
	const std::string& Id() const { return _id; }
	QuickSlotStore Bindings() const;

private:
	Protocol::PlayerCharacter _character{};
	std::wstring _base;
	std::string _id;
	SaveFile::Lease _lease;
};
