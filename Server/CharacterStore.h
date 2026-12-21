#pragma once
#include "Protocol.pb.h"
#include <memory>
#include <string>

namespace CharacterStore
{
	enum class Access { Preview, Play };
	enum class Status { InvalidProfile, Unavailable, Missing, Loaded };

	// The player owns this handle until the last pending save on disconnect.
	class Writer
	{
	public:
		virtual ~Writer() = default;
		virtual bool Save(Protocol::SkillProgress snapshot) = 0;
	};

	struct Record
	{
		Status status = Status::Unavailable;
		Protocol::SkillProgress data;
		std::unique_ptr<Writer> writer; // Only for Play with a loaded or new character.
	};

	// Both paths use the same normalized data. A missing record is a new
	// character, while an unreadable record must never be replaced by defaults.
	Record Load(const std::string& profileId, Protocol::PlayerCharacter character, Access access);
}
