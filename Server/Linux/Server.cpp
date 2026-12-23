#include "pch.h"
#include "GameSession.h"
#include "GameWorld.h"
#include <csignal>
#include <poll.h>
#include <unistd.h>
#include <netinet/tcp.h>

namespace
{
	volatile std::sig_atomic_t stopRequested = 0;
	void RequestStop(int) { stopRequested = 1; }

	int Run(int listener)
	{
		vector<GameSessionRef> clients;
		vector<pollfd> events;
		// 월드가 사라지기 전에 퇴장 처리와 마지막 위치 저장을 끝낸다.
		auto detach = [&] {
			erase_if(clients, [](auto& client) {
				if (client->IsConnected()) return false;
				client->OnDisconnected();
				return true;
			});
		};
		int result = 0;
		while (!stopRequested)
		{
			events.clear();
			events.push_back({listener, POLLIN, 0});
			for (auto& client : clients)
			{
				short mask = POLLIN;
				if (client->Pending()) mask |= POLLOUT;
				events.push_back({client->GetSocket(), mask, 0});
			}
			if (::poll(events.data(), events.size(), 10) < 0)
			{
				if (errno == EINTR) continue;
				perror("poll");
				result = 1;
				break;
			}
			for (size_t i = 0; i < clients.size(); ++i)
			{
				auto& client = clients[i];
				auto flags = events[i + 1].revents;
				if (flags & POLLIN) client->ProcessRecv();
				if (flags & (POLLERR | POLLHUP | POLLNVAL)) client->Disconnect(L"Closed");
			}
			if (events.front().revents & POLLIN)
			{
				sockaddr_in peer{};
				socklen_t size = sizeof(peer);
				int fd = ::accept4(listener, reinterpret_cast<sockaddr*>(&peer), &size, SOCK_NONBLOCK | SOCK_CLOEXEC);
				if (fd >= 0)
				{
					if (clients.size() >= 100) ::close(fd);
					else
					{
						int yes = 1;
						setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
						clients.emplace_back(make_shared<GameSession>())->ProcessConnect(fd, peer);
					}
				}
			}
			// 월드 갱신 도중에는 세션 제거로 순회 중인 목록을 변경하지 않는다.
			detach();
			GameWorld::UpdateAll();
			for (auto& client : clients) client->ProcessSend();
			detach();
		}
		for (auto& client : clients)
		{
			client->Disconnect(L"Shutdown");
			client->OnDisconnected();
		}
		GameWorld::Clear();
		return result;
	}
}

int main(int argc, char** argv)
{
	string address = "127.0.0.1";
	if (argc == 2 && string_view(argv[1]).starts_with("--bind=")) address = argv[1] + 7;
	else if (argc != 1) return 1;
	sockaddr_in local{};
	local.sin_family = AF_INET;
	local.sin_port = htons(8989);
	if (inet_pton(AF_INET, address.c_str(), &local.sin_addr) != 1 || (ntohl(local.sin_addr.s_addr) >> 24) >= 224)
	{
		cerr << "Usage: beak-server [--bind=local-ipv4]\n";
		return 1;
	}
	try
	{
		VillageMap::Data();
		VillageMap::BedOffset();
	}
	catch (const exception& error)
	{
		cerr << "Map initialization failed: " << error.what() << endl;
		return 1;
	}
	int listener = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	int yes = 1;
	if (listener < 0 || setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) ||
		::bind(listener, reinterpret_cast<sockaddr*>(&local), sizeof(local)) || ::listen(listener, 100))
	{
		perror("listen");
		return 1;
	}
	std::signal(SIGINT, RequestStop);
	std::signal(SIGTERM, RequestStop);
	cout << "Listening on " << address << ":8989" << endl;
	int result = Run(listener);
	::close(listener);
	return result;
}
