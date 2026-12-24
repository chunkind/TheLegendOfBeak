using System;

namespace Beak.World
{
    public sealed partial class PlayerInventory
    {
        internal const int TankSize = 3, FullGrowth = 3, FoodCost = 10;
        // PC판의 게임 날짜 경계와 맞춘다. 접속을 종료해도 같은 날에는 다시 먹이지 못한다.
        internal static long TankDay => VillageClock.Day;
        internal long NextMealSeconds => Math.Max(0, (record.fedDay + 1) * VillageClock.DaySeconds - VillageClock.Now / 1000);
        internal int Food => record.food;

        [Serializable]
        internal struct TankFish
        {
            public int id, growth;
            public int Species => id - 1;
            public bool Empty => id == 0;
        }

        internal TankFish InTank(int slot) => Available ? record.tank[slot] : default;

        static bool ValidTank(Record saved)
        {
            if (saved.food < 0 || saved.tank?.Length != TankSize || saved.fedDay < -1 ||
                saved.fedDay >= long.MaxValue / VillageClock.DaySeconds - 1 ||
                saved.raised?.Length != Fishing.Species.Length * FullGrowth) return false;
            foreach (var fish in saved.tank)
                if ((uint)fish.id > Fishing.Species.Length || (uint)fish.growth > FullGrowth ||
                    (fish.Empty ? fish.growth != 0 : saved.catches[fish.Species] == 0)) return false;
            for (int i = 0; i < Fishing.Species.Length; i++)
            {
                long remaining = saved.fish[i];
                for (int j = 0; j < FullGrowth; j++)
                {
                    int n = saved.raised[i * FullGrowth + j];
                    if (n < 0) return false;
                    remaining -= n;
                }
                if (remaining < 0) return false;
            }
            return true;
        }

        internal bool BuyFood()
        {
            if (!Available || Money < FoodCost || Food == int.MaxValue) return false;
            var next = record;
            next.money -= FoodCost;
            next.food++;
            return Commit(next, BagAction.Food);
        }

        // 살림망 전체 수량에는 성장 중인 물고기도 포함된다. 단계가 있는 것만 따로 센다.
        int Raised(int species, int stage) => record.raised[species * FullGrowth + stage - 1];
        internal int Mature(int species) => Available ? Raised(species, FullGrowth) : 0;
        internal int SalePrice(int species) => Fishing.Species[species].price * (Mature(species) > 0 ? 2 : 1);

        int BagGrowth(int species, bool sell)
        {
            int fresh = Fish(species) - Mature(species);
            if (sell && Mature(species) > 0) return FullGrowth;
            // 다시 키울 때는 많이 자란 개체부터, 팔 때는 다 자란 개체 다음에 갓 잡은 개체부터 고른다.
            for (int stage = FullGrowth - 1; stage > 0; stage--)
            {
                int count = Raised(species, stage);
                if (!sell && count > 0) return stage;
                fresh -= count;
            }
            if (fresh > 0) return 0;
            for (int stage = 1; stage < FullGrowth; stage++)
                if (Raised(species, stage) > 0) return stage;
            return FullGrowth;
        }

        static void TransferFish(ref Record next, int species, int growth, int change)
        {
            next.fish = (int[])next.fish.Clone();
            next.fish[species] += change;
            if (growth == 0) return;
            next.raised = (int[])next.raised.Clone();
            next.raised[species * FullGrowth + growth - 1] += change;
        }

        internal bool MoveToTank(int slot, int species)
        {
            if (!Available || (uint)slot >= TankSize || (uint)species >= Fishing.Species.Length ||
                !InTank(slot).Empty || Fish(species) == 0) return false;
            var next = record;
            int growth = BagGrowth(species, false);
            TransferFish(ref next, species, growth, -1);
            next.tank = (TankFish[])record.tank.Clone();
            next.tank[slot] = new TankFish { id = species + 1, growth = growth };
            return Commit(next, BagAction.Deposit, species, slot);
        }

        internal bool TakeFromTank(int slot)
        {
            if (!Available || (uint)slot >= TankSize) return false;
            var fish = InTank(slot);
            if (fish.Empty || Fish(fish.Species) == int.MaxValue) return false;
            var next = record;
            TransferFish(ref next, fish.Species, fish.growth, 1);
            next.tank = (TankFish[])record.tank.Clone();
            next.tank[slot] = default;
            return Commit(next, BagAction.Withdraw, slot);
        }

        internal bool FeedTank()
        {
            long day = TankDay;
            if (!Available || Food < 1 || record.fedDay >= day) return false;
            var next = record;
            next.tank = (TankFish[])record.tank.Clone();
            bool grew = false;
            for (int i = 0; i < TankSize; i++)
            {
                if (next.tank[i].Empty || next.tank[i].growth == FullGrowth) continue;
                next.tank[i].growth++;
                grew = true;
            }
            if (!grew) return false;
            next.food--;
            next.fedDay = day;
            return Commit(next, BagAction.Feed);
        }
    }
}
