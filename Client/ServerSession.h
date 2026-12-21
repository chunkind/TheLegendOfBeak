#pragma once
#include "ClientPacketHandler.h"
#include "LocalProfile.h"
#include <array>
#include <optional>

class ServerSession : public PacketSession
{
public:
	void RequestPreviews();
	void ReceivePreview(const Protocol::S_CharacterPreview& preview);
	bool EnterGame(Protocol::PlayerCharacter character);
	bool Ready() const { return _ready; }
	const Protocol::S_CharacterPreview* Preview(Protocol::PlayerCharacter character) const
	{
		const auto& preview = _profiles[character].preview;
		return preview ? &*preview : nullptr;
	}
	const QuickSlotStore& Bindings() const { return _bindings; }

	~ServerSession()
	{
		//cout << "~ServerSession" << endl;
	}

	virtual void OnConnected() override
	{
		//cout << "Connected To Server" << endl;
	}

	virtual void OnRecvPacket(BYTE* buffer, int32 len) override
	{
		ClientPacketHandler::HandlePacket(static_pointer_cast<ServerSession>(shared_from_this()), buffer, len);
	}

	virtual void OnSend(int32 len) override
	{
		//cout << "OnSend Len = " << len << endl;
	}

	virtual void OnDisconnected() override
	{
		//cout << "Disconnected" << endl;
	}

private:
	struct Profile
	{
		LocalProfile local;
		std::optional<Protocol::S_CharacterPreview> preview;
	};
	std::array<Profile, Protocol::PlayerCharacter_ARRAYSIZE> _profiles{};
	bool _ready = false;
	QuickSlotStore _bindings;
	bool _entered = false;
};
