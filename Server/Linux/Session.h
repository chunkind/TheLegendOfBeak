#pragma once
#include <bit>
#include "NetAddress.h"

// 패킷 길이가 홀수이면 다음 헤더는 홀수 주소에서 시작한다.
#pragma pack(push, 1)
struct PacketHeader
{
	uint16 size;
	uint16 id;
};
#pragma pack(pop)
static_assert(sizeof(PacketHeader) == 4 && std::endian::native == std::endian::little);

class PacketSession : public enable_shared_from_this<PacketSession>
{
public:
	virtual ~PacketSession();
	virtual void OnConnected() = 0;
	virtual void OnDisconnected() = 0;
	virtual void OnRecvPacket(BYTE* data, int32 len) = 0;
	virtual void OnSend(int32 len) = 0;

	void ProcessConnect(int socket, sockaddr_in address);
	void ProcessRecv();
	void ProcessSend();
	void Send(SendBufferRef packet);
	void Disconnect(const wchar_t*) { _connected = false; }
	bool IsConnected() const { return _connected; }
	bool Pending() const { return !_sendQueue.empty(); }
	int GetSocket() const { return _socket; }
	NetAddress GetAddress() const { return _netAddress; }

private:
	int _socket = -1;
	bool _connected = false;
	NetAddress _netAddress;
	BYTE _recvBuffer[65536];
	size_t _recvSize = 0, _queuedBytes = 0, _sendOffset = 0;
	queue<SendBufferRef> _sendQueue;
};
