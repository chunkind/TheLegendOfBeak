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
#include "GameWorld.h"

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

int wmain(int argc, wchar_t** argv)
{
	std::wstring address = L"127.0.0.1";
	if (argc > 1)
	{
		const std::wstring option = argv[1];
		IN_ADDR parsed{};
		if (argc != 2 || option.compare(0, 7, L"--bind=") != 0 ||
			::InetPtonW(AF_INET, option.c_str() + 7, &parsed) != 1 ||
			parsed.S_un.S_un_b.s_b1 == 0 || parsed.S_un.S_un_b.s_b1 >= 224)
		{
			cerr << "Usage: Server.exe [--bind=local-ipv4]" << endl;
			return 1;
		}
		address = option.substr(7);
	}

	SocketUtils::Init();
	try
	{
		// Validate shared configuration once. Dynamic rooms belong to owners.
		VillageMap::Data();
		VillageMap::BedOffset();
	}
	catch (const std::exception& error)
	{
		cerr << "Map initialization failed (" << error.what() << ")" << endl;
		SocketUtils::Clear();
		return 1;
	}

	ServerServiceRef service = make_shared<ServerService>(
		NetAddress(address, 8989),
		make_shared<IocpCore>(),
		[]() { return make_shared<GameSession>(); },
		100);

	::SetConsoleCtrlHandler(RequestStop, TRUE);
	const bool started = service->Start();
	if (started)
		wcout << L"Listening on " << address << L":8989" << endl;
	while (started && !stopRequested.load())
	{
		service->GetIocpCore()->Dispatch(10);
		GameWorld::UpdateAll();
	}

	GThreadManager->Join();
	service->CloseService();
	service.reset();
	GameWorld::Clear();
	::SetConsoleCtrlHandler(RequestStop, FALSE);

	// 윈속 종료
	SocketUtils::Clear();
	google::protobuf::ShutdownProtobufLibrary();
	return started ? 0 : 1;
}