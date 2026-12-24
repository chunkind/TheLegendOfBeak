using UnityEngine;

namespace Beak.World
{
    internal static class Fishing
    {
        internal static readonly Vector2Int Counter = new(38, 61);
        public const int RodPrice = 300, Bundle = 5;
        public const int StormEel = 5, StormEelPercent = 3;
        public const float BiteSeconds = 2;
        // 저장 순서는 고정한다. 그림 번호는 겨울 빙어가 들어 있는 원본 도감의 행 번호다.
        public static readonly (string name, int price, string hint, int rare)[] Baits =
        {
            ("떡밥", 25, "붕어 · 잉어", 3),
            ("지렁이", 40, "메기 · 붕어", 5),
            ("민물새우", 60, "메기 · 잉어", 10)
        };
        public static readonly (string name, int price, int min, int max, int row)[] Species =
        {
            ("붕어", 40, 10, 40, 0), ("잉어", 80, 25, 90, 1),
            ("메기", 90, 20, 80, 2), ("쏘가리", 180, 18, 55, 4),
            ("빙어", 70, 6, 16, 3), ("번개장어", 500, 45, 85, 5)
        };

        public static int Roll(int bait, bool ice, bool storm)
        {
            // 같은 난수의 양끝을 사용해 폭우에도 미끼별 쏘가리 확률을 유지한다.
            int rare = Random.Range(0, 100);
            if (storm && rare >= 100 - StormEelPercent) return StormEel;
            if (rare < Baits[bait].rare) return 3;
            int roll = Random.Range(0, 100);
            return bait switch
            {
                0 => roll < 65 ? 0 : 1,
                1 when ice => roll < 70 ? 4 : 0,
                2 when ice => roll < 30 ? 4 : 1,
                1 => roll < 45 ? 2 : 0,
                _ => roll < 30 ? 2 : 1
            };
        }
    }

    public sealed partial class PlayerInventory
    {
        internal bool HasRod => Available && record.rod;
        internal bool RodEquipped => HasRod && record.rodEquipped;
        internal int SelectedBait => Available && record.selectedBait > 0 && record.selectedBait <= Fishing.Baits.Length
            ? record.selectedBait - 1 : -1;

        internal string TackleHint => !HasRod ? "낚시용품점 (38, 62)에서 낚싯대를 구입하세요." :
            !RodEquipped ? "장비 → 낚시에서 낚싯대를 장착하세요." :
            SelectedBait < 0 ? "장비 → 낚시에서 미끼를 선택하세요." :
            Bait(SelectedBait) == 0 ? "미끼가 없어요. 장비 → 낚시에서 바꿔 주세요." : null;

        internal bool SetTackle(bool equipped, int bait)
        {
            if (!HasRod || bait < -1 || bait >= Fishing.Baits.Length ||
                (bait >= 0 && bait != SelectedBait && Bait(bait) == 0)) return false;
            var next = record;
            next.rodEquipped = equipped;
            next.selectedBait = bait + 1;
            return Save(next);
        }

        internal int Bait(int i) => Available ? record.bait[i] : 0;
        internal int Fish(int i) => Available ? record.fish[i] : 0;
        internal int Longest(int i) => Available ? record.longest[i] : 0;
        internal long Catches(int i) => Available ? record.catches[i] : 0;
        internal bool Imported(int i) => Available && record.imported[i];

        static bool ValidFishing(Record saved)
        {
            if (saved.bait?.Length != Fishing.Baits.Length || saved.fish?.Length != Fishing.Species.Length ||
                saved.longest?.Length != Fishing.Species.Length || saved.catches?.Length != Fishing.Species.Length ||
                saved.imported?.Length != Fishing.Species.Length) return false;
            foreach (int n in saved.bait) if (n < 0) return false;
            for (int i = 0; i < saved.fish.Length; i++)
            {
                int length = saved.longest[i];
                var species = Fishing.Species[i];
                if (saved.catches[i] < saved.fish[i] || saved.catches[i] > uint.MaxValue ||
                    (length == 0) != (saved.catches[i] == 0) || (saved.imported[i] && length == 0)) return false;
                if (saved.fish[i] < 0 || (length == 0 ? saved.fish[i] > 0 :
                    length < species.min || length > species.max)) return false;
            }
            return true;
        }

        internal bool BuyRod()
        {
            if (!Available || HasRod || Money < Fishing.RodPrice) return false;
            var next = record;
            next.money -= Fishing.RodPrice;
            next.rod = true;
            return Commit(next, BagAction.Rod);
        }

        internal bool ChangeBait(int i, bool buy)
        {
            if (!Available || (uint)i >= Fishing.Baits.Length) return false;
            int price = buy ? Fishing.Baits[i].price : 0;
            if (Money < price || (buy ? Bait(i) > int.MaxValue - Fishing.Bundle : !HasRod || Bait(i) < 1))
                return false;
            // Record는 값 형식이지만 배열은 참조를 공유한다. 저장에 실패해도 기존 수량을 보존한다.
            var next = record;
            next.bait = (int[])record.bait.Clone();
            next.bait[i] += buy ? Fishing.Bundle : -1;
            next.money -= price;
            return Commit(next, BagAction.Bait, i);
        }

        internal bool LandFish(int i, int length)
        {
            if (!HasRod || (uint)i >= Fishing.Species.Length || Fish(i) == int.MaxValue ||
                length < Fishing.Species[i].min || length > Fishing.Species[i].max) return false;
            var next = record;
            next.fish = (int[])record.fish.Clone();
            next.longest = (int[])record.longest.Clone();
            next.catches = (long[])record.catches.Clone();
            if (next.catches[i] < uint.MaxValue) next.catches[i]++;
            next.fish[i]++;
            next.longest[i] = Mathf.Max(next.longest[i], length);
            return Save(next);
        }

        internal bool SellFish(int i)
        {
            if (!Available || (uint)i >= Fishing.Species.Length || Fish(i) == 0) return false;
            int price = SalePrice(i);
            if (Money > int.MaxValue - price) return false;
            var next = record;
            TransferFish(ref next, i, BagGrowth(i, true), -1);
            next.money += price;
            return Commit(next, BagAction.SellFish, i);
        }
    }
}
