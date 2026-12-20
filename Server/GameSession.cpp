#include "pch.h"
#include "GameSession.h"
#include "GameSessionManager.h"
#include "ServerPacketHandler.h"
#include "GameRoom.h"

void GameSession::OnConnected()
{
	GSessionManager.Add(static_pointer_cast<GameSession>(shared_from_this()));

	Send(ServerPacketHandler::Make_S_EnterGame());
}

void GameSession::EnterGame(const std::string& profileId)
{
	if (!IsConnected() || _entered) return;
	_entered = true;
	GRooms.at(VillageMap::Data().startMap)->EnterRoom(GetSessionRef(), profileId);
}

void GameSession::OnDisconnected()
{
	GSessionManager.Remove(static_pointer_cast<GameSession>(shared_from_this()));

	// 방에서 퇴장
	if (auto room = gameRoom.lock())
		room->LeaveRoom(GetSessionRef());
}

void GameSession::OnRecvPacket(BYTE* buffer, int32 len)
{
	PacketHeader* header = (PacketHeader*)buffer;
	cout << "Recv Packet - ID: " << header->id << ", Size: " << header->size << endl;

	ServerPacketHandler::HandlePacket(static_pointer_cast<GameSession>(shared_from_this()), buffer, len);
}

void GameSession::OnSend(int32 len)
{
	//cout << "OnSend Len = " << len << endl;
}
