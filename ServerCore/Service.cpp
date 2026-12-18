#include "pch.h"
#include "Service.h"
#include "Session.h"
#include "Listener.h"

/*-------------
	Service
--------------*/

Service::Service(ServiceType type, NetAddress address, IocpCoreRef core, SessionFactory factory, int32 maxSessionCount)
	: _type(type), _netAddress(address), _iocpCore(core), _sessionFactory(factory), _maxSessionCount(maxSessionCount)
{

}

Service::~Service()
{
}

void Service::CloseService()
{
	// Stop producers first. Disconnect callbacks can remove sessions from the set.
	const auto sessions = _sessions;
	for (const SessionRef& session : sessions)
		session->CloseSocket();

	_iocpCore->Drain();
}

SessionRef Service::CreateSession()
{
	SessionRef session = _sessionFactory();
	if (!session || session->GetSocket() == INVALID_SOCKET)
		return nullptr;
	session->SetService(shared_from_this());

	if (_iocpCore->Register(session) == false)
		return nullptr;

	return session;
}

void Service::AddSession(SessionRef session)
{
	WRITE_LOCK;
	_sessionCount++;
	_sessions.insert(session);
}

void Service::ReleaseSession(SessionRef session)
{
	WRITE_LOCK;
	size_t eraseCount = _sessions.erase(session);
	assert(eraseCount != 0);
	_sessionCount--;
}

/*-----------------
	ClientService
------------------*/

ClientService::ClientService(NetAddress targetAddress, IocpCoreRef core, SessionFactory factory, int32 maxSessionCount)
	: Service(ServiceType::Client, targetAddress, core, factory, maxSessionCount)
{
}

bool ClientService::Start()
{
	if (CanStart() == false)
		return false;

	const int32 sessionCount = GetMaxSessionCount();
	for (int32 i = 0; i < sessionCount; i++)
	{
		SessionRef session = CreateSession();
		if (!session || !session->Connect())
		{
			CloseService();
			return false;
		}
		_clients.push_back(session);
	}

	return true;
}

void ClientService::CloseService()
{
	// Pending ConnectEx operations are not in the connected session set yet.
	for (auto& client : _clients)
		if (auto session = client.lock())
			session->CloseSocket();

	_clients.clear();
	Service::CloseService();
}

ServerService::ServerService(NetAddress address, IocpCoreRef core, SessionFactory factory, int32 maxSessionCount)
	: Service(ServiceType::Server, address, core, factory, maxSessionCount)
{
}

bool ServerService::Start()
{
	if (CanStart() == false)
		return false;

	_listener = make_shared<Listener>();
	if (_listener == nullptr)
		return false;

	ServerServiceRef service = static_pointer_cast<ServerService>(shared_from_this());
	if (!_listener->StartAccept(service))
	{
		CloseService();
		return false;
	}

	return true;
}

void ServerService::CloseService()
{
	if (_listener)
		_listener->CloseSocket();
	Service::CloseService();
	_listener.reset();
}
