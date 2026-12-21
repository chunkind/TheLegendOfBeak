#pragma once

using ServerSessionRef = shared_ptr<class ServerSession>;

class NetMgr
{
	SING(NetMgr)

public:
	bool SetServerAddress(const wchar_t* address);
	bool IsLocalServer() const { return _serverAddress.compare(0, 4, L"127.") == 0; }
	void Init();
	ServerSessionRef GetSession() const { return _session; }
	void Clear();
	void Update();
	void SyncToServer();
	void DiscardPendingActions() { _sendQueue = {}; }

	ServerSessionRef CreateSession();
	void RegisterPacket(SendBufferRef sendBuffer);

private:
	std::wstring _serverAddress = L"127.0.0.1";
	ClientServiceRef _service;
	ServerSessionRef _session;
	queue<SendBufferRef> _sendQueue;
};

