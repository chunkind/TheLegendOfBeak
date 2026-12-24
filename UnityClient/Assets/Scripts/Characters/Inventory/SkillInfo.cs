namespace Beak.World
{
    // 회피까지는 PC판 Common/Skills.h와 동일하다. 구버전 어퍼컷 번호 6은 재사용하지 않는다.
    public enum Skill { None, Basic, Heal, Punch, Shot, Dodge, Hook = 7, Uppercut, Sway }
    public enum PlayerWeapon { Unarmed, Gloves, Bow }
    public enum SkillGroup { All, Common, Martial, Archery }

    public readonly struct SkillInfo
    {
        public readonly string Name;
        public readonly int Mana;
        public readonly float Cooldown;
        public readonly bool Directional;
        public readonly SkillGroup Group;
        readonly int initialPower, powerPerRank;

        SkillInfo(string name, SkillGroup group, int mana, float cooldown, int power, int growth, bool directional = false)
        {
            Name = name;
            Group = group;
            initialPower = power;
            powerPerRank = growth;
            Mana = mana;
            Cooldown = cooldown;
            Directional = directional;
        }

        public const int MaxRank = 3;
        // 저장 기록과 서버 가방의 강화 단계는 기존 6칸을 공유하고, 재사용 시간만 기술별로 관리한다.
        public const int Count = (int)Skill.Dodge + 1;
        internal const int CooldownCount = (int)Skill.Sway + 1;
        public const int ShotRange = 6;
        const float BasicCooldown = .42f;
        public const float BoxingDuration = .18f;
        public const float BoxingHit = .10f;
        public const float FollowupWindow = .20f;

        internal static Skill RankSource(Skill skill) => skill switch
        {
            Skill.Hook or Skill.Uppercut => Skill.Punch,
            Skill.Sway => Skill.Dodge,
            _ => skill
        };

        public static bool IsBoxingAttack(Skill skill, PlayerWeapon weapon) =>
            weapon == PlayerWeapon.Gloves && (skill == Skill.Basic || skill == Skill.Hook || skill == Skill.Uppercut);

        // PC판의 회복량, 추가 공격력, 회피 시간(밀리초)을 같은 단계별 계산식으로 관리한다.
        public int Power(int rank) => rank > 0 ? initialPower + (rank - 1) * powerPerRank : 0;

        public static SkillInfo For(Skill skill) => For(skill, PlayerWeapon.Unarmed);

        public static SkillInfo For(Skill skill, PlayerWeapon weapon) => skill switch
        {
            Skill.Basic when weapon == PlayerWeapon.Gloves => new SkillInfo("잽", SkillGroup.Martial, 0, BasicCooldown / 2, 0, 0, true),
            Skill.Basic => new SkillInfo("기본 공격", SkillGroup.Common, 0, BasicCooldown, 0, 0, true),
            Skill.Heal => new SkillInfo("응급처치", SkillGroup.Common, 12, 5, 20, 10),
            Skill.Punch => new SkillInfo("원투어퍼", SkillGroup.Martial, 8, 2, 10, 5, true),
            Skill.Shot => new SkillInfo("집중 사격", SkillGroup.Archery, 10, 3, 12, 6, true),
            Skill.Dodge => new SkillInfo("회피", SkillGroup.Common, 12, 6, 1500, 500),
            Skill.Hook => new SkillInfo("훅", SkillGroup.Martial, 4, .5f, 10, 5, true),
            Skill.Uppercut => new SkillInfo("어퍼컷", SkillGroup.Martial, 4, .5f, 10, 5, true),
            Skill.Sway => new SkillInfo("스웨이", SkillGroup.Martial, 12, .5f, 150, 50),
            _ => default
        };

        public static bool Compatible(Skill skill, PlayerWeapon weapon) => skill switch
        {
            Skill.None or Skill.Basic or Skill.Heal => true,
            Skill.Shot => weapon == PlayerWeapon.Bow,
            Skill.Punch => weapon == PlayerWeapon.Unarmed,
            Skill.Dodge => weapon != PlayerWeapon.Gloves,
            Skill.Hook or Skill.Uppercut or Skill.Sway => weapon == PlayerWeapon.Gloves,
            _ => false
        };
    }
}
