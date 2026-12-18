#include "pch.h"
#include "NetMgr.h"
#include "Service.h"
#include "ThreadManager.h"
#include "ServerSession.h"
#include "Core.h"

NetMgr::NetMgr()
{

}

NetMgr::~NetMgr()
{
	Clear();
}

void NetMgr::Clear()
{
	if (_service)
		_service->CloseService();
	_session.reset();
	_sendQueue = {};

	if (_service)
	{
		_service.reset();
		SocketUtils::Clear();
	}
}

void NetMgr::Init()
{
	Clear();
	SocketUtils::Init();

	_service = make_shared<ClientService>(
		NetAddress(L"127.0.0.1", 8989),
		//NetAddress(L"211.58.26.46", 8989),
		make_shared<IocpCore>(),
		[=]() { return CreateSession(); },
		1);

	if (!_service->Start())
		Clear();
}

void NetMgr::Update()
{
	if (!_service)
		return;

	_service->GetIocpCore()->Dispatch(0);

	SyncToServer();
}

void NetMgr::SyncToServer()
{
	if (!_session)
		return;

	if (_sendQueue.empty())
		return;

	while (!_sendQueue.empty())
	{
		SendBufferRef sendBuff = _sendQueue.front();
		_sendQueue.pop();

		_session->Send(sendBuff);
	}
}

ServerSessionRef NetMgr::CreateSession()
{
	return _session = make_shared<ServerSession>();
}

void NetMgr::RegisterPacket(SendBufferRef sendBuffer)
{
	if (_session && _session->IsConnected() && sendBuffer)
		_sendQueue.push(sendBuffer);
}
