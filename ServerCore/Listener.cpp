#include "pch.h"
#include "Listener.h"
#include "SocketUtils.h"
#include "IocpEvent.h"
#include "Session.h"
#include "Service.h"

/*--------------
	Listener
---------------*/

Listener::~Listener()
{
	CloseSocket();
}

bool Listener::StartAccept(ServerServiceRef service)
{
	if (!service)
		return false;
	_service = service;

	_socket = SocketUtils::CreateSocket();
	if (_socket == INVALID_SOCKET)
		return false;

	if (service->GetIocpCore()->Register(shared_from_this()) == false)
		return false;

	if (SocketUtils::SetReuseAddress(_socket, true) == false)
		return false;

	if (SocketUtils::SetLinger(_socket, 0, 0) == false)
		return false;

	if (SocketUtils::Bind(_socket, service->GetNetAddress()) == false)
		return false;

	if (SocketUtils::Listen(_socket) == false)
		return false;

	const int32 acceptCount = service->GetMaxSessionCount();
	for (int32 i = 0; i < acceptCount; i++)
	{
		_acceptEvents.push_back(make_unique<IocpEvent>(EventType::Accept));
		if (!RegisterAccept(_acceptEvents.back().get()))
			return false;
	}

	return true;
}

void Listener::CloseSocket()
{
	SocketUtils::Close(_socket);
}

HANDLE Listener::GetHandle()
{
	return reinterpret_cast<HANDLE>(_socket);
}

void Listener::Dispatch(IocpEvent* acceptEvent, int32 numOfBytes)
{
	assert(acceptEvent->type == EventType::Accept);
	if (_socket == INVALID_SOCKET)
	{
		acceptEvent->session.reset();
		return;
	}

	if (numOfBytes != SOCKET_ERROR)
		ProcessAccept(acceptEvent);
	else
		acceptEvent->session.reset();

	// Retry only on a completion. Never recurse on a synchronous AcceptEx error.
	if (!RegisterAccept(acceptEvent))
		cerr << "Could not register accept" << endl;
}

bool Listener::RegisterAccept(IocpEvent* acceptEvent)
{
	auto service = _service.lock();
	if (!service || _socket == INVALID_SOCKET)
		return false;

	auto session = service->CreateSession();
	if (!session)
		return false;

	acceptEvent->session = session;
	service->GetIocpCore()->BeginIo(*acceptEvent, shared_from_this());

	DWORD bytesReceived = 0;
	if (false == SocketUtils::AcceptEx(_socket, session->GetSocket(), session->_recvBuffer.WritePos(), 0, sizeof(SOCKADDR_IN) + 16, sizeof(SOCKADDR_IN) + 16, OUT & bytesReceived, static_cast<LPOVERLAPPED>(acceptEvent)))
	{
		const int32 errorCode = ::WSAGetLastError();
		if (errorCode != WSA_IO_PENDING)
		{
			service->GetIocpCore()->CancelIo(*acceptEvent);
			acceptEvent->session.reset();
			return false;
		}
	}
	return true;
}

void Listener::ProcessAccept(IocpEvent* acceptEvent)
{
	SessionRef session = std::move(acceptEvent->session);

	if (false == SocketUtils::SetUpdateAcceptSocket(session->GetSocket(), _socket))
	{
		return;
	}

	SOCKADDR_IN sockAddress;
	int32 sizeOfSockAddr = sizeof(sockAddress);
	if (SOCKET_ERROR == ::getpeername(session->GetSocket(), OUT reinterpret_cast<SOCKADDR*>(&sockAddress), &sizeOfSockAddr))
	{
		return;
	}

	cout << "Client Connected!" << endl;

	session->SetNetAddress(NetAddress(sockAddress));
	session->ProcessConnect();
}
