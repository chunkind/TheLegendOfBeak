#pragma once
#include "SaveFile.h"
#include "Struct.pb.h"

namespace CharacterSave
{
	// Use stable file keys, independent of localized names and enum ordinals.
	// The old unsuffixed .skills and .slots remain untouched as a shared backup.
	inline const wchar_t* Suffix(Protocol::PlayerCharacter character)
	{
		switch (character)
		{
		case Protocol::CHARACTER_HARI: return L".hari";
		case Protocol::CHARACTER_WOODI: return L".woodi";
		default: return nullptr;
		}
	}

	inline std::wstring Key(const std::string& profileId, Protocol::PlayerCharacter character)
	{
		const auto* suffix = Suffix(character);
		auto key = SaveFile::ProfileName(profileId);
		if (key.empty() || !suffix) return {};
		return key + suffix;
	}
}
