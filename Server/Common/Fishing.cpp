#include "pch.h"
#include "GameRoom.h"
#include "GameSession.h"
#include "GameWorld.h"
#include "Player.h"
#include "../../Common/Fishing.h"
#include <algorithm>
#include <random>

namespace
{
	constexpr bool SeparateRareRolls()
	{
		for (const auto bait : Fishing::Baits)
			if (Fishing::MandarinPercent(bait) * 3 + Fishing::StormEelPercent > 100) return false;
		return true;
	}

	int Roll(int first, int last)
	{
		static thread_local std::mt19937 rng(std::random_device{}());
		return std::uniform_int_distribution<int>(first, last)(rng);
	}
}

void GameRoom::FishLine::DrawCatch(const Protocol::S_Weather& weather)
{
	const int rare = Roll(1, 100);
	constexpr auto mandarin = Protocol::ITEM_TYPE_MANDARIN;
	// Reserve the upper end of the same roll, outside every co-op range.
	static_assert(SeparateRareRolls(), "Overlapping rare fish rolls");
	const int chance = Fishing::MandarinPercent(state.bait());
	if (weather.storm() && rare > 100 - Fishing::StormEelPercent)
		species = Protocol::ITEM_TYPE_STORM_EEL;
	else if (rare <= chance)
		species = mandarin;
	else
	{
		const bool rain = !weather.snow() && weather.intensity_permille() > 0;
		species = Fishing::RegularSpecies(state.bait(), state.ice(), rain, Roll(1, 100));
	}

	// Use the same percentile for both possible lengths. The product gives
	// each species a uniform distribution, with similar sizes on a late bonus.
	const int span = Fishing::MaxCm(species) - Fishing::MinCm(species) + 1;
	constexpr int bonusSpan = Fishing::MaxCm(mandarin) - Fishing::MinCm(mandarin) + 1;
	const int rank = Roll(0, span * bonusSpan - 1);
	lengthCm = Fishing::MinCm(species) + rank / bonusSpan;
	if (rare > chance && rare <= chance * 3)
		bonusMandarinCm = Fishing::MinCm(mandarin) + rank / span;
	state.set_shadow_size(Fishing::ShadowSize(lengthCm));
}

void GameRoom::FishLine::PairUp()
{
	state.set_together(true);
	if (bonusMandarinCm)
	{
		species = Protocol::ITEM_TYPE_MANDARIN;
		lengthCm = bonusMandarinCm;
		state.set_shadow_size(Fishing::ShadowSize(lengthCm));
	}
}

Protocol::S_Fish GameRoom::FishLine::Snapshot(uint64 now) const
{
	auto snapshot = state;
	snapshot.set_remaining_ms(deadline > now ? static_cast<uint32>(deadline - now) : 0);
	return snapshot;
}

void GameRoom::BroadcastLine(uint64 id, uint64 now)
{
	const auto it = _lines.find(id);
	if (it == _lines.end()) return;
	auto state = it->second.Snapshot(now);
	auto packet = ServerPacketHandler::MakeSendBuffer(state, S_Fish);
	Broadcast(packet);
}

void GameRoom::Handle_C_Fish(GameSessionRef session, const Protocol::C_Fish& pkt)
{
	const auto player = session->player.lock();
	if (!player || player->session != session || player->room.lock().get() != this)
		return;

	const auto id = player->info.objectid();
	const auto it = _lines.find(id);
	if (pkt.action() == Protocol::FISH_CAST)
	{
		if (!pkt.cast_id() && it == _lines.end())
			StartFishing(*player, pkt.dir(), pkt.bait());
		return;
	}

	// A key from an earlier cast or world cannot cancel or land this fish.
	if (it == _lines.end() || pkt.cast_id() != it->second.state.cast_id()) return;
	if (pkt.action() == Protocol::FISH_CANCEL || it->second.state.ice() != _world.clock.IsWinter())
		FinishFishing(id);
	else if (pkt.action() == Protocol::FISH_REEL || pkt.action() == Protocol::FISH_REEL_EARLY)
	{
		// A press made during the rise stays early even if it crosses the bite in transit.
		if (pkt.action() == Protocol::FISH_REEL_EARLY || it->second.state.phase() != Protocol::FISH_BITE)
			FinishFishing(id, Protocol::FISH_EARLY);
		else if (::GetTickCount64() >= it->second.deadline)
			FinishFishing(id, Protocol::FISH_MISSED);
		else
			FinishFishing(id, Protocol::FISH_CAUGHT);
	}
}

void GameRoom::StartFishing(Player& player, Dir facing, Protocol::ITEM_TYPE bait)
{
	const auto id = player.info.objectid();
	const auto cell = player.GetCellPos();
	Fishing::Spot spot{};
	const bool wasUnavailable = player.SaveUnavailable();
	Protocol::FishPhase phase;
	if (player.info.hp() <= 0 || player.info.resting() || _crossings.count(id) ||
		std::any_of(_residents.begin(), _residents.end(), [id](const auto& r) { return r.second.talker == id; }))
		phase = Protocol::FISH_STOPPED;
	else if (player.session->unity.active)
	{
		// 수면 판정이 끝난 뒤에만 세션의 미끼 수량을 차감한다.
		phase = Protocol::FISH_NO_WATER;
		if (Fishing::FindSpot(_map.id, cell.x, cell.y, facing, spot))
		{
			if (!_world.clock.IsWinter()) phase = Protocol::FISH_WAIT;
			else
			{
				spot.x = cell.x + (spot.x > cell.x) - (spot.x < cell.x);
				spot.y = cell.y + (spot.y > cell.y) - (spot.y < cell.y);
				if (_map.IsIce(cell.x, cell.y) && _map.IsIce(spot.x, spot.y)) phase = Protocol::FISH_WAIT;
			}
		}
	}
	else if (!player.HasRod())
		phase = Protocol::FISH_NO_ROD;
	else if (!Protocol::DIR_TYPE_IsValid(facing) || !Fishing::FindSpot(_map.id, cell.x, cell.y, facing, spot))
		phase = Protocol::FISH_NO_WATER;
	else
		phase = player.TryUseBait(bait);

	auto& bridge = player.session->unity;
	if (phase == Protocol::FISH_WAIT && bridge.authority)
	{
		int index = bait == Fishing::Baits[0] ? 0 : bait == Fishing::Baits[1] ? 1 : 2;
		if (!bridge.bag.rod || !bridge.bag.bait[index]) phase = Protocol::FISH_NO_ROD;
		else { --bridge.bag.bait[index]; bridge.Sync(player); }
	}
	if (phase != Protocol::FISH_WAIT)
	{
		if (player.session->unity.active)
		{
			player.session->unity.phase = uint8(phase);
			return;
		}
		Protocol::S_Fish reply;
		reply.set_player_id(id);
		reply.set_phase(phase);
		player.session->Send(ServerPacketHandler::MakeSendBuffer(reply, S_Fish));
		if (wasUnavailable != player.SaveUnavailable()) player.SendSkillState();
		return;
	}

	player.SetState(IDLE);
	player.SetDir(spot.dir);
	player.RecordPosition();

	// The single dispatch thread serves every room, including visits.
	static uint64 nextCast = 1;
	const auto now = ::GetTickCount64();
	auto& line = _lines[id];
	auto& state = line.state;
	state.set_wait_ms(Roll(2000, 5000));
	state.set_rise_ms(Roll(0, 1000));
	line.deadline = now + state.wait_ms() + state.rise_ms();
	state.set_player_id(id);
	state.set_cast_id(nextCast++);
	state.set_phase(Protocol::FISH_WAIT);
	state.set_bait(bait);
	state.set_x(spot.x);
	state.set_y(spot.y);
	state.set_dir(spot.dir);
	state.set_ice(_world.clock.IsWinter());
	line.DrawCatch(_world.weather.Current());

	// Lock the bonus in for both casts. The first person to reel in should
	// not take away the other's bonus. Reuse the original bite timers.
	vector<uint64> changed;
	for (auto& other : _lines)
	{
		if (other.first == id || other.second.state.ice() != state.ice()) continue;
		const auto distance = (_players.at(other.first)->GetCellPos() - cell).LengthSquared();
		if (distance > 4 * 4) continue;
		if (!state.together()) line.PairUp();
		if (!other.second.state.together())
		{
			other.second.PairUp();
			changed.push_back(other.first);
		}
	}
	// Send the private deduction before announcing the cast. Only a valid
	// cast spends bait, regardless of its eventual catch, miss or cancellation.
	if (player.session->unity.active) return;
	player.SendFishInventory();
	if (wasUnavailable != player.SaveUnavailable()) player.SendSkillState();
	// Sending can synchronously remove a player and invalidate an iterator.
	BroadcastLine(id, now);
	for (const auto other : changed) BroadcastLine(other, now);
}

void GameRoom::UpdateFishing(uint64 now)
{
	const bool ice = _world.clock.IsWinter();
	vector<uint64> ready;
	for (const auto& entry : _lines)
		if (entry.second.deadline <= now || entry.second.state.ice() != ice)
			ready.push_back(entry.first);

	for (const auto id : ready)
	{
		const auto it = _lines.find(id);
		if (it == _lines.end()) continue;
		auto& line = it->second;
		if (line.state.ice() != ice)
			FinishFishing(id);
		else if (line.state.phase() == Protocol::FISH_BITE)
			FinishFishing(id, Protocol::FISH_MISSED);
		else
		{
			line.state.set_phase(Protocol::FISH_BITE);
			line.deadline = now + Fishing::BiteMs;
			if (!_players.at(id)->session->unity.active) BroadcastLine(id, now);
		}
	}
}

void GameRoom::FinishFishing(uint64 id, Protocol::FishPhase phase)
{
	const auto it = _lines.find(id);
	if (it == _lines.end()) return;
	auto species = it->second.species;
	int length = it->second.lengthCm;
	auto result = std::move(it->second.state);
	_lines.erase(it);

	const auto player = _players.at(id);
	auto& unity = player->session->unity;
	const bool wasUnavailable = player->SaveUnavailable();
	if (phase == Protocol::FISH_CAUGHT)
	{
		// A fading storm must not award an eel. Keep the same shadow and
		// select a fish that takes this bait (carp never bite on worms).
		if (species == Protocol::ITEM_TYPE_STORM_EEL && !_world.weather.Current().storm())
		{
			species = result.bait() == Protocol::ITEM_TYPE_WORM ?
				Protocol::ITEM_TYPE_CATFISH : Protocol::ITEM_TYPE_CARP;
			length = (std::min)(length, Fishing::MaxCm(species));
		}
		if (!unity.active) phase = player->TryCatch(species, length);
        if (unity.authority)
		{
			int i = int(species)-4;
			if (i == 3 || i == 4) i = 7-i;
			auto& bag = unity.bag;
			if (unsigned(i) >= 6 || bag.fish[i] == INT_MAX) phase = Protocol::FISH_FULL;
			else
			{
				++bag.fish[i];
				if (bag.catches[i] < UINT_MAX) ++bag.catches[i];
				bag.longest[i] = (std::max)(bag.longest[i], int(length));
				unity.Sync(*player);
			}
		}
		if (phase == Protocol::FISH_CAUGHT)
		{
			result.set_item(species);
			result.set_length_cm(length);
		}
	}

	if (unity.active)
	{
		unity.phase = uint8(phase);
		unity.resultUntil = GetTickCount64() + 2500;
		unity.species = uint8(result.item());
		unity.cm = uint8(result.length_cm());
		return;
	}
	result.set_phase(phase);
	auto packet = ServerPacketHandler::MakeSendBuffer(result, S_Fish);
	Broadcast(packet);
	if (phase == Protocol::FISH_CAUGHT)
		player->SendFishInventory();
	if (wasUnavailable != player->SaveUnavailable()) player->SendSkillState();
}
