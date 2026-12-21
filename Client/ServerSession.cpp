#include "pch.h"
#include "ServerSession.h"
#include "PlayerArt.h"

void ServerSession::RequestPreviews()
{
	if (_ready) return;
	_ready = true;
	for (const auto character : PlayerArt::Characters)
	{
		auto& slot = _profiles[character];
		const auto status = slot.local.Probe(character);
		if (status != LocalProfile::Status::Existing)
		{
			// A new installation has no profile ID until the first confirmed entry.
			auto& preview = slot.preview.emplace();
			preview.set_character(character);
			if (status == LocalProfile::Status::Fresh)
			{
				preview.set_available(true);
				preview.set_level(1);
			}
			continue;
		}
		Protocol::C_CharacterPreview request;
		request.set_profile_id(slot.local.Id());
		request.set_character(character);
		Send(ClientPacketHandler::MakeSendBuffer(request, C_CharacterPreview));
	}
}

void ServerSession::ReceivePreview(const Protocol::S_CharacterPreview& preview)
{
	if (!_ready || _entered || !Protocol::PlayerCharacter_IsValid(preview.character())) return;
	auto& slot = _profiles[preview.character()];
	if (!slot.preview) slot.preview = preview;
}

bool ServerSession::EnterGame(Protocol::PlayerCharacter character)
{
	if (!_ready || _entered || !IsConnected() || !Protocol::PlayerCharacter_IsValid(character)) return false;
	auto& profile = _profiles[character].local;
	if (!profile.Open()) return false;
	_bindings = profile.Bindings();

	Protocol::C_EnterGame request;
	request.set_character(character);
	request.set_profile_id(profile.Id());
	_entered = true;
	Send(ClientPacketHandler::MakeSendBuffer(request, C_EnterGame));
	return true;
}

bool ServerSession::RequestWorld(Protocol::WorldAction action, const std::string& code)
{
	if (!_entered || !IsConnected() || !_world.capacity() || _worldPending) return false;
	Protocol::C_World request;
	request.set_action(action);
	request.set_code(code);
	_worldPending = true;
	// A revival can discard queued gameplay inputs during the same frame.
	Send(ClientPacketHandler::MakeSendBuffer(request, C_World));
	return true;
}

void ServerSession::ReceiveWorld(const Protocol::S_World& state)
{
	if (state.response() || state.result() == Protocol::WORLD_HOST_LEFT)
		_worldPending = false;
	_world = state;
	++_worldRevision;
}
