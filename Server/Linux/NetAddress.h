#pragma once
#include <netinet/in.h>

class NetAddress
{
public:
	NetAddress() = default;
	NetAddress(sockaddr_in sockAddr) : _sockAddr(sockAddr) {}
	sockaddr_in GetSockAddr() const { return _sockAddr; }

private:
	sockaddr_in _sockAddr{};
};
