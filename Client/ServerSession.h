#pragma once
#include "ClientPacketHandler.h"
#include "../Common/SaveFile.h"

class ServerSession : public PacketSession
{
public:
	void EnterGame();
	const std::wstring& BindingsPath() const { return _bindingsPath; }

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
	std::string OpenProfile();
	SaveFile::Lease _profileLease;
	std::wstring _bindingsPath;
	bool _entered = false;
};
