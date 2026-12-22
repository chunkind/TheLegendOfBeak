namespace Beak.World
{
    // PC판 Common/Skills.h와 같은 번호를 사용한다. 기본 공격은 별도 버튼에서 처리한다.
    public enum Skill { None, Basic, Heal, Punch, Shot, Dodge }
    public enum PlayerWeapon { Unarmed, Gloves, Bow }

    public readonly struct SkillInfo
    {
        public readonly string Name;
        public readonly int Mana;
        public readonly float Cooldown;
        public readonly bool Directional;

        SkillInfo(string name, int mana, float cooldown, bool directional = false)
        {
            Name = name;
            Mana = mana;
            Cooldown = cooldown;
            Directional = directional;
        }

        public const int HealAmount = 20;
        public const float DodgeDuration = 1.5f;
        public const int ShotRange = 6;

        public static SkillInfo For(Skill skill) => skill switch
        {
            Skill.Basic => new SkillInfo("기본 공격", 0, .42f, true),
            Skill.Heal => new SkillInfo("응급처치", 12, 5),
            Skill.Punch => new SkillInfo("강펀치", 8, 2, true),
            Skill.Shot => new SkillInfo("집중 사격", 10, 3, true),
            Skill.Dodge => new SkillInfo("회피", 12, 6),
            _ => default
        };

        public static bool Compatible(Skill skill, PlayerWeapon weapon) =>
            skill == Skill.Shot ? weapon == PlayerWeapon.Bow :
            skill != Skill.Punch || weapon != PlayerWeapon.Bow;
    }
}
