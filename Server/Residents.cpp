#include "pch.h"
#include "GameRoom.h"
#include "GameSession.h"
#include "Player.h"
#include <algorithm>
#include <fstream>

namespace
{
	// IDs are placement rows in neuti95_people.txt, including the seated woman.
	constexpr uint32 Ball = 4;
	constexpr uint32 LeftPlayer = 2, RightPlayer = 3, TopPlayer = 5;
	constexpr uint32 Kickers[] = { RightPlayer, TopPlayer, LeftPlayer };

	void SendTalk(GameSessionRef session, uint32 id, bool active, bool busy = false)
	{
		Protocol::S_ResidentTalk result;
		result.set_resident_id(id);
		result.set_active(active);
		result.set_busy(busy);
		session->Send(ServerPacketHandler::MakeSendBuffer(result, S_ResidentTalk));
	}

	Dir RestFacing(uint32 id, Dir last)
	{
		// Look into the pitch between passes, or back at the arcade cabinet.
		switch (id)
		{
		case LeftPlayer: return DIR_RIGHT;
		case RightPlayer: return DIR_LEFT;
		case TopPlayer: return DIR_DOWN;
		case 6: case 7: return DIR_UP; // Spectators
		case VillageMap::GicheolId: case 10: return DIR_UP; // Arcade
		default: return last;
		}
	}

	Dir Facing(Vec2Int from, Vec2Int to)
	{
		if (abs(to.x - from.x) >= abs(to.y - from.y))
			return to.x < from.x ? DIR_LEFT : DIR_RIGHT;
		return to.y < from.y ? DIR_UP : DIR_DOWN;
	}
}

void GameRoom::InitResidents()
{
	const auto now = ::GetTickCount64();
	auto patrol = [&](uint32 id, Vec2Int home, uint32 ms, uint32 delay, std::initializer_list<Stop> stops)
	{
		auto& r = _residents[id];
		r.step.set_id(id);
		r.step.set_x(home.x);
		r.step.set_y(home.y);
		r.step.set_to_x(home.x);
		r.step.set_to_y(home.y);
		r.step.set_dir(RestFacing(id, DIR_DOWN));
		r.walkMs = ms;
		r.ready = now + delay;
		if (id == Ball)
			return;

		// Expand the corners once. Reversing this ring lets walkers yield to a player.
		auto pos = home;
		auto line = [&](Stop end)
		{
			if (pos.x != end.cell.x && pos.y != end.cell.y)
				throw std::runtime_error("Non-axial resident route " + std::to_string(id));
			while (!(pos == end.cell))
			{
				pos.x += (pos.x < end.cell.x) - (pos.x > end.cell.x);
				pos.y += (pos.y < end.cell.y) - (pos.y > end.cell.y);
				r.route.push_back({ pos, 0 });
			}
			r.route.back().pauseMs = end.pauseMs;
		};
		r.route.push_back({ home, 0 });
		for (const auto& stop : stops)
			line(stop);
		line({ home, 0 });
		// A shopkeeper may stay on the same cell and turn to speak.
		if (r.route.size() > 1) r.route.pop_back();
		r.route.front().pauseMs = delay;
	};

	if (!_map.indoorResidents.empty())
	{
		for (const auto& person : _map.indoorResidents)
		{
			const auto wait = static_cast<uint32>(person.pauseMs);
			patrol(person.id, { person.x, person.y }, person.stepMs, wait,
				{ { { person.endX, person.endY }, wait / 2 } });
			_residents.at(person.id).faceFrontAtRest = !VillageMap::IsSchool(_map.id) ||
				person.column < VillageMap::FirstSchoolColumn + VillageMap::TeacherColumns;
		}
		return;
	}

	std::ifstream file(VillageMap::PlacementFile(L"neuti95_people").c_str());
	int x, y, u, v, w, h, px, py;
	vector<Vec2Int> homes;
	while (file >> x >> y >> u >> v >> w >> h >> px >> py)
		homes.emplace_back(x, y);
	if (homes.size() != VillageMap::FirstSchoolResident)
		throw std::runtime_error("Expected 19 Neuti95 placements for the resident routes");

	auto add = [&](uint32 id, uint32 ms, uint32 delay, std::initializer_list<Stop> stops)
	{
		patrol(id, homes.at(id), ms, delay, stops);
	};

	// Milliseconds per tile, pause back at home, then corners and their pauses.
	add(0, 425, 440, { {{25,35},920}, {{25,36},0}, {{16,36},1250}, {{16,35},0} });

	// Three players take turns receiving the ball. The two spectators stay by the gate.
	add(LeftPlayer, 290, 520, { {{41,30},350}, {{41,28},0}, {{43,28},500} });
	add(RightPlayer, 310, 780, { {{50,29},380}, {{50,31},0}, {{48,31},260} });
	add(TopPlayer, 275, 650, { {{46,27},0}, {{46,25},500}, {{44,25},0}, {{44,27},420} });
	add(Ball, 0, 360, {});
	add(6, 470, 1550, { {{46,34},950}, {{46,33},0}, {{49,33},1200} });
	add(7, 490, 2150, { {{52,34},0}, {{52,32},1200}, {{50,32},0} });

	// Paddy paths, the arcade machines, grocery store and bus stop.
	add(8, 620, 1800, { {{73,17},1150}, {{84,17},1600} });
	// The original row stays in the atlas. Do not reserve a second route outdoors.
	if (!VillageMap::HasMap(VillageMap::ArcadeId))
		add(VillageMap::GicheolId, 455, 3300, { {{69,52},0}, {{66,52},850}, {{66,51},0}, {{69,51},0} });
	add(10, 485, 4650, { {{70,51},0}, {{74,51},1150}, {{74,52},0}, {{70,52},0} });
	add(11, 465, 1050, { {{65,50},0}, {{65,53},1000}, {{63,53},0} });
	add(12, 595, 1500, { {{68,65},0}, {{74,65},1450}, {{74,63},0} });

	// Riverside and market square.
	add(13, 435, 760, { {{46,65},0}, {{46,63},1550}, {{41,63},0} });
	add(14, 495, 1350, { {{36,65},950}, {{36,63},0}, {{40,63},1250} });
	add(15, 650, 940, { {{34,59},1250}, {{34,55},0}, {{29,55},1550} });
	add(16, 395, 660, { {{56,55},540}, {{56,53},0}, {{60,53},730} });
	add(17, 405, 1230, { {{66,54},650}, {{66,56},0}, {{62,56},930} });
	add(18, 445, 870, { {{61,58},1200}, {{58,58},0}, {{58,56},0}, {{61,56},560} });
}

bool GameRoom::ResidentCell(Vec2Int cell)
{
	for (const auto& item : _residents)
	{
		const auto& s = item.second.step;
		if (s.id() != Ball && ((cell.x == s.x() && cell.y == s.y()) ||
			(cell.x == s.to_x() && cell.y == s.to_y())))
			return true;
	}
	return false;
}

void GameRoom::SendResidents(GameSessionRef session)
{
	Protocol::S_ResidentSteps pkt;
	pkt.set_map_id(_map.id);
	const auto now = ::GetTickCount64();
	for (const auto& item : _residents)
	{
		const auto& r = item.second;
		auto* step = pkt.add_steps();
		*step = r.step;
		step->set_elapsed_ms(static_cast<uint32>((std::min<uint64>)(now - r.started, step->duration_ms())));
	}
	session->Send(ServerPacketHandler::MakeSendBuffer(pkt, S_ResidentSteps));
}

void GameRoom::Handle_C_ResidentTalk(GameSessionRef session, const Protocol::C_ResidentTalk& pkt)
{
	const auto player = session->player.lock();
	const auto id = pkt.resident_id();
	auto it = _residents.find(id);
	if (!player || session->gameRoom.lock().get() != this ||
		id == Ball || it == _residents.end())
	{
		SendTalk(session, id, false);
		return;
	}

	auto& r = it->second;
	const auto playerId = player->info.objectid();
	if (pkt.close())
	{
		if (r.talker == playerId)
			EndResidentTalk(playerId, false);
		return;
	}

	const auto pos = player->GetCellPos();
	auto& s = r.step;
	// Both ends of a step are reserved. Prefer the closer one, including diagonals.
	auto distance = [&](int x, int y) {
		const int dx = abs(pos.x - x), dy = abs(pos.y - y);
		return (std::max)(dx, dy) == 1 ? dx + dy : 3;
	};
	const int origin = distance(s.x(), s.y());
	const int target = distance(s.to_x(), s.to_y());
	if ((origin == 3 && target == 3) || player->info.hp() <= 0 ||
		player->info.state() == Protocol::OBJECT_STATE_TYPE_DEAD || player->info.resting())
	{
		SendTalk(session, id, false);
		return;
	}

	if (r.talker == playerId)
	{
		SendTalk(session, id, true);
		return;
	}
	if (r.talker || std::any_of(_residents.begin(), _residents.end(),
		[playerId](const auto& entry) { return entry.second.talker == playerId; }))
	{
		SendTalk(session, id, false, true);
		return;
	}

	if (origin < target)
	{
		// A walk advances the route index on departure. Undo it if stopped at the origin.
		const auto n = r.route.size();
		r.index = (r.index + (r.reverse ? 1 : n - 1)) % n;
	}
	const auto cell = r.route[r.index].cell;
	s.set_x(cell.x);
	s.set_y(cell.y);
	s.set_to_x(cell.x);
	s.set_to_y(cell.y);
	s.set_duration_ms(0);
	s.set_dir(Facing(cell, pos));
	r.talker = playerId;
	r.ready = ::GetTickCount64() + 90000;

	// Everyone sees the stationary resident, but only this client opens the dialogue.
	Protocol::S_ResidentSteps update;
	update.set_map_id(_map.id);
	*update.add_steps() = s;
	auto buf = ServerPacketHandler::MakeSendBuffer(update, S_ResidentSteps);
	Broadcast(buf);
	if (session->IsConnected())
		SendTalk(session, id, true);
}

void GameRoom::EndResidentTalk(uint64 playerId, bool notify)
{
	for (auto& item : _residents)
	{
		auto& r = item.second;
		if (r.talker != playerId)
			continue;

		r.talker = 0;
		r.ready = 0;
		_nextResidentUpdate = 0;
		if (notify)
		{
			const auto it = _players.find(playerId);
			if (it != _players.end())
				SendTalk(it->second->session, item.first, false);
		}
		return;
	}
}

void GameRoom::UpdateResidents()
{
	const auto now = ::GetTickCount64();
	_nextResidentUpdate = now + 1000;
	Protocol::S_ResidentSteps pkt;
	pkt.set_map_id(_map.id);
	for (auto& item : _residents)
	{
		auto& r = item.second;
		auto& s = r.step;
		if (r.talker)
		{
			if (now < r.ready)
			{
				_nextResidentUpdate = (std::min)(_nextResidentUpdate, r.ready);
				continue;
			}
			EndResidentTalk(r.talker, true);
		}
		if (r.route.size() == 1)
		{
			if (s.dir() != DIR_DOWN)
			{
				s.set_dir(DIR_DOWN);
				*pkt.add_steps() = s;
			}
			continue;
		}
		const bool walking = s.duration_ms() != 0;
		if (walking && now < r.started + s.duration_ms())
		{
			_nextResidentUpdate = (std::min)(_nextResidentUpdate, r.started + s.duration_ms());
			continue;
		}

		// The destination and origin are reserved only for the duration of the step.
		const Vec2Int pos{ s.to_x(), s.to_y() };
		s.set_x(pos.x);
		s.set_y(pos.y);
		s.set_duration_ms(0);
		if (now >= r.ready)
		{
			Vec2Int target;
			if (s.id() == Ball)
			{
				// Skip children in conversation without changing their facing or deadline.
				int available = 0;
				for (auto id : Kickers)
					if (!_residents.at(id).talker)
						++available;
				if (available < 2)
				{
					r.ready = now + 450;
					_nextResidentUpdate = (std::min)(_nextResidentUpdate, r.ready);
					if (walking)
						*pkt.add_steps() = s;
					continue;
				}
				while (_residents.at(Kickers[r.index]).talker)
					r.index = (r.index + 1) % _countof(Kickers);

				// Aim at the receiver's inside foot. Hold that player until the next kick.
				auto& receiver = _residents.at(Kickers[r.index]);
				Vec2Int foot{ receiver.step.to_x(), receiver.step.to_y() };
				const Vec2Int offset[] = { {-1,0}, {0,1}, {1,0} };
				target = foot + offset[r.index];
				r.index = (r.index + 1) % _countof(Kickers);
				const int distance = abs(target.x - pos.x) + abs(target.y - pos.y);
				s.set_duration_ms(250 + distance * 75);
				r.ready = now + s.duration_ms() + 410;
				receiver.ready = r.ready + 100;
			}
			else
			{
				const auto n = r.route.size();
				const auto next = (r.index + (r.reverse ? n - 1 : 1)) % n;
				target = r.route[next].cell;
				const auto& world = VillageMap::Data();
				if (!IsWalkable(target) || GetGameObjectAt(target) ||
					_map.AtCounter(target.x, target.y) ||
					(_map.id == world.startMap && target.x == world.spawnX && target.y == world.spawnY) ||
					VillageMap::IsPortalCell(_map.id, target.x, target.y))
				{
					r.reverse = !r.reverse;
					r.ready = now + 450;
				}
				else
				{
					r.index = next;
					s.set_duration_ms(r.walkMs);
					r.ready = now + r.walkMs + r.route[next].pauseMs;
				}
			}

			if (s.duration_ms())
			{
				s.set_to_x(target.x);
				s.set_to_y(target.y);
				s.set_dir(Facing(pos, target));
				r.started = now;
			}
		}
		if (!s.duration_ms())
			s.set_dir(r.faceFrontAtRest ? DIR_DOWN : RestFacing(s.id(), s.dir()));
		const auto due = s.duration_ms() ? r.started + s.duration_ms() : r.ready;
		_nextResidentUpdate = (std::min)(_nextResidentUpdate, due);
		if (walking || s.duration_ms())
			*pkt.add_steps() = s;
	}

	if (!_players.empty() && pkt.steps_size() > 0)
	{
		auto buf = ServerPacketHandler::MakeSendBuffer(pkt, S_ResidentSteps);
		Broadcast(buf);
	}
}
