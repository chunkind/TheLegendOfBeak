#include "pch.h"
#include "GameSessionManager.h"
#include "GameSession.h"

GameSessionManager GSessionManager;

void GameSessionManager::Add(GameSessionRef session)
{
	WRITE_LOCK;
	_sessions.insert(session);
}

void GameSessionManager::Remove(GameSessionRef session)
{
	WRITE_LOCK;
	_sessions.erase(session);
}

void GameSessionManager::Broadcast(SendBufferRef sendBuffer)
{
	vector<GameSessionRef> recipients;
	{
		WRITE_LOCK;
		recipients.assign(_sessions.begin(), _sessions.end());
	}

	// A synchronous send error may call Remove, which also takes this lock.
	for (const auto& session : recipients)
		session->Send(sendBuffer);
}