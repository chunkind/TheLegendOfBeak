#include "pch.h"
#include <iostream>
#include <thread>
#include <vector>
using namespace std;
#include <atomic>
#include <mutex>
#include "ThreadManager.h"
#include "SocketUtils.h"
#include "Listener.h"
#include "Service.h"
#include "GameSession.h"
#include "GameSessionManager.h"
#include "ServerPacketHandler.h"
#include "GameRoom.h"

namespace
{
	atomic<bool> stopRequested = false;

	BOOL WINAPI RequestStop(DWORD event)
	{
		if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT)
			return FALSE;
		stopRequested.store(true);
		return TRUE;
	}
}

int main()
{
	SocketUtils::Init();
	GRoom->Init();

	ServerServiceRef service = make_shared<ServerService>(
		NetAddress(L"127.0.0.1", 8989),
		make_shared<IocpCore>(),
		[]() { return make_shared<GameSession>(); },
		100);

	::SetConsoleCtrlHandler(RequestStop, TRUE);
	const bool started = service->Start();
	while (started && !stopRequested.load())
	{
		service->GetIocpCore()->Dispatch(10);
		GRoom->Update();
	}

	GThreadManager->Join();
	service->CloseService();
	service.reset();
	GRoom.reset();
	::SetConsoleCtrlHandler(RequestStop, FALSE);

	// 윈속 종료
	SocketUtils::Clear();
	google::protobuf::ShutdownProtobufLibrary();
	return started ? 0 : 1;
}