using UnityEngine;

namespace Beak.World
{
    // 프레임의 방향 순서는 대기·걷기와 같은 위, 아래, 왼쪽, 오른쪽이다.
    [System.Serializable]
    public sealed class PlayerAttack
    {
        public Sprite[] punch, bow, arrows;

        static readonly Vector2[] Directions = { Vector2.up, Vector2.down, Vector2.left, Vector2.right };
        internal static Vector2 Direction(int index) => Directions[index];
        internal static float TravelLimit(VillageMap map, Vector2 start, int direction, float range)
        {
            for (float travel = .125f; travel <= range; travel += .125f)
                if (map.IsBlocked(VillageMap.Cell(start + Directions[direction] * travel))) return travel - .125f;
            return range;
        }

        const int Frames = 7;
        // 일곱 장 중 네 번째 동작에서 시위가 풀린다.
        const float ReleaseTime = .18f;
        Sprite[] frames;
        int facing, rank;
        Skill move;
        bool sent, online;
        float duration, distance, traveled;
        double started;
        Vector2 start;
        SpriteRenderer projectile;

        // 발사 뒤에 무기나 스킬 단계가 바뀌어도 공격을 시작했던 시점의 수치를 쓴다.
        public int Power { get; private set; }
        public bool Playing => frames != null && (distance > 0 || Time.timeAsDouble - started < duration);

        public void Start(VillagePlayer owner, Skill skill, int direction)
        {
            Stop();
            Power = owner.Inventory.SkillAttack(skill);
            move = skill;
            rank = owner.Inventory.SkillRank(skill);
            sent = false;
            online = owner.Friends.Online;
            facing = direction;
            started = Time.timeAsDouble;
            duration = SkillInfo.For(Skill.Basic).Cooldown;
            frames = owner.Inventory.Equipment.Weapon == PlayerWeapon.Bow ? bow : punch;
            start = owner.transform.position - owner.map.transform.position;
            int range = skill == Skill.Shot ? SkillInfo.ShotRange : 5;
            distance = frames == bow ? range : 1.5f;
            // 방향키 네 방향의 첫 벽까지만 진행한다. 벽 판정은 발 높이에서 하고 그림만 위에 띄운다.
            distance = TravelLimit(owner.map, start, facing, distance);
            if (frames != bow) return;

            // 같은 화살을 재사용하되 문과 충돌 타일 너머로 날아가지는 않게 한다.
            if (!projectile)
            {
                projectile = new GameObject("Arrow").AddComponent<SpriteRenderer>();
                projectile.sharedMaterial = owner.GetComponent<SpriteRenderer>().sharedMaterial;
                projectile.enabled = false;
            }
            // 화살은 의상 정렬 그룹 밖에서 날아가는 위치의 발밑 순서를 따른다.
            projectile.transform.SetParent(owner.map.transform, false);
            projectile.sprite = arrows[facing];
        }

        public Sprite Pose(out int column)
        {
            float elapsed = (float)(Time.timeAsDouble - started);
            int frame = Mathf.Min(Frames - 1, (int)(elapsed * Frames / duration));
            column = (frames == bow ? PlayerOutfit.Bow : PlayerOutfit.Punch) + frame;
            return frames[facing * Frames + frame];
        }

        public void Tick(VillagePlayer player, ForestCombat forest)
        {
            if (distance <= 0) return;
            float elapsed = (float)(Time.timeAsDouble - started);
            if (elapsed < ReleaseTime) return;
            // 주먹은 뻗는 프레임에 한 번, 화살은 직전 위치부터 이번 위치까지 한 번씩만 검사한다.
            float to = frames == bow ? Mathf.Min(distance, (elapsed - ReleaseTime) * 24f) : distance;
            if (!sent && forest)
            {
                sent = true;
                if (online) player.Friends.Strike(player.CurrentPose(), move, rank, facing);
                else player.Friends.LocalStrike(move, facing, frames == bow);
            }
            bool hit = !online && forest && forest.Strike(player, start, Directions[facing], traveled, to, Power);
            if (hit || to >= distance)
            {
                if (projectile) projectile.enabled = false;
                distance = 0;
                return;
            }

            traveled = to;
            Vector2 feet = start + Directions[facing] * traveled;
            projectile.transform.localPosition = (Vector2)Vector2Int.RoundToInt((feet + Vector2.up * .55f) *
                VillageMap.PixelsPerCell) / VillageMap.PixelsPerCell;
            projectile.sortingOrder = VillageMap.ActorOrder(feet.y) + 3;
            projectile.enabled = true;
        }

        internal void Dispose()
        {
            if (projectile) Object.Destroy(projectile.gameObject);
        }

        public void Stop()
        {
            frames = null;
            Power = 0;
            distance = traveled = 0;
            if (projectile) projectile.enabled = false;
        }
    }
}
