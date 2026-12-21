#include "pch.h"
#include "GameRoom.h"
#include "GameSession.h"
#include "GameWorld.h"
#include "Player.h"
#include "../Common/Fishing.h"
#include <algorithm>
#include <random>

namespace
{
	int Roll(int first, int last)
	{
		static thread_local std::mt19937 rng(std::random_device{}());
		return std::uniform_int_distribution<int>(first, last)(rng);
	}

	Protocol::ITEM_TYPE RegularSpecies(bool ice, const Protocol::S_Weather& weather)
	{
		const int roll = Roll(1, 100);
		const bool rain = !weather.snow() && weather.intensity_permille() > 0;
		if (ice && roll <= 50)
			return Protocol::ITEM_TYPE_SMELT;
		if (!ice && roll <= (rain ? 35 : 10))
			return Protocol::ITEM_TYPE_CATFISH;
		if (roll > 75)
			return Protocol::ITEM_TYPE_CARP;
		return Protocol::ITEM_TYPE_CRUCIAN;
	}
}

void GameRoom::FishLine::DrawCatch(const Protocol::S_Weather& weather)
{
	const int rare = Roll(1, 100);
	constexpr auto mandarin = Protocol::ITEM_TYPE_MANDARIN;
	species = rare <= 5 ? mandarin : RegularSpecies(state.ice(), weather);

	// Use the same percentile for both possible lengths. The product gives
	// each species a uniform distribution, with similar sizes on a late bonus.
	const int span = Fishing::MaxCm(species) - Fishing::MinCm(species) + 1;
	constexpr int bonusSpan = Fishing::MaxCm(mandarin) - Fishing::MinCm(mandarin) + 1;
	const int rank = Roll(0, span * bonusSpan - 1);
	lengthCm = Fishing::MinCm(species) + rank / bonusSpan;
	if (rare > 5 && rare <= 15)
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
			StartFishing(*player, pkt.dir());
		return;
	}

	// A key from an earlier cast or world cannot cancel or land this fish.
	if (it == _lines.end() || pkt.cast_id() != it->second.state.cast_id()) return;
	if (pkt.action() == Protocol::FISH_CANCEL || it->second.state.ice() != _world.clock.IsWinter())
		FinishFishing(id);
	else if (pkt.action() == Protocol::FISH_REEL)
	{
		// The bite opens only once the server has announced it.
		if (it->second.state.phase() != Protocol::FISH_BITE)
			FinishFishing(id, Protocol::FISH_EARLY);
		else if (::GetTickCount64() >= it->second.deadline)
			FinishFishing(id, Protocol::FISH_MISSED);
		else
			FinishFishing(id, Protocol::FISH_CAUGHT);
	}
}

void GameRoom::StartFishing(Player& player, Dir facing)
{
	const auto id = player.info.objectid();
	const auto cell = player.GetCellPos();
	Fishing::Spot spot{};
	Protocol::FishPhase error = Protocol::FISH_IDLE;
	if (player.info.hp() <= 0 || player.info.resting() || _crossings.count(id) ||
		std::any_of(_residents.begin(), _residents.end(), [id](const auto& r) { return r.second.talker == id; }))
		error = Protocol::FISH_STOPPED;
	else if (!player.HasRod())
		error = Protocol::FISH_NO_ROD;
	else if (!Protocol::DIR_TYPE_IsValid(facing) || !Fishing::FindSpot(_map.id, cell.x, cell.y, facing, spot))
		error = Protocol::FISH_NO_WATER;

	if (error != Protocol::FISH_IDLE)
	{
		Protocol::S_Fish reply;
		reply.set_player_id(id);
		reply.set_phase(error);
		player.session->Send(ServerPacketHandler::MakeSendBuffer(reply, S_Fish));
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
	line.deadline = now + state.wait_ms();
	state.set_player_id(id);
	state.set_cast_id(nextCast++);
	state.set_phase(Protocol::FISH_WAIT);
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
			BroadcastLine(id, now);
		}
	}
}

void GameRoom::FinishFishing(uint64 id, Protocol::FishPhase phase)
{
	const auto it = _lines.find(id);
	if (it == _lines.end()) return;
	const auto species = it->second.species;
	const int length = it->second.lengthCm;
	auto result = std::move(it->second.state);
	_lines.erase(it);

	const auto player = _players.at(id);
	const bool wasUnavailable = player->SaveUnavailable();
	if (phase == Protocol::FISH_CAUGHT)
	{
		if (player->TryCatch(species, length))
		{
			result.set_item(species);
			result.set_length_cm(length);
		}
		else
			phase = Protocol::FISH_FULL;
	}

	result.set_phase(phase);
	auto packet = ServerPacketHandler::MakeSendBuffer(result, S_Fish);
	Broadcast(packet);
	if (phase == Protocol::FISH_CAUGHT)
	{
		Protocol::S_Catch bag;
		*bag.mutable_inventory() = player->GetInventory();
		*bag.mutable_fish_records() = player->GetFishRecords();
		player->session->Send(ServerPacketHandler::MakeSendBuffer(bag, S_Catch));
		if (wasUnavailable != player->SaveUnavailable()) player->SendSkillState();
	}
}
