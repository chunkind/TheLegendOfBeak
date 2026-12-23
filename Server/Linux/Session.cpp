#include "pch.h"
#include <unistd.h>

PacketSession::~PacketSession()
{
	if (_socket >= 0) ::close(_socket);
}

void PacketSession::ProcessConnect(int socket, sockaddr_in address)
{
	_socket = socket;
	_netAddress = address;
	_connected = true;
	OnConnected();
}

void PacketSession::ProcessRecv()
{
	auto count = ::recv(_socket, _recvBuffer + _recvSize, sizeof(_recvBuffer) - _recvSize, 0);
	if (count < 0 && (errno == EAGAIN || errno == EINTR)) return;
	if (count <= 0) return Disconnect(L"EOF");
	_recvSize += count;

	size_t consumed = 0;
	while (_connected && _recvSize - consumed >= sizeof(PacketHeader))
	{
		PacketHeader header;
		memcpy(&header, _recvBuffer + consumed, sizeof(header));
		if (header.size < sizeof(header)) return Disconnect(L"Invalid size");
		if (_recvSize - consumed < header.size) break;
		OnRecvPacket(_recvBuffer + consumed, header.size);
		consumed += header.size;
	}
	_recvSize -= consumed;
	if (_recvSize && consumed) memmove(_recvBuffer, _recvBuffer + consumed, _recvSize);
}

void PacketSession::Send(SendBufferRef packet)
{
	if (!_connected) return;
	// 전송이 밀린 한 명 때문에 다른 월드까지 메모리가 고갈되지 않도록 한다.
	if (_queuedBytes + packet->WriteSize() > 1024 * 1024) return Disconnect(L"Slow peer");
	_queuedBytes += packet->WriteSize();
	_sendQueue.push(std::move(packet));
}

void PacketSession::ProcessSend()
{
	while (_connected && !_sendQueue.empty())
	{
		auto& packet = _sendQueue.front();
		auto n = ::send(_socket, packet->Buffer() + _sendOffset, packet->WriteSize() - _sendOffset, MSG_NOSIGNAL);
		if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
		if (n <= 0) return Disconnect(L"Send failed");
		_sendOffset += n;
		_queuedBytes -= n;
		if (_sendOffset == size_t(packet->WriteSize()))
		{
			_sendQueue.pop();
			_sendOffset = 0;
		}
		OnSend(n);
	}
}
