using System;
using UnityEngine;

namespace Beak.World
{
    // 기존 PC판의 아이템 번호를 유지해 보유 수량을 상점의 표시 순서와 분리한다.
    public enum Potion { None, HP, MP }

    public sealed partial class PlayerInventory
    {
        public const int ExperiencePerLevel = 100, PotionAmount = 30, SlotCount = 4;
        public const int KillExperience = 10, KillMoney = 50;
        public const float PotionCooldown = 1f;
        const int CurrentVersion = 11;
        const int OriginalFishCount = 4;

        [Serializable]
        struct Record
        {
            public int version;
            public Location location;
            public int money;
            public bool rod, rodEquipped;
            // 이전 저장의 기본값 0은 미선택이고 실제 미끼 번호는 1부터 시작한다.
            public int selectedBait;
            public int[] bait, fish, longest;
            public long[] catches;
            public bool[] imported;
            public TankFish[] tank;
            public int[] raised;
            public int food;
            public long fedDay;
            public long sleepOffsetMs;
            public long summerStart;
            public int hpPotions;
            public int mpPotions;
            public int hp, mp;
            public Potion[] items;
            public Skill[] skills;
            public Skill[] unarmedSlots, gloveSlots, bowSlots;
            public PlayerEquipment equipment;
            public int experience;
            public int[] skillRanks;

            // 남은 포인트는 별도 저장하지 않는다. 누적 경험치와 강화 내역으로 매번 같은 값을 얻는다.
            public int SkillPoints
            {
                get
                {
                    int points = Level - 1;
                    for (int i = (int)Skill.Heal; i < skillRanks.Length; i++)
                        points -= skillRanks[i] - 1;
                    return points;
                }
            }

            // PC판과 같은 누적 경험치만 저장한다. 레벨과 기본 능력치는 불러올 때도 같은 식으로 계산한다.
            public int Level => 1 + experience / ExperiencePerLevel;
            public int MaxHP => 50 + (Level - 1) * 10;
            public int MaxMP => 100 + (Level - 1) * 10;
        }

        readonly string key;
        Record record;
        // 대기 시간은 슬롯이 아니라 종류에 귀속시켜 재배치로 우회할 수 없게 한다.
        readonly double[] potionReady = new double[(int)Potion.MP + 1];
        readonly double[] skillReady = new double[SkillInfo.CooldownCount];
        double dodgeUntil, healUntil;

        // 이전 저장본에는 위치가 없으므로 맵 번호 0을 옥탑방에서 시작하는 값으로 사용한다.
        [Serializable]
        internal struct Location
        {
            public int mapId, facing;
            public Vector2 position;
        }

        internal Location LastLocation => record.location;

        internal bool SaveLocation(Location location)
        {
            if (!Available || HP == 0) return false;
            var next = record;
            next.location = location;
            // 위치만 바뀌었을 때는 장비창을 갱신하거나 퀵슬롯 알림을 닫지 않는다.
            return Save(next, false);
        }

        public int Money => record.money;
        public const int ArcadeCost = 100, ArcadePrize = 200;

        internal bool TryStartArcade()
        {
            // 입장료를 낸 뒤 상금까지 받을 수 있는 잔액 범위인지 먼저 확인한다.
            if (!Available || HP == 0 || Money < ArcadeCost || Money - ArcadeCost > int.MaxValue - ArcadePrize)
                return false;
            var next = record;
            next.money -= ArcadeCost;
            return Save(next);
        }

        internal bool TryCollectArcadePrize()
        {
            if (!Available || Money > int.MaxValue - ArcadePrize) return false;
            var next = record;
            next.money += ArcadePrize;
            return Save(next);
        }

        public PlayerEquipment Equipment => record.equipment;
        public int Level => record.Level;
        public int SkillPoints => Available ? record.SkillPoints : 0;
        public int LevelExperience => record.experience % ExperiencePerLevel;
        public int MaxHP => record.MaxHP;
        public int MaxMP => record.MaxMP;
        public int Attack => AttackWith(Equipment);
        public int AttackWith(PlayerEquipment gear) => 20 + (Level - 1) * 2 + gear.AttackBonus;
        public int HP => record.hp;
        public int MP => record.mp;
        public bool Available => record.version == CurrentVersion;
        internal bool Healing => Time.timeAsDouble < healUntil;
        public bool Dodging => Time.timeAsDouble < dodgeUntil;
        public int Revision { get; private set; }
        internal long SleepOffset => record.sleepOffsetMs;
        internal long SummerStart => record.summerStart;

        public PlayerInventory(string characterId, PlayerWeapon startingWeapon = PlayerWeapon.Unarmed,
            bool preview = false, bool temporary = false)
        {
            // 연습 기록은 진행 중의 장비와 보상만 보관하고 기기의 캐릭터 저장소와 분리한다.
            key = temporary ? null : "Beak.Inventory." + characterId;
            try
            {
                Record saved = key != null && PlayerPrefs.HasKey(key)
                    ? JsonUtility.FromJson<Record>(PlayerPrefs.GetString(key))
                    : new Record { version = 1, money = 500 };

                if (saved.money < 0 || saved.hpPotions < 0 || saved.mpPotions < 0 ||
                    saved.sleepOffsetMs < 0 || saved.sleepOffsetMs > long.MaxValue / 2) return;
                // 기존 상점 기록은 돈과 수량을 그대로 두고, 다음 저장 때 새 필드만 추가한다.
                if (saved.version == 1)
                {
                    saved.version = 2;
                    saved.hp = saved.MaxHP;
                    saved.mp = saved.MaxMP;
                    saved.items = new[] { Potion.HP, Potion.MP, Potion.None, Potion.None };
                    saved.skills = new[] { Skill.Heal, Skill.Punch, Skill.Shot, Skill.Dodge };
                }

                // 상점과 퀵슬롯 기록에는 무기가 없었다. 최초 한 번만 프리팹의 시작 무기를 가져온다.
                if (saved.version == 2)
                {
                    saved.version = 3;
                    saved.equipment = new PlayerEquipment { weapon = (Gear)startingWeapon };
                }

                if (saved.version == 3)
                {
                    saved.version = 4;
                    saved.experience = 0;
                }

                if (saved.version == 4)
                {
                    // 기존 Unity 캐릭터는 회피까지 사용할 수 있었다. 등록 위치와 무관하게 모두 1단계로 이어받는다.
                    saved.version = 5;
                    saved.skillRanks = new int[SkillInfo.Count];
                    for (int i = (int)Skill.Basic; i < saved.skillRanks.Length; i++) saved.skillRanks[i] = 1;
                }

                if (saved.version == 5)
                {
                    saved.version = 6;
                    saved.rod = false;
                    saved.bait = new int[Fishing.Baits.Length];
                    saved.fish = new int[OriginalFishCount];
                    saved.longest = new int[OriginalFishCount];
                }
                if (saved.version == 6)
                {
                    int count = OriginalFishCount;
                    if (saved.fish?.Length != count || saved.longest?.Length != count) return;
                    saved.catches = new long[count];
                    saved.imported = new bool[count];
                    // 이전 버전은 판매량을 저장하지 않았다. 전부 팔았어도 최장 기록이 있으면 최소 한 마리는 잡았다.
                    for (int i = 0; i < count; i++)
                    {
                        if (saved.longest[i] == 0) continue;
                        saved.imported[i] = true;
                        saved.catches[i] = Math.Max(1, saved.fish[i]);
                    }
                    saved.version = 7;
                }
                if (saved.version == 7)
                {
                    saved.tank = new TankFish[TankSize];
                    saved.raised = new int[OriginalFishCount * FullGrowth];
                    saved.fedDay = -1;
                    saved.version = 8;
                }
                if (saved.version == 8 || saved.version == 9)
                {
                    // 8판은 네 어종, 9판은 빙어까지 저장했다. 기존 어종 번호와 어항 성장 기록을 유지한다.
                    int previous = saved.version == 8 ? OriginalFishCount : 5;
                    if (saved.fish?.Length != previous || saved.longest?.Length != previous ||
                        saved.catches?.Length != previous || saved.imported?.Length != previous ||
                        saved.raised?.Length != previous * FullGrowth) return;
                    int count = Fishing.Species.Length;
                    Array.Resize(ref saved.fish, count);
                    Array.Resize(ref saved.longest, count);
                    Array.Resize(ref saved.catches, count);
                    Array.Resize(ref saved.imported, count);
                    Array.Resize(ref saved.raised, count * FullGrowth);
                    saved.version = 10;
                }
                bool migrateBoxing = saved.version == 10;
                if (migrateBoxing) saved.version = CurrentVersion;
                if (saved.version != CurrentVersion || !ValidFishing(saved) || !ValidTank(saved) ||
                    !saved.equipment.Valid || saved.experience < 0 ||
                    (uint)saved.hp > saved.MaxHP || (uint)saved.mp > saved.MaxMP ||
                    saved.items?.Length != SlotCount || saved.skills?.Length != SlotCount ||
                    saved.skillRanks?.Length != SkillInfo.Count || saved.skillRanks[0] != 0 ||
                    saved.skillRanks[(int)Skill.Basic] != 1) return;
                for (int i = (int)Skill.Heal; i < saved.skillRanks.Length; i++)
                    if (saved.skillRanks[i] < 1 || saved.skillRanks[i] > SkillInfo.MaxRank) return;
                if (saved.SkillPoints < 0) return;

                for (int i = 0; i < SlotCount; i++)
                {
                    Potion item = saved.items[i];
                    Skill skill = saved.skills[i];
                    if (item != Potion.None && (item != Potion.HP && item != Potion.MP ||
                        Array.IndexOf(saved.items, item) != i)) return;
                    if (migrateBoxing && (int)skill == 6)
                    {
                        saved.skills[i] = Skill.None;
                        continue;
                    }
                    if (skill != Skill.None && (skill == Skill.Basic || SkillInfo.For(skill).Name == null ||
                        Array.IndexOf(saved.skills, skill) != i)) return;
                }
                // 예전 공용 배치에서 해당 무기에 맞지 않는 칸만 교체한다.
                saved.unarmedSlots = Layout(saved.unarmedSlots, saved.skills, PlayerWeapon.Unarmed);
                saved.gloveSlots = Layout(saved.gloveSlots, saved.skills, PlayerWeapon.Gloves);
                saved.bowSlots = Layout(saved.bowSlots, saved.skills, PlayerWeapon.Bow);
                // 사용자가 직접 비운 칸은 유지하고, 이전 저장을 처음 옮길 때만 어퍼컷을 배치한다.
                if (migrateBoxing && Array.IndexOf(saved.gloveSlots, Skill.Uppercut) < 0)
                {
                    int empty = Array.IndexOf(saved.gloveSlots, Skill.None);
                    if (empty >= 0) saved.gloveSlots[empty] = Skill.Uppercut;
                }
                record = saved;
                // 기존 캐릭터도 처음 계절을 적용한 날짜를 보관한다. 수면으로 넘긴 시간도 포함한다.
                if (record.summerStart <= 0)
                {
                    record.summerStart = (DateTimeOffset.UtcNow.ToUnixTimeMilliseconds() + record.sleepOffsetMs)
                        / (VillageClock.DaySeconds * 1000);
                    if (!preview) Save(record);
                }
            }
            catch (ArgumentException)
            {
                // 읽지 못한 기록은 초기값으로 덮어쓰지 않는다.
                record = default;
            }
        }

        public bool TryGainExperience(int amount)
        {
            if (!Available || amount <= 0 || amount > int.MaxValue - record.experience) return false;
            return TryReward(amount, 0);
        }

        public bool TryDefeatMonster()
        {
            if (!Available || HP == 0) return false;
            return TryReward(KillExperience, KillMoney);
        }

        bool TryReward(int experience, int money)
        {
            if (Online) return false;
            // 한 번의 처치로 받은 경험치와 돈, 레벨업에 따른 회복을 같은 기록에 반영한다.
            var next = record;
            next.experience += Math.Min(experience, int.MaxValue - next.experience);
            next.money += Math.Min(money, int.MaxValue - next.money);
            // 레벨이 오르면 늘어난 최대치만큼만 채우고, 쓰러진 상태는 유지한다.
            if (HP > 0) next.hp += next.MaxHP - MaxHP;
            next.mp += next.MaxMP - MaxMP;
            return Save(next);
        }

        internal bool RecoverAtBed(int amount)
        {
            if (!Available || HP == 0 || amount <= 0) return false;
            if (Online || HP == MaxHP && MP == MaxMP) return true;
            var next = record;
            next.hp += Math.Min(amount, MaxHP - HP);
            next.mp += Math.Min(amount, MaxMP - MP);
            return Save(next);
        }

        internal bool TrySleepUntil(long morning)
        {
            return FinishNight(Math.Max(0, morning - VillageClock.Now));
        }

        internal bool FinishNight(long skippedMs)
        {
            if (!Available || HP == 0 || skippedMs < 0 || skippedMs > VillageClock.DaySeconds * 1000) return false;
            var next = record;
            next.sleepOffsetMs += skippedMs;
            next.hp = MaxHP;
            next.mp = MaxMP;
            return Save(next);
        }

        public bool TryRevive(out int lost, bool visiting = false)
        {
            lost = 0;
            if (!Available || HP != 0) return false;
            // 사망 저장 직후 종료해도 차감과 부활은 한 번만 처리한다. 이전 레벨의 경험치는 보호한다.
            var next = record;
            int penalty = LevelExperience / 10;
            next.experience -= penalty;
            if (!visiting) next.location = default;
            next.hp = next.MaxHP;
            if (!Commit(next, BagAction.Revive)) return false;
            dodgeUntil = 0;
            lost = penalty;
            return true;
        }

        public int SkillRank(Skill skill)
        {
            int source = (int)SkillInfo.RankSource(skill);
            return Available && (uint)source < SkillInfo.Count ? record.skillRanks[source] : 0;
        }

        public bool CanUpgrade(Skill skill)
        {
            Skill source = SkillInfo.RankSource(skill);
            return source >= Skill.Heal && source <= Skill.Dodge &&
                SkillPoints > 0 && SkillRank(source) < SkillInfo.MaxRank;
        }

        public bool TryUpgradeSkill(Skill skill)
        {
            if (!CanUpgrade(skill)) return false;
            skill = SkillInfo.RankSource(skill);
            var next = record;
            next.skillRanks = (int[])record.skillRanks.Clone();
            next.skillRanks[(int)skill]++;
            return Commit(next, BagAction.Upgrade, (int)skill);
        }

        public int SkillAttack(Skill skill)
        {
            var info = SkillInfo.For(skill, Equipment.Weapon);
            return info.Directional ? Attack + info.Power(SkillRank(skill)) : Attack;
        }

        public bool TryToggleGear(Gear item)
        {
            var choice = GearInfo.For(item);
            if (!Available || choice.Item == Gear.None) return false;
            var next = record;
            next.equipment = Equipment.Toggle(choice);
            return Save(next);
        }

        // 연습용 무한 포션은 실제 보유 수량과 분리해 거래나 저장에 반영되지 않게 한다.
        internal bool UnlimitedPotions { get; private set; }
        internal bool HasPotion(Potion item) => UnlimitedPotions
            ? item is Potion.HP or Potion.MP
            : Count(item) > 0;

        public int Count(Potion item) => item switch
        {
            Potion.HP => record.hpPotions,
            Potion.MP => record.mpPotions,
            _ => 0
        };

        public Potion ItemAt(int slot) => Available && (uint)slot < SlotCount ? record.items[slot] : Potion.None;
        static Skill[] Layout(Skill[] stored, Skill[] legacy, PlayerWeapon weapon)
        {
            var result = new Skill[SlotCount];
            bool migrate = stored?.Length != SlotCount;
            if (migrate && legacy[0] == Skill.Heal && legacy[1] == Skill.Punch &&
                legacy[2] == Skill.Shot && legacy[3] == Skill.Dodge)
                return weapon switch
                {
                    PlayerWeapon.Bow => new[] { Skill.Shot, Skill.None, Skill.Dodge, Skill.Heal },
                    PlayerWeapon.Gloves => new[] { Skill.Uppercut, Skill.Hook, Skill.Sway, Skill.Heal },
                    _ => new[] { Skill.None, Skill.Punch, Skill.Dodge, Skill.Heal }
                };
            for (int i = 0; i < SlotCount; i++)
            {
                Skill skill = migrate ? legacy[i] : stored[i];
                if (weapon == PlayerWeapon.Gloves)
                {
                    if (skill == Skill.Punch) skill = Skill.Hook;
                    if (skill == Skill.Dodge) skill = Skill.Sway;
                }
                if (skill >= Skill.Heal && SkillInfo.Compatible(skill, weapon)
                    && Array.IndexOf(result, skill) < 0) result[i] = skill;
            }
            return result;
        }

        Skill[] Slots(PlayerWeapon weapon) => weapon switch
        {
            PlayerWeapon.Bow => record.bowSlots,
            PlayerWeapon.Gloves => record.gloveSlots,
            _ => record.unarmedSlots
        };

        public Skill SkillAt(int slot) => SkillAt(slot, Equipment.Weapon);
        internal Skill SkillAt(int slot, PlayerWeapon weapon) =>
            Available && (uint)slot < SlotCount ? Slots(weapon)[slot] : Skill.None;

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

        public bool BindSkill(int slot, Skill skill) => BindSkill(slot, skill, Equipment.Weapon);

        internal bool BindSkill(int slot, Skill skill, PlayerWeapon weapon)
        {
            if (!Available || (uint)slot >= SlotCount || skill == Skill.Basic ||
                !SkillInfo.Compatible(skill, weapon)) return false;
            var next = record;
            var layout = Assign(Slots(weapon), slot, skill);
            if (weapon == PlayerWeapon.Bow) next.bowSlots = layout;
            else if (weapon == PlayerWeapon.Gloves) next.gloveSlots = layout;
            else next.unarmedSlots = layout;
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
            return Commit(next, BagAction.Trade, (int)item, change);
        }

        public float Remaining(Potion item) => (uint)item < potionReady.Length
            ? (float)Math.Max(0, potionReady[(int)item] - Time.timeAsDouble) : 0;
        public float Remaining(Skill skill) => (uint)skill < skillReady.Length
            ? (float)Math.Max(0, skillReady[(int)skill] - Time.timeAsDouble) : 0;

        public bool TryUsePotion(Potion item, out string message)
        {
            if (!Available) { message = "소지품 기록을 확인해 주세요."; return false; }
            if (HP == 0) { message = "부활 중이에요."; return false; }
            if (!HasPotion(item)) { message = "포션이 없어요."; return false; }
            if (Remaining(item) > 0) { message = "포션이 아직 준비 중이에요."; return false; }
            bool hp = item == Potion.HP;
            int gain = Math.Min(PotionAmount, hp ? MaxHP - HP : MaxMP - MP);
            if (gain <= 0) { message = hp ? "체력이 가득 찼어요." : "마나가 가득 찼어요."; return false; }

            var next = record;
            if (hp) next.hp += gain;
            else next.mp += gain;
            if (!UnlimitedPotions)
            {
                if (hp) next.hpPotions--;
                else next.mpPotions--;
            }
            if (!Commit(next, BagAction.Drink, (int)item)) { message = "저장하지 못해 사용을 취소했어요."; return false; }
            potionReady[(int)item] = Time.timeAsDouble + PotionCooldown;
            message = hp ? $"체력 +{gain}" : $"마나 +{gain}";
            return true;
        }

        public bool TryCast(Skill skill, out string message)
        {
            var weapon = Equipment.Weapon;
            var info = SkillInfo.For(skill, weapon);
            if (!Available || HP == 0 || info.Name == null) { message = "스킬을 사용할 수 없어요."; return false; }
            if (!SkillInfo.Compatible(skill, weapon))
            {
                message = skill switch
                {
                    Skill.Shot => "활을 장착해야 해요.",
                    Skill.Punch => "맨손으로만 원투어퍼를 쓸 수 있어요.",
                    Skill.Dodge => "권투 장갑을 끼면 스웨이를 사용해요.",
                    _ => "권투 장갑을 장착해야 해요."
                };
                return false;
            }
            if (Remaining(skill) > 0) { message = "아직 준비 중이에요."; return false; }
            if (MP < info.Mana) { message = "마나가 부족해요."; return false; }
            if (skill == Skill.Heal && HP == MaxHP) { message = "체력이 가득 찼어요."; return false; }

            var next = record;
            next.mp -= info.Mana;
            if (skill == Skill.Heal) next.hp = Math.Min(MaxHP, HP + info.Power(SkillRank(skill)));
            message = skill == Skill.Heal ? $"응급처치   체력 +{next.hp - HP}" : info.Name;
            if (info.Mana > 0 && !Commit(next, BagAction.Cast, (int)skill)) { message = "저장하지 못해 사용을 취소했어요."; return false; }
            if (SkillInfo.IsBoxingAttack(skill, weapon)) ExtendBoxingCooldown(skill, Time.timeAsDouble);
            else skillReady[(int)skill] = Time.timeAsDouble + info.Cooldown;
            if (skill == Skill.Heal) healUntil = Time.timeAsDouble + .75;
            if (skill == Skill.Dodge || skill == Skill.Sway)
                dodgeUntil = Time.timeAsDouble + info.Power(SkillRank(skill)) / 1000.0;
            return true;
        }

        // 오른손은 별도 시전이 아니므로 마나를 다시 차감하지 않고 마지막 동작 종료에 맞춰 대기만 연장한다.
        internal void ExtendBoxingCooldown(Skill skill, double handStartedAt)
        {
            var info = SkillInfo.For(skill, PlayerWeapon.Gloves);
            skillReady[(int)skill] = handStartedAt + SkillInfo.BoxingDuration + info.Cooldown;
        }

#if UNITY_EDITOR
        public bool DebugInvincible { get; set; }

        internal void ResetPracticeVitals()
        {
            if (key != null || !Available) return;
            UnlimitedPotions = true;
            record.hp = MaxHP;
            record.mp = MaxMP;
            dodgeUntil = healUntil = 0;
            Array.Clear(skillReady, 0, skillReady.Length);
            Array.Clear(potionReady, 0, potionReady.Length);
            Revision++;
        }
#endif
        public bool TryTakeDamage(int amount)
        {
#if UNITY_EDITOR
            if (DebugInvincible) return false;
#endif
            if (!Available || Dodging || amount <= 0 || HP == 0) return false;
            return ApplyServerDamage(Math.Max(1, amount - Equipment.Defence));
        }

        internal bool ApplyServerDamage(int amount)
        {
#if UNITY_EDITOR
            if (DebugInvincible) return false;
#endif
            if (!Available || amount <= 0 || HP == 0) return false;
            var next = record;
            // 서버가 방어력과 회피를 판정한 피해량은 두 번 차감하지 않는다.
            next.hp = Math.Max(0, HP - amount);
            return Save(next);
        }

        // 포션 수량과 회복량, 마나와 스킬 효과를 각각 같은 저장 단위로 처리한다.
        bool Persist(Record next)
        {
            if (key == null) return true;
            try
            {
                PlayerPrefs.SetString(key, JsonUtility.ToJson(next));
                PlayerPrefs.Save();
            }
            catch (PlayerPrefsException)
            {
                return false;
            }
            return true;
        }

        bool Save(Record next, bool notify = true)
        {
            if (pending == 0 && !Persist(next)) return false;
            record = next;
            if (notify) Revision++;
            return true;
        }
    }
}
