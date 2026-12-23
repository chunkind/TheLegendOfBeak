#include "pch.h"
#include "GameRoom.h"
#include "GameSession.h"
#include "GameWorld.h"
#include "Player.h"
#include "../../Common/Aquarium.h"
#include "../../Common/Fishing.h"

Protocol::AquariumResult Player::TryAquarium(const Protocol::C_Aquarium& request, uint64 day)
{
	if (!_writer) return Protocol::TANK_SAVE_FAILED;

	// A transfer changes ownership within one character. It never counts as
	// a catch, and neither half is visible before the profile write succeeds.
	auto oldBag = _inventory;
	auto oldTank = _aquarium;
	Protocol::AquariumResult result;
	if (request.action() == Protocol::AQUARIUM_FEED)
	{
		if (!_aquarium.fish_size()) return Protocol::TANK_INVALID;
		if (_aquarium.has_last_fed_day() && _aquarium.last_fed_day() == day)
			return Protocol::TANK_ALREADY_FED;

		const int food = BagSlot(Protocol::ITEM_TYPE_FISH_FOOD);
		if (food < 0) return Protocol::TANK_NO_FOOD;
		RemoveOne(food);
		for (auto& fish : *_aquarium.mutable_fish())
			if (fish.growth() < Aquarium::MaxGrowth)
				fish.set_growth(fish.growth() + 1);
		// Keep the day even when the last fish goes back to the bag.
		_aquarium.set_last_fed_day(day);
		result = Protocol::TANK_FED;
	}
	else
	{
		const auto item = request.item();
		const auto slot = request.slot();
		if (!Fishing::IsFish(item) || slot >= Aquarium::Capacity) return Protocol::TANK_INVALID;
		int index = 0;
		while (index < _aquarium.fish_size() && _aquarium.fish(index).slot() != slot)
			++index;
		const bool occupied = index < _aquarium.fish_size();

		if (request.action() == Protocol::AQUARIUM_ADD)
		{
			const int source = BagSlot(item);
			if (occupied || source < 0) return Protocol::TANK_INVALID;
			// Raise ordinary fish first. A mature fish stays mature on a round trip.
			const auto& stack = _inventory.Get(source);
			const bool mature = stack.count() == stack.mature_count();
			RemoveOne(source, mature);
			auto* fish = _aquarium.add_fish();
			fish->set_slot(slot);
			fish->set_item(item);
			if (mature) fish->set_growth(Aquarium::MaxGrowth);
			result = Protocol::TANK_ADDED;
		}
		else if (request.action() == Protocol::AQUARIUM_TAKE)
		{
			if (!occupied || _aquarium.fish(index).item() != item) return Protocol::TANK_INVALID;
			auto* stack = AddItem(item);
			if (!stack) return Protocol::TANK_INVALID;
			if (_aquarium.fish(index).growth() == Aquarium::MaxGrowth)
				stack->set_mature_count(stack->mature_count() + 1);
			_aquarium.mutable_fish()->DeleteSubrange(index, 1);
			result = Protocol::TANK_TAKEN;
		}
		else
			return Protocol::TANK_INVALID;
	}

	if (CommitInventory(oldBag)) return result;
	_aquarium.Swap(&oldTank);
	return Protocol::TANK_SAVE_FAILED;
}

void GameRoom::SendAquarium(GameSessionRef session, Protocol::AquariumResult result)
{
	const auto host = _world.Host();
	if (!host || !session->IsConnected()) return;

	Protocol::S_Aquarium reply;
	reply.set_result(result);
	reply.set_read_only(session != host->session);
	if (_map.id == VillageMap::HeroHomeId)
		*reply.mutable_tank() = host->GetAquarium();
	session->Send(ServerPacketHandler::MakeSendBuffer(reply, S_Aquarium));

	if (result == Protocol::TANK_ADDED || result == Protocol::TANK_TAKEN || result == Protocol::TANK_FED)
	{
		reply.set_read_only(true);
		auto update = ServerPacketHandler::MakeSendBuffer(reply, S_Aquarium);
		Broadcast(update, session);
	}
}

void GameRoom::Handle_C_Aquarium(GameSessionRef session, const Protocol::C_Aquarium& pkt)
{
	const auto player = session->player.lock();
	if (!player || !session->IsConnected() || player->session != session ||
		player->room.lock().get() != this)
		return;

	const auto cell = player->GetCellPos();
	if (player != _world.Host() || player->info.hp() <= 0 || player->info.resting() ||
		_crossings.count(player->info.objectid()) || !Aquarium::IsNearby(_map.id, cell.x, cell.y))
	{
		SendAquarium(session, Protocol::TANK_INVALID);
		return;
	}

	const bool wasUnavailable = player->SaveUnavailable();
	const auto result = player->TryAquarium(pkt, _world.clock.Now() / DayClock::DayMs);
	SendAquarium(session, result);
	if (result == Protocol::TANK_ADDED || result == Protocol::TANK_TAKEN || result == Protocol::TANK_FED)
		player->SendFishInventory();
	if (wasUnavailable != player->SaveUnavailable())
		player->SendSkillState();
}
