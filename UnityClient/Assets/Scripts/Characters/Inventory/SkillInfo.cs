namespace Beak.World
{
    // PC판 Common/Skills.h와 같은 번호를 사용한다. 기본 공격은 별도 버튼에서 처리한다.
    public enum Skill { None, Basic, Heal, Punch, Shot, Dodge }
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
        public const int Count = (int)Skill.Dodge + 1;
        public const int ShotRange = 6;

        // PC판의 회복량, 추가 공격력, 회피 시간(밀리초)을 같은 단계별 계산식으로 관리한다.
        public int Power(int rank) => rank > 0 ? initialPower + (rank - 1) * powerPerRank : 0;

        public static SkillInfo For(Skill skill) => skill switch
        {
            Skill.Basic => new SkillInfo("기본 공격", SkillGroup.Common, 0, .42f, 0, 0, true),
            Skill.Heal => new SkillInfo("응급처치", SkillGroup.Common, 12, 5, 20, 10),
            Skill.Punch => new SkillInfo("원투어퍼", SkillGroup.Martial, 8, 2, 10, 5, true),
            Skill.Shot => new SkillInfo("집중 사격", SkillGroup.Archery, 10, 3, 12, 6, true),
            Skill.Dodge => new SkillInfo("회피", SkillGroup.Common, 12, 6, 1500, 500),
            _ => default
        };

        public static bool Compatible(Skill skill, PlayerWeapon weapon) =>
            skill == Skill.Shot ? weapon == PlayerWeapon.Bow :
            skill != Skill.Punch || weapon != PlayerWeapon.Bow;
    }
}
