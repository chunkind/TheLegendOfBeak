using System;

namespace Beak.World
{
    // PC판의 장비 번호를 보존한다. 5~8번은 더 이상 쓰지 않는 한 벌 의상이다.
    public enum Gear
    {
        None, Gloves, Bow, Denim, Catcher,
        Windbreaker = 9, Sweatshirt, Parka, Jeans, TrackPants, QuiltedPants
    }

    public enum GearSlot { Weapon, Top, Bottom }

    public readonly struct GearInfo
    {
        // 목록 순서는 하리 아이콘의 열, 착용 시트의 네 방향 묶음과 일치한다.
        public const int ClothesStart = 4;
        static readonly GearInfo[] Catalogue =
        {
            new(Gear.Gloves, GearSlot.Weapon, "권투 장갑", 5),
            new(Gear.Bow, GearSlot.Weapon, "나무 활", 3),
            new(Gear.Denim, GearSlot.Top, "청조끼", 2),
            new(Gear.Catcher, GearSlot.Top, "포수 보호대", 4),
            new(Gear.Windbreaker, GearSlot.Top, "민트 바람막이", 1),
            new(Gear.Sweatshirt, GearSlot.Top, "노랑 맨투맨", 2),
            new(Gear.Parka, GearSlot.Top, "빨간 패딩", 3),
            new(Gear.Jeans, GearSlot.Bottom, "청바지", 2),
            new(Gear.TrackPants, GearSlot.Bottom, "체육복 바지", 1),
            new(Gear.QuiltedPants, GearSlot.Bottom, "누빔 바지", 3)
        };

        public readonly Gear Item;
        public readonly GearSlot Slot;
        public readonly string Name;
        public readonly int Bonus;

        GearInfo(Gear item, GearSlot slot, string name, int bonus)
        {
            Item = item;
            Slot = slot;
            Name = name;
            Bonus = bonus;
        }

        public static int Count => Catalogue.Length;
        public static GearInfo At(int index) => Catalogue[index];

        public static int IndexOf(Gear item)
        {
            for (int i = 0; i < Catalogue.Length; i++)
                if (Catalogue[i].Item == item) return i;
            return -1;
        }

        public static GearInfo For(Gear item)
        {
            int index = IndexOf(item);
            return index >= 0 ? Catalogue[index] : default;
        }
    }

    [Serializable]
    public struct PlayerEquipment
    {
        // 비어 있는 부위는 기본 몸체를 그대로 보여 주며 능력치 보너스도 없다.
        public Gear weapon, top, bottom;
        public PlayerWeapon Weapon => (PlayerWeapon)weapon;
        public int AttackBonus => GearInfo.For(weapon).Bonus;
        public int Defence => GearInfo.For(top).Bonus + GearInfo.For(bottom).Bonus;

        public Gear Worn(GearSlot slot) => slot switch
        {
            GearSlot.Weapon => weapon,
            GearSlot.Top => top,
            GearSlot.Bottom => bottom,
            _ => Gear.None
        };

        static bool Fits(Gear item, GearSlot slot)
        {
            var info = GearInfo.For(item);
            return item == Gear.None || (info.Item == item && info.Slot == slot);
        }

        internal bool Valid => Fits(weapon, GearSlot.Weapon) && Fits(top, GearSlot.Top) && Fits(bottom, GearSlot.Bottom);

        // 수치 비교와 실제 저장에서 동일한 교체 규칙을 쓰고 미리보기 중에는 원본을 바꾸지 않는다.
        public PlayerEquipment Toggle(GearInfo choice)
        {
            var next = this;
            var item = Worn(choice.Slot) == choice.Item ? Gear.None : choice.Item;
            switch (choice.Slot)
            {
                case GearSlot.Weapon: next.weapon = item; break;
                case GearSlot.Top: next.top = item; break;
                case GearSlot.Bottom: next.bottom = item; break;
            }
            return next;
        }
    }
}
