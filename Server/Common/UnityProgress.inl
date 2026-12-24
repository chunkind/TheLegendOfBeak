// UnityBridge.cpp에서 패킷 기록기와 함께 컴파일한다.
namespace
{
	Protocol::ITEM_TYPE UnityFish(int i)
	{
		return Fishing::Species[i == 3 ? 4 : i == 4 ? 3 : i];
	}
}

bool UnityBridge::ValidBag() const
{
	const auto stats = PlayerStats::AtLevel(PlayerStats::LevelFromExperience(xp));
	int points = int(xp / PlayerStats::ExperiencePerLevel);
	if (bag.hp <= 0 || bag.hp > stats.maxHp || bag.mp < 0 || bag.mp > stats.maxMp ||
		bag.money < 0 || bag.red < 0 || bag.blue < 0 || unsigned(bag.rod) > 1 || bag.food < 0 ||
		bag.ranks[0] || bag.ranks[1] != 1 || bag.fed < -1) return false;
	for (int n : bag.bait) if (n < 0) return false;
	for (int i = 2; i < 6; ++i)
	{
		if (bag.ranks[i] < 1 || bag.ranks[i] > 3) return false;
		points -= bag.ranks[i] - 1;
	}
	for (int i = 0; i < 6; ++i)
	{
		int n = bag.fish[i];
		auto range = Fishing::Lengths(UnityFish(i));
		if (n < 0 || unsigned(n) > bag.catches[i] || (bag.catches[i] ?
			bag.longest[i] < range.shortest || bag.longest[i] > range.longest : bag.longest[i] != 0)) return false;
		for (int j = 3*i; j < 3*i+3; ++j)
			if (bag.raised[j] < 0 || (n -= bag.raised[j]) < 0) return false;
	}
	for (auto& t : bag.tank)
		if (unsigned(t[0]) > 6 || unsigned(t[1]) > 3 || (t[0] ? !bag.catches[t[0]-1] : t[1] != 0)) return false;
	return points >= 0;
}

void UnityBridge::Sync(Player& player, uint8 op, int result)
{
	displayHp = bag.hp;
	displayMaxHp = player.info.maxhp();
	player.info.set_hp(bag.hp);
	player.info.set_money(bag.money);
	Packet out;
	out.Put(op);
	out.Put(result);
	out.Put(player.GetExperience());
	out.Put(bag);
	out.Send(*player.session, Progress);
}

int UnityBridge::Execute(Player& player, GameRoom& room, int op, int a, int b)
{
	// Unity BagAction과 번호가 일치해야 한다.
	enum Action { Update = 0, Revive = 1, Upgrade = 2, Cast = 3, Trade = 4, Drink = 5, Rod = 6, Bait = 7, Food = 8, SellFish = 9, Deposit = 10, Withdraw = 11, Feed = 12, Arcade = 13 };
	auto cell = player.GetCellPos();
	auto& map = room._map;
	const bool counter = map.id == 3 && cell.y == 62 && abs(cell.x - 38) <= 2;
	const auto now = GetTickCount64();
	int maxHp = player.info.maxhp();
	if (op == Revive && !bag.hp)
	{
		player._experience -= player.GetLevelExperience() / 10;
		bag.hp = maxHp;
		fighting = false;
		returningHome = map.id != VillageMap::HeroHomeId;
		return 1;
	}
	if (!bag.hp) return 0;
	if (room._lines.count(player.info.objectid())) return 0;
	if (op == Upgrade || op == Cast)
	{
		const bool gloveAttack = a == Hook || a == Uppercut;
		const bool gloveSkill = gloveAttack || a == Sway;
		if (gloveSkill ? !boxing : (a < Skills::Heal || a > Skills::Dodge)) return 0;
		// 강화 포인트와 가방 패킷의 단계 배열은 기존 여섯 칸을 유지한다.
		const auto skill = gloveAttack ? Skills::Punch : a == Sway ? Skills::Dodge : Skills::Id(a);
		auto& rank = bag.ranks[skill];
		if (op == Upgrade)
		{
			int points = int(player.GetLevel()) - 1;
			for (int i = 2; i <= 5; ++i) points -= bag.ranks[i]-1;
			if (points <= 0 || rank >= Skills::MaxRank(skill)) return 0;
			++rank;
			return 1;
		}
		const bool gloves = boxing && player.info.weapon() == Protocol::GEAR_GLOVES;
		if (gloveSkill != gloves && (skill == Skills::Punch || skill == Skills::Dodge)) return 0;
		const int mana = gloveAttack ? GloveSkillMana : Skills::Mana(skill);
		if (now + (gloveSkill ? StrikeSlackMs : 0) < ready[a] ||
			bag.mp < mana || !Skills::Compatible(skill, player.info.weapon()) ||
			(skill == Skills::Heal && bag.hp == maxHp)) return 0;
		bag.mp -= mana;
		if (gloveSkill)
		{
			CancelBoxing();
			const uint64 start = (std::max<uint64>)(ready[a], now);
			if (a == Sway)
			{
				ready[a] = start + 500;
				evade = now + Skills::Power(skill, rank) / 10;
			}
			else
			{
				// 시전 시 한 번만 비용을 내고, 오른손까지 나가면 마지막 타격에서 대기 시간을 연장한다.
				ready[a] = start + GloveMotionMs + GloveSkillCooldownMs;
				armed = a;
				launch = start + GloveImpactMs;
			}
			return 1;
		}
		ready[a] = now + Skills::CooldownMs(skill);
		if (skill == Skills::Heal) { bag.hp = (std::min)(maxHp, bag.hp + Skills::Power(skill, rank)); heal = now + 750; }
		else if (skill == Skills::Dodge) evade = now + Skills::Power(skill, rank);
		else { armed = a; launch = now + 1200; }
		return 1;
	}
	if ((op == Trade || op == Drink) && (a == 1 || a == 2))
	{
		auto& n = a == 1 ? bag.red : bag.blue;
		if (op == Trade)
		{
			if (map.merchantX < 0 || abs(cell.x-map.merchantX) > 3 || abs(cell.y-map.merchantY) > 4 ||
				!b || b < -n || b > INT_MAX-n) return 0;
			int64 cash = bag.money - int64(b) * (b > 0 ? 50 : 25);
			if (cash < 0 || cash > INT_MAX) return 0;
			bag.money = int(cash);
			n += b;
			return 1;
		}
		int cap = maxHp + (a == 2 ? 50 : 0);
		auto& stat = a == 1 ? bag.hp : bag.mp;
		if (!n || now < potionReady[a-1] || stat >= cap) return 0;
		stat = (std::min)(cap, stat+30);
		potionReady[a-1] = now + 1000;
		--n;
		return 1;
	}
	if (op >= Rod && op <= Food && counter)
	{
		if (op == Bait && unsigned(a) >= 3) return 0;
		int price = op == Rod ? Fishing::RodPrice : op == Bait ? Fishing::Price(Fishing::Baits[a]) : 10;
		auto& n = op == Rod ? bag.rod : op == Bait ? bag.bait[a] : bag.food;
		int amount = op == Bait ? 5 : 1;
		if (bag.money < price || (op == Rod && n) || n > INT_MAX-amount) return 0;
		bag.money -= price;
		n += amount;
		return 1;
	}
	if (op >= Deposit && op <= Feed && (map.id != VillageMap::HeroHomeId || player.IsVisiting())) return 0;
	if ((op == SellFish && counter) || op == Deposit)
	{
		if (unsigned(a) >= 6 || !bag.fish[a]) return 0;
		auto r = bag.raised + a*3;
		int fresh = bag.fish[a] - r[0] - r[1] - r[2];
		int stage = op == SellFish ? (r[2] ? 3 : fresh ? 0 : r[0] ? 1 : 2) : (r[1] ? 2 : r[0] ? 1 : fresh ? 0 : 3);
		if (op == SellFish)
		{
			int price = Fishing::SalePrice(UnityFish(a), stage == 3);
			if (bag.money > INT_MAX-price) return 0;
			bag.money += price;
		}
		else
		{
			if (unsigned(b) >= 3 || bag.tank[b][0]) return 0;
			bag.tank[b][0] = a+1;
			bag.tank[b][1] = stage;
		}
		if (stage) --r[stage-1];
		--bag.fish[a];
		return 1;
	}
	if (op == Withdraw && unsigned(a) < 3)
	{
		auto& t = bag.tank[a];
		int i = t[0]-1;
		if (i < 0 || bag.fish[i] == INT_MAX) return 0;
		++bag.fish[i];
		if (t[1]) ++bag.raised[3*i+t[1]-1];
		t[0] = t[1] = 0;
		return 1;
	}
	if (op == Feed)
	{
		int64 day = room.World().clock.Now() / DayClock::DayMs;
		if (!bag.food || day <= bag.fed) return 0;
		bool grew = false;
		for (auto& t : bag.tank) if (t[0] && t[1] < 3) { ++t[1]; grew = true; }
		if (!grew) return 0;
		--bag.food;
		bag.fed = day;
		return 1;
	}
	if (op == Arcade && unsigned(b) <= 1 && unsigned(a) < 3 && VillageMap::IsArcadeMachine(map.id, cell.x, cell.y))
	{
		if (b == 1)
		{
			if (bag.money < VillageMap::ArcadePrice || bag.money > INT_MAX-(VillageMap::ArcadePrize - VillageMap::ArcadePrice)) return 0;
			bag.money -= VillageMap::ArcadePrice;
			paid = true;
			wins = losses = 0;
		}
		if (!paid) return 0;
		static thread_local std::mt19937 rng(std::random_device{}());
		int cpu = std::uniform_int_distribution<int>(0,2)(rng);
		int result = (a-cpu+3)%3;
		if (result == 1) ++wins;
		if (result == 2) ++losses;
		if (wins == VillageMap::ArcadeGoal) bag.money += VillageMap::ArcadePrize;
		if (wins == VillageMap::ArcadeGoal || losses == VillageMap::ArcadeGoal) paid = false;
		return 1+cpu;
	}
	return 0;
}
