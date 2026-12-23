#include "pch.h"
#include "GameSession.h"
#include "GameSessionManager.h"
#include "ServerPacketHandler.h"
#include "GameRoom.h"
#include "GameWorld.h"
#include "CharacterStore.h"
#include "../../Common/PlayerStats.h"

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

	const auto record = CharacterStore::Load(request.profile_id(), character, CharacterStore::Access::Preview);
	if (record.status == CharacterStore::Status::InvalidProfile) return;

	Protocol::S_CharacterPreview preview;
	preview.set_character(character);
	if (record.status != CharacterStore::Status::Unavailable)
	{
		// An empty snapshot is a new character with zero XP and no equipment.
		preview.set_available(true);
		preview.set_level(PlayerStats::LevelFromExperience(record.data.experience()));
		preview.set_weapon(record.data.weapon());
		preview.set_top(record.data.top());
		preview.set_bottom(record.data.bottom());
	}
	_previewed[character] = true;
	Send(ServerPacketHandler::MakeSendBuffer(preview, S_CharacterPreview));
}

void GameSession::EnterGame(const Protocol::C_EnterGame& request)
{
	if (!IsConnected() || _entered) return;
	_entered = true;
	GameWorld::Enter(GetSessionRef(), request);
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
	if (header->id == UnityBridge::Hello && !_entered)
	{
		_entered = true;
		unity.Enter(GetSessionRef(), buffer, len);
		return;
	}
	if (unity.active && header->id != C_World && header->id != C_DebugWorld)
	{
		unity.Receive(GetSessionRef(), buffer, len);
		return;
	}
	if (header->id >= UnityBridge::Hello) return;

	ServerPacketHandler::HandlePacket(static_pointer_cast<GameSession>(shared_from_this()), buffer, len);
}

void GameSession::OnSend(int32 len)
{
	//cout << "OnSend Len = " << len << endl;
}
