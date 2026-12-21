#include "pch.h"
#include "GameSession.h"
#include "GameSessionManager.h"
#include "ServerPacketHandler.h"
#include "GameRoom.h"
#include "Player.h"

void GameSession::OnConnected()
{
	GSessionManager.Add(static_pointer_cast<GameSession>(shared_from_this()));

	Send(ServerPacketHandler::Make_S_EnterGame());
}

void GameSession::PreviewCharacter(const Protocol::C_CharacterPreview& request)
{
	const auto character = request.character();
	if (!IsConnected() || _entered || !Protocol::PlayerCharacter_IsValid(character) || _previewed[character])
		return;

	Protocol::S_CharacterPreview preview;
	if (!Player::ReadPreview(request, preview)) return;
	_previewed[character] = true;
	Send(ServerPacketHandler::MakeSendBuffer(preview, S_CharacterPreview));
}

void GameSession::EnterGame(const Protocol::C_EnterGame& request)
{
	if (!IsConnected() || _entered) return;
	_entered = true;
	GRooms.at(VillageMap::Data().startMap)->EnterRoom(GetSessionRef(), request);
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
