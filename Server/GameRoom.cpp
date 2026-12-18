#include "pch.h"
#include "GameRoom.h"
#include "Player.h"
#include "Monster.h"
#include "GameSession.h"
#include "CoreUtil.h"
#include "EventTrigger.h"
#include "../Common/VillageMap.h"

GameRoomRef GRoom = make_shared<GameRoom>();

GameRoom::GameRoom()
{

}

GameRoom::~GameRoom()
{
}

void GameRoom::Init()
{
	_tilemap.LoadFile(VillageMap::ResourceRoot() + VillageMap::CollisionFile);
	_tilemap.SetTileSize(VillageMap::CellSize);

	for (int32 i = 0; i < 100; ++i)
	{
		Vec2Int pos = GetRandomEmptyCellPos();

		MonsterRef monster = GameObject::CreateMonster();
		monster->info.set_posx(pos.x);
		monster->info.set_posy(pos.y);
		//monster->info.set_posx(15);
		//monster->info.set_posy(15);
		AddObject(monster);
	}

	// 이벤트
	EventTriggerRef event = GameObject::CreateEventTrigger();
	event->SetCellPos({ VillageMap::MerchantX, VillageMap::MerchantY + 1 });
	AddObject(event);
}

void GameRoom::Update()
{
	for (auto& item : _players)
	{
		item.second->Update();
	}

	for (auto& item : _monsters)
	{
		item.second->Update();
	}

	for (auto& item : _eventTrigger)
	{
		item.second->Update();
	}
}

void GameRoom::EnterRoom(GameSessionRef session)
{
	PlayerRef player = GameObject::CreatePlayer();

	// 양방향 연결을 설정
	session->gameRoom = GetRoomRef();
	session->player = player;
	player->session = session;

	// Market crossroads, outside the monster zone.
	player->SetCellPos({ 23, 26 });

	// 플레이어 클라에게 본인을 알려주기
	{
		SendBufferRef sendBuffer = ServerPacketHandler::Make_S_MyPlayer(player->info);
		session->Send(sendBuffer);
	}
	// 모든 오브젝트 정보 전송
	{
		Protocol::S_AddObject pkt;

		for (auto& item : _players)
		{
			Protocol::ObjectInfo* info = pkt.add_objects();
			*info = item.second->info;
		}

		for (auto& item : _monsters)
		{
			Protocol::ObjectInfo* info = pkt.add_objects();
			*info = item.second->info;
		}

		for (auto& item : _eventTrigger)
		{
			Protocol::ObjectInfo* info = pkt.add_objects();
			*info = item.second->info;
		}

		SendBufferRef sendBuffer = ServerPacketHandler::Make_S_AddObject(pkt);
		session->Send(sendBuffer);
	}

	// An immediate send error may have disconnected this player during entry.
	if (session->IsConnected())
		AddObject(player);
}

void GameRoom::LeaveRoom(GameSessionRef session)
{
	if (session == nullptr)
		return;
	if (session->player.lock() == nullptr)
		return;

	uint64 id = session->player.lock()->info.objectid();
	RemoveObject(id);
}

GameObjectRef GameRoom::FindObject(uint64 id)
{
	{
		auto findIt = _players.find(id);
		if (findIt != _players.end())
			return findIt->second;
	}
	{
		auto findIt = _monsters.find(id);
		if (findIt != _monsters.end())
			return findIt->second;
	}
	{
		auto findIt = _eventTrigger.find(id);
		if (findIt != _eventTrigger.end())
			return findIt->second;
	}

	return nullptr;
}

void GameRoom::Handle_C_Move(GameSessionRef session, const Protocol::C_Move& pkt)
{
	PlayerRef player = session->player.lock();
	if (!player || player->info.objectid() != pkt.info().objectid())
		return;

	const Vec2Int from = player->GetCellPos();
	const Vec2Int to{ pkt.info().posx(), pkt.info().posy() };
	const Tile* tile = _tilemap.GetTileAt(to);
	if (!tile || tile->value == 1 ||
		(to.x == VillageMap::MerchantX && to.y == VillageMap::MerchantY) ||
		abs(to.x - from.x) + abs(to.y - from.y) > 1)
	{
		// Only rejected predictions need a position update on the sending client.
		session->Send(ServerPacketHandler::Make_S_Move(player->info));
		return;
	}

	player->info.set_state(pkt.info().state());
	player->info.set_dir(pkt.info().dir());
	player->SetCellPos(to);
	auto move = ServerPacketHandler::Make_S_Move(player->info);
	Broadcast(move, session);
}

void GameRoom::Handle_C_Attack(Protocol::C_Attack& pkt)
{
	uint64 objectId = pkt.info().objectid();
	uint64 targetId = pkt.info().targetid();
	int32 damage = pkt.info().damege();

	GameObjectRef gameObject = FindObject(objectId);
	GameObjectRef targetObject = FindObject(targetId);

	if (gameObject == nullptr || targetObject == nullptr)
		return;

	Vec2Int frontPos = gameObject->GetFrontCellPos();
	//if (frontPos == targetObject->GetCellPos()) {
		int32 mhp = targetObject->info.hp() - damage;

		if (mhp <= 0)
		{
			uint64 id = targetObject->info.objectid();
			Protocol::S_RemoveObject bpkt;
			bpkt.add_ids(id);
			RemoveObject(id);
			SendBufferRef sendBuffer = ServerPacketHandler::Make_S_RemoveObject(bpkt);
			Broadcast(sendBuffer);
		}
		else
		{
			targetObject->info.set_hp(mhp);
			SendBufferRef sendBuffer = ServerPacketHandler::Make_S_Attack(targetObject->info);
			Broadcast(sendBuffer);
		}
	//}
}

void GameRoom::Handle_C_RemoveObject(Protocol::C_RemoveObject& pkt)
{
	Protocol::S_RemoveObject bpkt;

	const int32 size = pkt.ids_size();
	for (int32 i = 0; i < size; i++)
	{
		uint64 id = pkt.ids(i);
		bpkt.add_ids(id);
		RemoveObject(id);
	}

	SendBufferRef sendBuffer = ServerPacketHandler::Make_S_RemoveObject(bpkt);
	Broadcast(sendBuffer);
}

void GameRoom::Handle_C_Attack_Arrow(Protocol::C_Attack_Arrow& pkt)
{
	Protocol::S_Attack_Arrow bpkt;

	uint64 objectId = pkt.info().objectid();
	uint64 targetId = pkt.info().targetid();
	int32 damage = pkt.info().damege();
	bool hitFlag = true;

	GameObjectRef gameObject = FindObject(objectId);
	GameObjectRef targetObject = FindObject(targetId);

	if (gameObject == nullptr || targetObject == nullptr)
		hitFlag = false;
	else if (targetObject->info.hp() <= 0)
		hitFlag = false;

	bpkt.mutable_info()->CopyFrom(pkt.info());
	bpkt.mutable_info()->set_hitflag(hitFlag);
	SendBufferRef sendBuffer = ServerPacketHandler::Make_S_Attack_Arrow(bpkt);
	Broadcast(sendBuffer);
}

void GameRoom::Handle_C_ObjectWeaponChange(Protocol::A_ObjectWeaponChange& pkt)
{
	//Protocol::A_ObjectWeaponChange bpkt;

	uint64 objectId = pkt.objectid();
	Protocol::OBJECT_WEAPON_TYPE weaponType = pkt.state();

	SendBufferRef sendBuffer = ServerPacketHandler::Make_S_ObjectWeaponChange(objectId, weaponType);
	Broadcast(sendBuffer);
}

namespace
{
	// 상점 판매 가격 (서버가 기준). 0 이하면 판매하지 않는 아이템
	int32 GetItemPrice(Protocol::ITEM_TYPE itemType)
	{
		switch (itemType)
		{
		case Protocol::ITEM_TYPE_HP_POTION:	return 50;
		case Protocol::ITEM_TYPE_MP_POTION:	return 50;
		default:							return 0;
		}
	}
}

void GameRoom::Handle_C_Buy(GameSessionRef session, Protocol::C_Buy& pkt)
{
	PlayerRef player = session->player.lock();
	if (player == nullptr)
		return;

	const Protocol::ITEM_TYPE itemType = pkt.itemtype();
	const int32 price = GetItemPrice(itemType);
	const int32 money = player->info.money();

	bool success = false;
	if (price > 0 && money >= price)
	{
		player->info.set_money(money - price);
		success = true;
		// TODO: 인벤토리에 아이템 지급
	}

	// 구매 결과는 요청한 플레이어에게만
	SendBufferRef sendBuffer = ServerPacketHandler::Make_S_Buy(success, itemType, player->info.money());
	session->Send(sendBuffer);
}

void GameRoom::AddObject(GameObjectRef gameObject)
{
	uint64 id = gameObject->info.objectid();

	auto objectType = gameObject->info.objecttype();

	switch (objectType)
	{
	case Protocol::OBJECT_TYPE_PLAYER:
		_players[id] = static_pointer_cast<Player>(gameObject);
		break;
	case Protocol::OBJECT_TYPE_MONSTER:
		_monsters[id] = static_pointer_cast<Monster>(gameObject);
		break;
	case Protocol::OBJECT_TYPE_EVENT:
		_eventTrigger[id] = static_pointer_cast<EventTrigger>(gameObject);
		break;
	default:
		return;
	}

	gameObject->room = GetRoomRef();

	// 타겟 오브젝트 정보 전송
	{
		Protocol::S_AddObject pkt;

		Protocol::ObjectInfo* info = pkt.add_objects();
		*info = gameObject->info;

		SendBufferRef sendBuffer = ServerPacketHandler::Make_S_AddObject(pkt);
		Broadcast(sendBuffer);
	}
}

void GameRoom::RemoveObject(uint64 id)
{
	GameObjectRef gameObject = FindObject(id);
	if (gameObject == nullptr)
		return;

	switch (gameObject->info.objecttype())
	{
	case Protocol::OBJECT_TYPE_PLAYER:
		_players.erase(id);
		break;
	case Protocol::OBJECT_TYPE_MONSTER:
		_monsters.erase(id);
		break;
	case Protocol::OBJECT_TYPE_EVENT:
		_eventTrigger.erase(id);
		break;
	default:
		return;
	}

	gameObject->room.reset();

	// 오브젝트 제거 전송
	{
		Protocol::S_RemoveObject pkt;
		pkt.add_ids(id);

		SendBufferRef sendBuffer = ServerPacketHandler::Make_S_RemoveObject(pkt);
		Broadcast(sendBuffer);
	}
}

void GameRoom::Broadcast(SendBufferRef& sendBuffer, GameSessionRef except)
{
	// Send can synchronously disconnect a player and remove it from _players.
	vector<GameSessionRef> recipients;
	recipients.reserve(_players.size());
	for (const auto& item : _players)
	{
		if (item.second->session != except)
			recipients.push_back(item.second->session);
	}

	for (const auto& session : recipients)
		session->Send(sendBuffer);
}

PlayerRef GameRoom::FindClosestPlayer(Vec2Int pos)
{
	float best = FLT_MAX;
	PlayerRef ret = nullptr;

	for (auto& item : _players)
	{
		PlayerRef player = item.second;
		if (player)
		{
			Vec2Int dir = pos - player->GetCellPos();
			float dist = dir.LengthSquared();
			if (dist < best)
			{
				best = dist;
				ret = player;
			}
		}
	}

	return ret;
}

bool GameRoom::FindPath(Vec2Int src, Vec2Int dest, vector<Vec2Int>& path, int32 maxDepth /*= 10*/)
{
	int32 depth = abs(src.y - dest.y) + abs(src.x - dest.x);
	if (depth >= maxDepth)
		return false;

	priority_queue<PQNode, vector<PQNode>, greater<PQNode>> pq;
	map<Vec2Int, int32> best;
	map<Vec2Int, Vec2Int> parent;

	// 초기값
	{
		int32 cost = abs(dest.y - src.y) + abs(dest.x - src.x);

		pq.push(PQNode(cost, src));
		best[src] = cost;
		parent[src] = src;
	}

	Vec2Int front[4] =
	{
		{0, -1},
		{0, 1},
		{-1, 0},
		{1, 0},
	};

	bool found = false;

	while (pq.empty() == false)
	{
		// 제일 좋은 후보를 찾는다
		PQNode node = pq.top();
		pq.pop();

		// 더 짧은 경로를 뒤늦게 찾았다면 스킵
		if (best[node.pos] < node.cost)
			continue;

		// 목적지에 도착했으면 바로 종료
		if (node.pos == dest)
		{
			found = true;
			break;
		}

		// 방문
		for (int32 dir = 0; dir < 4; dir++)
		{
			Vec2Int nextPos = node.pos + front[dir];

			if (CanGo(nextPos) == false)
				continue;

			int32 depth = abs(src.y - nextPos.y) + abs(src.x - nextPos.x);
			if (depth >= maxDepth)
				continue;

			int32 cost = abs(dest.y - nextPos.y) + abs(dest.x - nextPos.x);
			int32 bestValue = best[nextPos];
			if (bestValue != 0)
			{
				// 다른 경로에서 더 빠른 길을 찾았으면 스킵
				if (bestValue <= cost)
					continue;
			}

			// 예약 진행
			best[nextPos] = cost;
			pq.push(PQNode(cost, nextPos));
			parent[nextPos] = node.pos;
		}
	}

	if (found == false)
	{
		float bestScore = FLT_MAX;

		for (auto& item : best)
		{
			Vec2Int pos = item.first;
			int32 score = item.second;

			// 동점이라면, 시작 위치에서 가장 덜 이동하는 방향으로
			if (bestScore == score)
			{
				int32 dist1 = abs(dest.x - src.x) + abs(dest.y - src.y);
				int32 dist2 = abs(pos.x - src.x) + abs(pos.y - src.y);
				if (dist1 > dist2)
					dest = pos;
			}
			else if (bestScore > score)
			{
				dest = pos;
				bestScore = score;
			}
		}
	}

	path.clear();
	Vec2Int pos = dest;

	while (true)
	{
		path.push_back(pos);

		// 시작점
		if (pos == parent[pos])
			break;

		pos = parent[pos];
	}

	std::reverse(path.begin(), path.end());
	return true;
}

bool GameRoom::CanGo(Vec2Int cellPos)
{
	// Monster navigation and spawning avoid the market. Player terrain does not.
	if (cellPos.x <= 48 && cellPos.y <= 32)
		return false;

	Tile* tile = _tilemap.GetTileAt(cellPos);
	if (tile == nullptr)
		return false;

	// 오브젝트 충돌?
	if (GetGameObjectAt(cellPos) != nullptr)
		return false;

	return tile->value != 1;
}

Vec2Int GameRoom::GetRandomEmptyCellPos()
{
	Vec2Int ret = { -1, -1 };

	Vec2Int size = _tilemap.GetMapSize();

	// 몇 번 시도?
	while (true)
	{
		int32 x = rand() % size.x;
		int32 y = rand() % size.y;
		Vec2Int cellPos{ x, y };

		// Keep bridge decks, entrances and enclosed yards clear at spawn.
		// These cells remain walkable during play.
		auto inside = [x, y](int left, int top, int right, int bottom)
		{
			return x >= left && x <= right && y >= top && y <= bottom;
		};
		if (inside(21, 30, 26, 39) || inside(46, 24, 53, 29) || inside(46, 74, 53, 79) ||
			inside(53, 29, 80, 51) || inside(63, 8, 88, 24) || // tavern, magistrate
			inside(8, 43, 21, 55) || inside(34, 38, 43, 50) || // west house, mill
			inside(56, 58, 69, 70) || inside(80, 56, 91, 66))  // south and east houses
			continue;

		if (CanGo(cellPos))
			return cellPos;
	}
}

GameObjectRef GameRoom::GetGameObjectAt(Vec2Int cellPos)
{
	for (auto& item : _players)
	{
		if (item.second->GetCellPos() == cellPos)
			return item.second;
	}

	for (auto& item : _monsters)
	{
		if (item.second->GetCellPos() == cellPos)
			return item.second;
	}

	return nullptr;
}
