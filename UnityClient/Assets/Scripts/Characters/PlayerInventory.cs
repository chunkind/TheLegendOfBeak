using System;
using UnityEngine;

namespace Beak.World
{
    // 기존 PC판의 아이템 번호를 유지해 보유 수량을 상점의 표시 순서와 분리한다.
    public enum Potion { None, HP, MP }

    public sealed class PlayerInventory
    {
        public const int MaxHP = 50, MaxMP = 100, PotionAmount = 30, SlotCount = 4;
        public const float PotionCooldown = 1f;
        const int CurrentVersion = 2;

        [Serializable]
        struct Record
        {
            public int version;
            public int money;
            public int hpPotions;
            public int mpPotions;
            public int hp, mp;
            public Potion[] items;
            public Skill[] skills;
        }

        readonly string key;
        Record record;
        // 대기 시간은 슬롯이 아니라 종류에 귀속시켜 재배치로 우회할 수 없게 한다.
        readonly double[] potionReady = new double[(int)Potion.MP + 1];
        readonly double[] skillReady = new double[(int)Skill.Dodge + 1];
        double dodgeUntil;

        public int Money => record.money;
        public int HP => record.hp;
        public int MP => record.mp;
        public bool Available => record.version == CurrentVersion;
        public bool Dodging => Time.timeAsDouble < dodgeUntil;
        public int Revision { get; private set; }

        public PlayerInventory(string characterId)
        {
            key = "Beak.Inventory." + characterId;
            try
            {
                Record saved = PlayerPrefs.HasKey(key)
                    ? JsonUtility.FromJson<Record>(PlayerPrefs.GetString(key))
                    : new Record { version = 1, money = 500 };

                if (saved.money < 0 || saved.hpPotions < 0 || saved.mpPotions < 0) return;
                // 기존 상점 기록은 돈과 수량을 그대로 두고, 다음 저장 때 새 필드만 추가한다.
                if (saved.version == 1)
                {
                    saved.version = CurrentVersion;
                    saved.hp = MaxHP;
                    saved.mp = MaxMP;
                    saved.items = new[] { Potion.HP, Potion.MP, Potion.None, Potion.None };
                    saved.skills = new[] { Skill.Heal, Skill.Punch, Skill.Shot, Skill.Dodge };
                }

                if (saved.version != CurrentVersion || (uint)saved.hp > MaxHP || (uint)saved.mp > MaxMP ||
                    saved.items?.Length != SlotCount || saved.skills?.Length != SlotCount) return;
                for (int i = 0; i < SlotCount; i++)
                {
                    Potion item = saved.items[i];
                    Skill skill = saved.skills[i];
                    if (item != Potion.None && (item != Potion.HP && item != Potion.MP ||
                        Array.IndexOf(saved.items, item) != i)) return;
                    if (skill != Skill.None && (skill == Skill.Basic || SkillInfo.For(skill).Name == null ||
                        Array.IndexOf(saved.skills, skill) != i)) return;
                }
                record = saved;
            }
            catch (ArgumentException)
            {
                // 읽지 못한 기록은 초기값으로 덮어쓰지 않는다.
                record = default;
            }
        }

        public int Count(Potion item) => item switch
        {
            Potion.HP => record.hpPotions,
            Potion.MP => record.mpPotions,
            _ => 0
        };

        public Potion ItemAt(int slot) => Available && (uint)slot < SlotCount ? record.items[slot] : Potion.None;
        public Skill SkillAt(int slot) => Available && (uint)slot < SlotCount ? record.skills[slot] : Skill.None;

        // 이미 등록된 항목을 고르면 두 칸을 맞바꾼다. 저장이 실패해도 기존 배열은 바뀌지 않는다.
        static T[] Assign<T>(T[] tray, int slot, T value) where T : struct, Enum
        {
            T[] next = (T[])tray.Clone();
            int other = value.Equals(default(T)) ? -1 : Array.IndexOf(tray, value);
            if (other >= 0) next[other] = tray[slot];
            next[slot] = value;
            return next;
        }

        public bool BindItem(int slot, Potion item)
        {
            if (!Available || (uint)slot >= SlotCount || (uint)item > (uint)Potion.MP) return false;
            var next = record;
            next.items = Assign(record.items, slot, item);
            return Save(next);
        }

        public bool BindSkill(int slot, Skill skill)
        {
            if (!Available || (uint)slot >= SlotCount || skill == Skill.Basic ||
                (uint)skill > (uint)Skill.Dodge) return false;
            var next = record;
            next.skills = Assign(record.skills, slot, skill);
            return Save(next);
        }

        public static int Price(bool selling) => selling ? 25 : 50;

        public int Limit(Potion item, bool selling)
        {
            if (!Available || (item != Potion.HP && item != Potion.MP)) return 0;
            int count = Count(item);
            // 거래 후 소지금과 수량이 모두 정수 범위에 들어오는 한도만 허용한다.
            return selling ? Math.Min(count, (int.MaxValue - Money) / Price(true))
                           : Math.Min(Money / Price(false), int.MaxValue - count);
        }

        public bool TryTrade(Potion item, bool selling, int quantity)
        {
            if (quantity < 1 || quantity > Limit(item, selling)) return false;
            int change = selling ? -quantity : quantity;
            var next = record;
            next.money -= change * Price(selling);
            if (item == Potion.HP) next.hpPotions += change;
            else next.mpPotions += change;
            return Save(next);
        }

        public float Remaining(Potion item) => (uint)item < potionReady.Length
            ? (float)Math.Max(0, potionReady[(int)item] - Time.timeAsDouble) : 0;
        public float Remaining(Skill skill) => (uint)skill < skillReady.Length
            ? (float)Math.Max(0, skillReady[(int)skill] - Time.timeAsDouble) : 0;

        public bool TryUsePotion(Potion item, out string message)
        {
            if (!Available) { message = "소지품 기록을 확인해 주세요."; return false; }
            if (Count(item) <= 0) { message = "포션이 없어요."; return false; }
            if (Remaining(item) > 0) { message = "포션이 아직 준비 중이에요."; return false; }
            bool hp = item == Potion.HP;
            int gain = Math.Min(PotionAmount, hp ? MaxHP - HP : MaxMP - MP);
            if (gain <= 0) { message = hp ? "체력이 가득 찼어요." : "마나가 가득 찼어요."; return false; }

            var next = record;
            if (hp) { next.hpPotions--; next.hp += gain; }
            else { next.mpPotions--; next.mp += gain; }
            if (!Save(next)) { message = "저장하지 못해 사용을 취소했어요."; return false; }
            potionReady[(int)item] = Time.timeAsDouble + PotionCooldown;
            message = hp ? $"체력 +{gain}" : $"마나 +{gain}";
            return true;
        }

        public bool TryCast(Skill skill, PlayerWeapon weapon, out string message)
        {
            var info = SkillInfo.For(skill);
            if (!Available || info.Name == null) { message = "스킬을 사용할 수 없어요."; return false; }
            if (!SkillInfo.Compatible(skill, weapon))
            {
                message = skill == Skill.Shot ? "활을 장착해야 해요." : "활을 들고는 강펀치를 쓸 수 없어요.";
                return false;
            }
            if (Remaining(skill) > 0) { message = "아직 준비 중이에요."; return false; }
            if (MP < info.Mana) { message = "마나가 부족해요."; return false; }
            if (skill == Skill.Heal && HP == MaxHP) { message = "체력이 가득 찼어요."; return false; }

            var next = record;
            next.mp -= info.Mana;
            if (skill == Skill.Heal) next.hp = Math.Min(MaxHP, HP + SkillInfo.HealAmount);
            message = skill == Skill.Heal ? $"응급처치   체력 +{next.hp - HP}" : info.Name;
            if (info.Mana > 0 && !Save(next)) { message = "저장하지 못해 사용을 취소했어요."; return false; }
            skillReady[(int)skill] = Time.timeAsDouble + info.Cooldown;
            if (skill == Skill.Dodge) dodgeUntil = Time.timeAsDouble + SkillInfo.DodgeDuration;
            return true;
        }

        public bool TryTakeDamage(int amount)
        {
            if (!Available || Dodging || amount <= 0 || HP == 0) return false;
            var next = record;
            next.hp = Math.Max(0, HP - amount);
            return Save(next);
        }

        // 포션 수량과 회복량, 마나와 스킬 효과를 각각 같은 저장 단위로 처리한다.
        bool Save(Record next)
        {
            try
            {
                PlayerPrefs.SetString(key, JsonUtility.ToJson(next));
                PlayerPrefs.Save();
            }
            catch (PlayerPrefsException)
            {
                return false;
            }
            record = next;
            Revision++;
            return true;
        }
    }
}
