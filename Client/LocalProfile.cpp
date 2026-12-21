#include "pch.h"
#include "LocalProfile.h"
#include "../Common/CharacterSave.h"
#include <string_view>

#pragma comment(lib, "ole32.lib")

namespace
{
	// Probe the same slots that entry will reserve, without creating profile
	// files or keeping the other character locked while the picker is open.
	std::wstring ProfileBase(Protocol::PlayerCharacter character, SaveFile::Lease* lease)
	{
		const auto* suffix = CharacterSave::Suffix(character);
		const auto dir = SaveFile::Directory(L"Client");
		if (!suffix || dir.empty()) return {};
		for (int i = 1; i <= 100; ++i)
		{
			const auto base = dir + L"Player" + std::to_wstring(i);
			const auto lock = base + suffix + L".lock";
			if (lease)
			{
				if (lease->Acquire(lock)) return base;
			}
			else
			{
				const auto handle = ::CreateFileW(lock.c_str(), GENERIC_READ,
					FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
				if (handle != INVALID_HANDLE_VALUE)
				{
					::CloseHandle(handle);
					return base;
				}
				if (::GetLastError() == ERROR_FILE_NOT_FOUND) return base;
			}
			if (::GetLastError() != ERROR_SHARING_VIOLATION) return {};
		}
		return {};
	}

	std::string ReadOrCreateId(Protocol::PlayerCharacter character, const std::wstring& base)
	{
		if (base.empty()) return {};
		const auto file = base + L".id";
		std::string id;
		const auto result = SaveFile::Read(file, id);
		if (result == SaveFile::Result::Error) return {};
		if (result == SaveFile::Result::Missing)
		{
			GUID guid{};
			if (FAILED(::CoCreateGuid(&guid))) return {};
			id.assign(reinterpret_cast<const char*>(&guid), sizeof(guid));
			// Two heroes can create the same profile for the first time.
			const auto pending = base + CharacterSave::Suffix(character) + L".pending";
			if (!SaveFile::Write(pending, id)) return {};
			if (!::MoveFileExW(pending.c_str(), file.c_str(), MOVEFILE_WRITE_THROUGH))
			{
				::DeleteFileW(pending.c_str());
				if (SaveFile::Read(file, id) != SaveFile::Result::Ok) return {};
			}
		}
		return SaveFile::ProfileName(id).empty() ? std::string{} : id;
	}

	// QSL1 followed by one unsigned byte per key in 1234JKL; order. Zero means unbound.
	constexpr std::string_view BindingVersion = "QSL1";

	template<int Limit, class Id>
	bool ReadTray(const char* bytes, std::array<Id, 4>& tray)
	{
		static_assert(Limit <= 256);
		bool seen[Limit]{};
		for (auto& binding : tray)
		{
			const auto value = static_cast<unsigned char>(*bytes++);
			if (value >= Limit || (value && seen[value])) return false;
			seen[value] = true;
			binding = static_cast<Id>(value);
		}
		return true;
	}
}

LocalProfile::Status LocalProfile::Probe(Protocol::PlayerCharacter character)
{
	_character = character;
	_base = ProfileBase(character, nullptr);
	if (_base.empty()) return Status::Unavailable;
	const auto result = SaveFile::Read(_base + L".id", _id);
	if (result == SaveFile::Result::Missing) return Status::Fresh;
	if (result == SaveFile::Result::Ok && !SaveFile::ProfileName(_id).empty()) return Status::Existing;
	_id.clear();
	return Status::Unavailable;
}

bool LocalProfile::Open()
{
	// Reject a different slot or ID so the menu can refresh the previews.
	const auto base = ProfileBase(_character, &_lease);
	if (base != _base) return false;
	const auto id = ReadOrCreateId(_character, base);
	if (!_id.empty() && id != _id) return false;
	_id = id;
	return true;
}

QuickSlotStore LocalProfile::Bindings() const
{
	QuickSlotStore store;
	const auto key = CharacterSave::Key(_id, _character);
	if (key.empty()) return store;
	const auto dir = SaveFile::Directory(L"Client");
	if (!dir.empty()) store._path = dir + key + L".slots";
	return store;
}

bool QuickSlotStore::Load(ItemTray& items, SkillTray& skills)
{
	if (!Available()) return false;
	std::string data;
	const auto result = SaveFile::Read(_path, data);
	if (result == SaveFile::Result::Missing) return false;

	ItemTray savedItems{};
	SkillTray savedSkills{};
	if (result != SaveFile::Result::Ok || !data.starts_with(BindingVersion) ||
		data.size() != BindingVersion.size() + savedItems.size() + savedSkills.size() ||
		!ReadTray<Protocol::ITEM_TYPE_ARRAYSIZE>(data.data() + BindingVersion.size(), savedItems) ||
		!ReadTray<Skills::Count>(data.data() + BindingVersion.size() + savedItems.size(), savedSkills))
	{
		// Never replace an unreadable file or a layout from a newer client.
		_path.clear();
		::OutputDebugStringW(L"QuickSlots: invalid or unreadable layout. Using temporary defaults.\n");
		return false;
	}
	items = savedItems;
	skills = savedSkills;
	return true;
}

bool QuickSlotStore::Save(const ItemTray& items, const SkillTray& skills) const
{
	if (!Available()) return false;
	std::string data(BindingVersion);
	for (auto item : items) data.push_back(static_cast<char>(item));
	for (auto skill : skills) data.push_back(static_cast<char>(skill));
	if (SaveFile::Write(_path, data)) return true;
	::OutputDebugStringW(L"QuickSlots: failed to save the current layout.\n");
	return false;
}
