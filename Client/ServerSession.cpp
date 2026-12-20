#include "pch.h"
#include "ServerSession.h"

#pragma comment(lib, "ole32.lib")

// The local game has no account selection. Reserve a stable profile for this
// connection and give concurrent windows separate profiles in launch order.
std::string ServerSession::OpenProfile()
{
	const auto dir = SaveFile::Directory(L"Client");
	if (dir.empty()) return {};
	for (int i = 1; i <= 100; ++i)
	{
		const auto base = dir + L"Player" + std::to_wstring(i);
		if (!_profileLease.Acquire(base + L".lock"))
		{
			if (::GetLastError() == ERROR_SHARING_VIOLATION) continue;
			return {};
		}
		const auto file = base + L".id";
		std::string id;
		const auto result = SaveFile::Read(file, id);
		if (result == SaveFile::Result::Missing)
		{
			GUID guid{};
			if (FAILED(::CoCreateGuid(&guid))) return {};
			id.assign(reinterpret_cast<const char*>(&guid), sizeof(guid));
			if (!SaveFile::Write(file, id)) return {};
		}
		const auto key = SaveFile::ProfileName(id);
		if (key.empty()) return {};
		_bindingsPath = dir + key + L".slots";
		return id;
	}
	return {};
}

void ServerSession::EnterGame()
{
	if (_entered) return;
	_entered = true;
	Protocol::C_EnterGame request;
	request.set_profile_id(OpenProfile());
	Send(ClientPacketHandler::MakeSendBuffer(request, C_EnterGame));
}
