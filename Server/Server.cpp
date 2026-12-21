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
#include "WorldClock.h"
#include "WorldWeather.h"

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
	try
	{
		for (const auto& info : VillageMap::Data().maps)
		{
			auto room = make_shared<GameRoom>(info.id);
			room->Init();
			GRooms.emplace(info.id, room);
		}
	}
	catch (const std::exception& error)
	{
		cerr << "Map initialization failed (" << error.what() << ")" << endl;
		GRooms.clear();
		SocketUtils::Clear();
		return 1;
	}

	ServerServiceRef service = make_shared<ServerService>(
		NetAddress(L"127.0.0.1", 8989),
		make_shared<IocpCore>(),
		[]() { return make_shared<GameSession>(); },
		100);

	::SetConsoleCtrlHandler(RequestStop, TRUE);
	const bool started = service->Start();
	if (started)
		WorldClock::SummerStartDay();
	while (started && !stopRequested.load())
	{
		WorldWeather::Update();
		service->GetIocpCore()->Dispatch(10);
		for (const auto& entry : GRooms)
			entry.second->Update();
	}

	GThreadManager->Join();
	service->CloseService();
	service.reset();
	GRooms.clear();
	::SetConsoleCtrlHandler(RequestStop, FALSE);

	// 윈속 종료
	SocketUtils::Clear();
	google::protobuf::ShutdownProtobufLibrary();
	return started ? 0 : 1;
}