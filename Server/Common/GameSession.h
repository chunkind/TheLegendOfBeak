#pragma once
#include "Session.h"
#include "UnityBridge.h"

class GameSession : public PacketSession
{
public:
	~GameSession()
	{
		cout << "~GameSession" << endl;
	}

	virtual void OnConnected() override;
	virtual void OnDisconnected() override;
	virtual void OnRecvPacket(BYTE* buffer, int32 len) override;
	virtual void OnSend(int32 len) override;

	void PreviewCharacter(const Protocol::C_CharacterPreview& request);
	void EnterGame(const Protocol::C_EnterGame& request);
	GameSessionRef GetSessionRef() { return static_pointer_cast<GameSession>(shared_from_this()); }

public:
	UnityBridge unity;
	weak_ptr<GameRoom> gameRoom;
	weak_ptr<Player> player;

private:
	bool _previewed[Protocol::PlayerCharacter_ARRAYSIZE]{};
	bool _entered = false;
};