#include "pch.h"
#include "GameRoom.h"
#include "GameWorld.h"
#include "GameSession.h"
#include "Player.h"
#include "../../Common/ResidentHomes.h"
#include "../../Common/DayClock.h"
#include <algorithm>
#include <fstream>

namespace
{
	// IDs are placement rows in neuti95_people.txt, including the seated woman.
	constexpr uint32 Grandma = 1, Ball = 4;
	// Travel is staggered, but everyone turns in together at 23:00.
	constexpr double SleepHour = 23.0;
	double DepartureOffset(uint32 id) { return (id * 7 % 10) / 60.0; }

	bool AtHomeTime(uint32 id, double hour)
	{
		return hour >= 19 + DepartureOffset(id) || hour < DayClock::WakeHour + DepartureOffset(id);
	}

	bool Bedtime(uint32 id, double hour)
	{
		return hour >= SleepHour || hour < DayClock::WakeHour + DepartureOffset(id);
	}

	// Foot cells in ascending resident ID order, then one spare per home.
	// A floor quilt extends one tile north. Keep both tiles off the host's
	// route and leave an open path from the entrance around the bedding.
	const std::map<VillageMap::Id, vector<Vec2Int>> Bedding = {
		{ 4, { {5,9}, {3,5} } },
		{ 12, { {3,7}, {5,7}, {3,4} } },
		{ 13, { {13,5}, {13,8}, {4,6} } },
		{ 14, { {5,6}, {4,7} } },
		{ 15, { {2,6}, {5,8} } },
		{ 16, { {9,6}, {11,6}, {3,4} } },
		{ 17, { {8,7}, {10,7}, {2,4} } },
		{ 18, { {15,5}, {15,8}, {12,4} } },
		{ 19, { {1,5}, {3,5}, {3,8}, {1,8} } },
		{ 20, { {4,7}, {1,4}, {12,5} } },
		{ 21, { {15,5}, {8,7}, {6,5} } },
		{ 22, { {15,6}, {3,4} } },
		{ 23, { {13,6}, {15,4} } },
		{ 24, { {1,8}, {15,5} } },
		{ 25, { {3,7}, {5,7} } },
		{ 26, { {13,8}, {15,8}, {3,6} } },
		{ 27, { {13,5}, {17,6} } },
		{ 28, { {13,5}, {15,5}, {12,8} } },
		{ 29, { {15,4}, {12,5} } },
		{ 30, { {4,8}, {4,4} } },
		{ 35, { {15,7}, {17,7}, {12,8} } },
	};

	// If a player is standing in front of a door, either side of the
	// approach or one more step down the lane can serve as the meeting point.
	bool Reached(Vec2Int cell, Vec2Int goal, bool occupiedEntrance)
	{
		if (!occupiedEntrance)
			return cell == goal;
		return cell.y >= goal.y && abs(cell.x - goal.x) + (cell.y - goal.y) == 1;
	}

	void Stand(Protocol::ResidentStep& s, Vec2Int cell)
	{
		s.set_x(cell.x);
		s.set_y(cell.y);
		s.set_to_x(cell.x);
		s.set_to_y(cell.y);
		s.set_duration_ms(0);
	}

	constexpr uint32 LeftPlayer = 2, RightPlayer = 3, TopPlayer = 5;
	constexpr uint32 Kickers[] = { RightPlayer, TopPlayer, LeftPlayer };

	void SendTalk(GameSessionRef session, uint32 id, bool active, bool busy = false)
	{
		if (session->unity.sharedWorld)
		{
			UnityBridge::TalkReply(*session, id, active, busy);
			return;
		}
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
	auto patrol = [&](uint32 id, Vec2Int home, uint32 ms, uint32 delay, const vector<Stop>& stops)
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

	if (!_map.residents.empty())
	{
		for (const auto& person : _map.residents)
		{
			const auto& home = person.stops.front();
			vector<Stop> stops;
			for (size_t i = 1; i < person.stops.size(); ++i)
			{
				const auto& s = person.stops[i];
				stops.push_back({ { s.x, s.y }, static_cast<uint32>(s.pauseMs) });
			}
			patrol(person.id, { home.x, home.y }, person.stepMs, home.pauseMs, stops);
			_residents.at(person.id).faceFrontAtRest = _map.id != VillageMap::HillVillageId &&
				(!VillageMap::IsSchool(_map.id) ||
					person.column < VillageMap::FirstSchoolColumn + VillageMap::TeacherColumns);
		}
		return;
	}

	std::ifstream file(VillageMap::NativePath(_map.PlacementFile(L"neuti95_people")));
	int x, y, u, v, w, h, px, py;
	vector<Vec2Int> homes;
	while (file >> x >> y >> u >> v >> w >> h >> px >> py)
		homes.emplace_back(x, y);
	if (homes.size() != VillageMap::FirstSchoolResident)
		throw std::runtime_error("Expected 19 Neuti95 placements for the resident routes");

	auto add = [&](uint32 id, uint32 ms, uint32 delay, const vector<Stop>& stops)
	{
		patrol(id, homes.at(id), ms, delay, stops);
	};

	// Milliseconds per tile, pause back at home, then corners and their pauses.
	add(0, 425, 440, { {{25,35},920}, {{25,36},0}, {{16,36},1250}, {{16,35},0} });

	add(Grandma, 550, 1000, {});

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

void GameRoom::InitResidentHomes(double hour)
{
	if (VillageMap::IsNeighborHome(_map.id))
	{
		size_t bedIndex = 0;
		for (unsigned id = 0; id < VillageMap::FirstHillHost; ++id)
		{
			if (ResidentHomes::House(id) != _map.id)
				continue;
			auto& guest = _residents[id];
			guest.journey = Journey::Guest;
			guest.index = bedIndex++;
			guest.step.set_id(id);
			guest.step.set_dir(DIR_DOWN);
			guest.step.set_hidden(true);
			// The outside rooms are loaded first. Use their actual state if
			// startup happens to straddle a departure minute.
			auto street = _world.rooms.find(id < VillageMap::FirstSchoolResident ?
				VillageMap::Neuti95Id : VillageMap::HillVillageId);
			if (street != _world.rooms.end())
			{
				const auto& walkers = street->second->_residents;
				auto walker = walkers.find(id);
				if (walker != walkers.end() && walker->second.step.hidden())
					SetGuestVisible(id, true, Bedtime(id, hour));
			}
		}
		return;
	}

	// A world opened during a downpour starts with its residents sheltered.
	// Joining an already running world uses the actual steps in SendResidents.
	const bool storm = _world.weather.Current().storm();
	for (auto& item : _residents)
	{
		auto& r = item.second;
		const auto id = item.first;
		if (id == Ball)
		{
			r.step.set_hidden(storm || DayClock::IsNight(hour));
			continue;
		}
		const auto house = ResidentHomes::House(id);
		if (!house)
			continue;
		const auto& doors = VillageMap::Data().portals;
		auto door = std::find_if(doors.begin(), doors.end(), [&](const VillageMap::Portal& p) {
			return p.from == _map.id && p.to == house && p.direction == 'U';
		});
		// The map editor can unlink a house. Keep the regular patrol until
		// there is a walkable approach outside the player's portal again.
		r.step.set_seated(id == Grandma);
		if (door == doors.end())
			continue;
		const Vec2Int approach{ door->x, door->y + 1 };
		const auto* tile = _tilemap.GetTileAt(approach);
		if (!tile || tile->value == 1 || VillageMap::IsPortalCell(_map.id, approach.x, approach.y))
			continue;
		r.doorstep = approach;
		if (storm || AtHomeTime(id, hour))
		{
			r.journey = Journey::Inside;
			r.step.set_hidden(true);
			r.step.set_seated(false);
		}
	}
}

void GameRoom::RefreshResidentSchedule(double hour)
{
	// Explicit clock changes can skip either commute or rewind past bedtime.
	// Exterior room IDs precede houses, just as they do during startup.
	const auto now = ::GetTickCount64();
	for (const auto& item : _world.rooms)
	{
		if (VillageMap::HasYardGate(item.first))
			item.second->FinishNightJourneys(hour);
		else if (!VillageMap::IsNeighborHome(item.first))
			continue;
		item.second->UpdateResidents(now, hour);
	}
}

void GameRoom::FinishNightJourneys(double hour)
{
	// The overnight skip uses midnight to complete the trip before sunrise.
	// Debug clock jumps use the actual target hour instead.
	Protocol::S_ResidentSteps changes;
	changes.set_map_id(_map.id);
	for (auto& item : _residents)
	{
		auto& r = item.second;
		auto& s = r.step;
		if (s.id() == Ball)
		{
			if (s.hidden() || !DayClock::IsNight(hour))
				continue;
		}
		else
		{
			if (r.doorstep.x < 0 || r.talker || !AtHomeTime(s.id(), hour))
				continue;
			auto home = _world.rooms.find(ResidentHomes::House(s.id()));
			if (home == _world.rooms.end() || !home->second->SetGuestVisible(s.id(), true, Bedtime(s.id(), hour)))
				continue;
			if (s.hidden())
				continue;
			r.journey = Journey::Inside;
			r.path.clear();
			Stand(s, r.doorstep);
			s.set_seated(false);
		}
		s.set_hidden(true);
		s.set_duration_ms(0);
		*changes.add_steps() = s;
	}
	_nextResidentUpdate = 0;
	BroadcastResidentSteps(changes);
}

bool GameRoom::SetGuestVisible(uint32 id, bool visible, bool sleeping)
{
	auto& r = _residents.at(id);
	auto& s = r.step;
	if (visible == !s.hidden() && sleeping == s.sleeping())
		return true;
	if (r.talker)
		return false;

	if (visible && (s.hidden() || sleeping))
	{
		auto vacant = [&](Vec2Int foot) {
			const Vec2Int head{ foot.x, foot.y - 1 };
			// The guest already occupies the foot cell while awake.
			const bool own = !s.hidden() && foot.x == s.x() && foot.y == s.y();
			if ((!own && !ResidentCanEnter(foot)) || !ResidentCanEnter(head))
				return false;
			for (const auto& item : _residents)
				for (const auto& stop : item.second.route)
					if (foot == stop.cell || (head.x == stop.cell.x && head.y == stop.cell.y))
						return false;
			return true;
		};

		// Keep the same spot at bedtime unless someone is on the pillow.
		// Prefer the spare before borrowing another family member's place.
		Vec2Int foot{ s.x(), s.y() };
		if (s.hidden() || !vacant(foot))
		{
			const auto& spots = Bedding.at(_map.id);
			foot = spots.at(r.index);
			if (!vacant(foot))
			{
				auto spot = std::find_if(spots.rbegin(), spots.rend(), vacant);
				if (spot == spots.rend())
					return false;
				foot = *spot;
			}
		}
		Stand(s, foot);
		s.set_dir(DIR_DOWN);
	}
	s.set_sleeping(sleeping);
	s.set_hidden(!visible);
	Protocol::S_ResidentSteps pkt;
	pkt.set_map_id(_map.id);
	*pkt.add_steps() = s;
	BroadcastResidentSteps(pkt);
	return true;
}

bool GameRoom::ResidentCanEnter(Vec2Int cell)
{
	const auto& world = VillageMap::Data();
	return IsWalkable(cell) && !GetGameObjectAt(cell) && !_map.AtCounter(cell.x, cell.y) &&
		!(_map.id == world.startMap && cell.x == world.spawnX && cell.y == world.spawnY) &&
		!VillageMap::IsPortalCell(_map.id, cell.x, cell.y);
}

// The monster pathfinder forbids safe zones. Villagers instead use the town
// grid, with a snapshot of occupied cells and both ends of every portal.
bool GameRoom::PlanJourney(Resident& r, Vec2Int from, Vec2Int goal, bool occupiedEntrance)
{
	constexpr int W = VillageMap::Width, H = VillageMap::Height;
	auto index = [](Vec2Int p) { return p.y * W + p.x; };
	auto inside = [](Vec2Int p) { return p.x >= 0 && p.y >= 0 && p.x < W && p.y < H; };
	r.path.clear();
	if (!inside(goal))
		return false;
	std::array<int, W * H> prev;
	prev.fill(-1);
	auto block = [&](Vec2Int p) { if (inside(p)) prev[index(p)] = -2; };
	const auto& world = VillageMap::Data();
	for (const auto& p : world.portals)
	{
		if (p.from == _map.id) block({p.x, p.y});
		if (p.to == _map.id) block({p.destX, p.destY});
	}
	if (world.startMap == _map.id) block({world.spawnX, world.spawnY});
	block({_map.merchantX, _map.merchantY});
	for (const auto& player : _players) block(player.second->GetCellPos());
	for (const auto& item : _residents)
	{
		const auto& s = item.second.step;
		if (s.hidden() || s.id() == Ball)
			continue;
		block({s.x(), s.y()});
		block({s.to_x(), s.to_y()});
	}
	if (!occupiedEntrance && prev[index(goal)] != -1)
		return false;

	std::queue<Vec2Int> cells;
	cells.push(from);
	prev[index(from)] = index(from);
	const Vec2Int neighbors[] = { {0,-1}, {-1,0}, {1,0}, {0,1} };
	while (!cells.empty())
	{
		auto pos = cells.front();
		cells.pop();
		for (const auto& offset : neighbors)
		{
			auto next = pos + offset;
			if (!inside(next) || prev[index(next)] != -1 || _map.grid[next.y][next.x] == '1' ||
				_map.AtCounter(next.x, next.y))
				continue;
			prev[index(next)] = index(pos);
			if (Reached(next, goal, occupiedEntrance))
			{
				for (int n = index(next); n != index(from); n = prev[n])
					r.path.push_back({n % W, n / W});
				return true;
			}
			cells.push(next);
		}
	}
	return false;
}

bool GameRoom::UpdateJourney(Resident& r, uint64 now, double hour, Protocol::S_ResidentSteps& pkt)
{
	auto& s = r.step;
	const auto id = s.id();
	// Shelter changes the destination, never the sleep schedule. Re-evaluate
	// after each completed step so either trip can reverse without teleporting.
	const bool storm = _world.weather.Current().storm();
	const bool stayHome = storm || AtHomeTime(id, hour);
	if (r.journey == Journey::Patrol && !stayHome) return false;
	if (r.journey == Journey::Inside && stayHome) return true;

	auto retry = [&]() {
		_nextResidentUpdate = (std::min)(_nextResidentUpdate, now + 350);
		return true;
	};
	auto home = _world.rooms.find(ResidentHomes::House(id));
	if (home == _world.rooms.end())
		return retry();

	const bool occupied = GetGameObjectAt(r.doorstep) != nullptr;
	if (r.journey == Journey::Inside)
	{
		auto entrance = r.doorstep;
		if (occupied || ResidentCell(entrance))
		{
			// Search from the street, so a free cell behind a wall cannot
			// become the only exit from the house.
			auto origin = r.route.front().cell;
			if (id == Grandma)
				++origin.y;
			if (!PlanJourney(r, origin, entrance, true))
				return retry();
			entrance = r.path.front();
			r.path.clear();
		}
		// Let indoor conversations finish before going back outside.
		if (!ResidentCanEnter(entrance) || !home->second->SetGuestVisible(id, false))
			return retry();
		s.set_hidden(false);
		Stand(s, entrance);
		s.set_dir(DIR_DOWN);
		r.journey = Journey::Returning;
		r.ready = now + 350;
		r.index = 0;
		*pkt.add_steps() = s;
		return retry();
	}

	const auto journey = stayHome ? Journey::GoingHome : Journey::Returning;
	if (r.journey != journey)
	{
		r.journey = journey;
		r.ready = now;
		r.index = 0;
		r.path.clear();
	}
	const bool walked = s.duration_ms() != 0;
	Vec2Int pos{ s.to_x(), s.to_y() };
	Stand(s, pos);
	auto goal = r.doorstep;
	if (!stayHome)
	{
		// If someone is standing at the first stop, rejoin the ring at a free stop.
		if (pos == r.route[r.index].cell || s.seated())
			goal = pos;
		else if (id == Grandma)
			goal = r.route.front().cell + Vec2Int{0, 1};
		else
		{
			for (size_t i = 0; i < r.route.size(); ++i)
			{
				if (ResidentCanEnter(r.route[r.index].cell))
					break;
				r.index = (r.index + 1) % r.route.size();
			}
			goal = r.route[r.index].cell;
		}
	}

	// The bench has just one approach. Walk up to it and wait there
	// when it's blocked, leaving the shared doorstep free for others.
	const bool waitForBench = !stayHome && id == Grandma && !(pos == goal) && !ResidentCanEnter(goal);
	const bool adjacent = (stayHome && occupied) || waitForBench;
	if (Reached(pos, goal, adjacent))
	{
		if (waitForBench)
		{
			if (walked)
				*pkt.add_steps() = s;
			return retry();
		}
		if (stayHome)
		{
			if (walked)
			{
				s.set_dir(DIR_UP);
				r.ready = now + 350;
				*pkt.add_steps() = s;
			}
			if (now < r.ready || !home->second->SetGuestVisible(id, true, Bedtime(id, hour)))
				return retry();
			r.journey = Journey::Inside;
			s.set_hidden(true);
		}
		else
		{
			r.journey = Journey::Patrol;
			s.set_seated(id == Grandma);
			Stand(s, r.route[r.index].cell);
			s.set_dir(RestFacing(id, DIR_DOWN));
			r.ready = now + r.route[r.index].pauseMs;
			_nextResidentUpdate = (std::min)(_nextResidentUpdate, r.ready);
		}
		r.path.clear();
		*pkt.add_steps() = s;
		return true;
	}

	if (now < r.ready)
	{
		_nextResidentUpdate = (std::min)(_nextResidentUpdate, r.ready);
		return true;
	}
	// Only replan when another walker cuts across this route.
	if (s.seated())
	{
		auto below = pos + Vec2Int{0, 1};
		if (!ResidentCanEnter(below))
			return retry();
		r.path.assign(1, below);
		s.set_seated(false);
	}
	else if (r.path.empty() || !Reached(r.path.front(), goal, adjacent) || !ResidentCanEnter(r.path.back()))
	{
		if (!PlanJourney(r, pos, goal, adjacent))
		{
			if (walked)
				*pkt.add_steps() = s;
			return retry();
		}
	}

	auto target = r.path.back();
	r.path.pop_back();
	s.set_to_x(target.x);
	s.set_to_y(target.y);
	s.set_dir(Facing(pos, target));
	const auto pace = (std::min)(r.walkMs, 375u);
	s.set_duration_ms(storm ? pace * 4 / 5 : pace);
	r.started = now;
	_nextResidentUpdate = (std::min)(_nextResidentUpdate, now + s.duration_ms());
	*pkt.add_steps() = s;
	return true;
}

bool GameRoom::ResidentCell(Vec2Int cell)
{
	for (const auto& item : _residents)
	{
		const auto& s = item.second.step;
		if (s.hidden() || s.id() == Ball)
			continue;
		if ((cell.x == s.x() && (cell.y == s.y() || (s.sleeping() && cell.y == s.y() - 1))) ||
			(cell.x == s.to_x() && cell.y == s.to_y()))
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

void GameRoom::BroadcastResidentSteps(const Protocol::S_ResidentSteps& steps)
{
	if (steps.steps_size() == 0)
		return;

	// Keep the source map ID and serialize once, only if someone can see the steps.
	SendBufferRef buffer;
	auto sendTo = [&](GameRoom& room)
	{
		if (room._players.empty())
			return;
		if (!buffer)
			buffer = ServerPacketHandler::MakeSendBuffer(steps, S_ResidentSteps);
		room.Broadcast(buffer);
	};

	sendTo(*this);
	if (_map.id != VillageMap::HillVillageId)
		return;

	for (const auto mapId : VillageMap::StreetViewMaps)
	{
		const auto it = _world.rooms.find(mapId);
		if (it != _world.rooms.end())
			sendTo(*it->second);
	}
}

void GameRoom::Handle_C_ResidentTalk(GameSessionRef session, const Protocol::C_ResidentTalk& pkt)
{
	const auto player = session->player.lock();
	const auto id = pkt.resident_id();
	auto it = _residents.find(id);
	if (!player || session->gameRoom.lock().get() != this ||
		id == Ball || it == _residents.end() || it->second.step.hidden() || it->second.step.sleeping())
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
		// 모바일은 칸 사이에서도 말을 걸 수 있다. 고정 상인은 카운터 너머에 있다.
		if (session->unity.sharedWorld)
			return dx * dx + dy * dy <= (r.route.size() == 1 ? 20 : 8) ? (std::min)(2, dx + dy) : 3;
		return (std::max)(dx, dy) == 1 ? dx + dy : 3;
	};
	const int origin = distance(s.x(), s.y());
	const int target = distance(s.to_x(), s.to_y());
	if ((origin == 3 && target == 3) || _lines.count(playerId) || player->info.hp() <= 0 ||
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

	if (origin < target && r.journey == Journey::Patrol)
	{
		// A walk advances the route index on departure. Undo it if stopped at the origin.
		const auto n = r.route.size();
		r.index = (r.index + (r.reverse ? 1 : n - 1)) % n;
	}
	// A commute is independent of the patrol ring. Resume from the cell
	// actually selected for the conversation, recalculating the remaining path.
	const Vec2Int cell = origin < target ? Vec2Int{ s.x(), s.y() } : Vec2Int{ s.to_x(), s.to_y() };
	r.path.clear();
	Stand(s, cell);
	s.set_dir(Facing(cell, pos));
	r.talker = playerId;
	r.ready = ::GetTickCount64() + 90000;

	// Everyone sees the stationary resident, but only this client opens the dialogue.
	Protocol::S_ResidentSteps update;
	update.set_map_id(_map.id);
	*update.add_steps() = s;
	BroadcastResidentSteps(update);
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

void GameRoom::UpdateResidents(uint64 now, double hour)
{
	_nextResidentUpdate = now + 1000;
	const bool storm = _world.weather.Current().storm();
	// An idle room might otherwise miss lights-out by half a game minute.
	if (VillageMap::IsNeighborHome(_map.id) && hour < SleepHour)
	{
		const auto ms = static_cast<uint64>((SleepHour - hour) * DayClock::HourMs + 0.5);
		_nextResidentUpdate = (std::min)(_nextResidentUpdate, now + ms);
	}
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
		const bool walking = s.duration_ms() != 0;
		if (walking && now < r.started + s.duration_ms() && !(storm && s.id() == Ball))
		{
			_nextResidentUpdate = (std::min)(_nextResidentUpdate, r.started + s.duration_ms());
			continue;
		}

		if (s.id() == Ball)
		{
			// Stop even a pass in flight. Only restart once all three are back.
			const bool hide = storm || DayClock::IsNight(hour) ||
				std::any_of(std::begin(Kickers), std::end(Kickers), [&](uint32 id) {
					return _residents.at(id).journey != Journey::Patrol;
				});
			if (s.hidden() != hide)
			{
				s.set_hidden(hide);
				const auto& kicker = _residents.at(LeftPlayer).step;
				Stand(s, { kicker.to_x() + 1, kicker.to_y() });
				r.index = 0;
				r.ready = now + 360;
				*pkt.add_steps() = s;
			}
			if (hide)
				continue;
		}
		else if (r.doorstep.x >= 0 && UpdateJourney(r, now, hour, pkt))
			continue;
		if (r.journey == Journey::Guest && !s.hidden() && s.sleeping() != Bedtime(s.id(), hour))
		{
			// An ongoing conversation is handled above. If the bedding is
			// occupied, keep standing and retry on the next resident tick.
			SetGuestVisible(s.id(), true, Bedtime(s.id(), hour));
			continue;
		}
		if (r.journey == Journey::Guest || r.route.size() == 1)
		{
			if (!s.hidden() && s.dir() != DIR_DOWN)
			{
				s.set_dir(DIR_DOWN);
				*pkt.add_steps() = s;
			}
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
					r.index = (r.index + 1) % std::size(Kickers);

				// Aim at the receiver's inside foot. Hold that player until the next kick.
				auto& receiver = _residents.at(Kickers[r.index]);
				Vec2Int foot{ receiver.step.to_x(), receiver.step.to_y() };
				const Vec2Int offset[] = { {-1,0}, {0,1}, {1,0} };
				target = foot + offset[r.index];
				r.index = (r.index + 1) % std::size(Kickers);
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
				if (!ResidentCanEnter(target))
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

	BroadcastResidentSteps(pkt);
}
