#pragma once

using ServerSessionRef = shared_ptr<class ServerSession>;

class NetMgr
{
	SING(NetMgr)

public:
	void Init();
	ServerSessionRef GetSession() const { return _session; }
	void Clear();
	void Update();
	void SyncToServer();
	void DiscardPendingActions() { _sendQueue = {}; }

	ServerSessionRef CreateSession();
	void RegisterPacket(SendBufferRef sendBuffer);

private:
	ClientServiceRef _service;
	ServerSessionRef _session;
	queue<SendBufferRef> _sendQueue;
};

