using UnityEngine;

namespace Beak.World
{
    // 프레임의 방향 순서는 대기·걷기와 같은 위, 아래, 왼쪽, 오른쪽이다.
    [System.Serializable]
    public sealed class PlayerAttack
    {
        public Sprite[] punch, bow, arrows;

        static readonly Vector2[] Directions = { Vector2.up, Vector2.down, Vector2.left, Vector2.right };
        const int Frames = 7;
        // 일곱 장 중 네 번째 동작에서 시위가 풀린다.
        const float ReleaseTime = .18f;
        Sprite[] frames;
        int facing;
        float duration, distance;
        double started;
        Vector3 start;
        SpriteRenderer projectile;

        public bool Playing => frames != null && Time.timeAsDouble - started < duration;

        public void Start(VillagePlayer owner, Skill skill, int direction)
        {
            Stop();
            facing = direction;
            started = Time.timeAsDouble;
            duration = SkillInfo.For(Skill.Basic).Cooldown;
            frames = owner.weapon == PlayerWeapon.Bow ? bow : punch;
            if (frames != bow) return;

            // 같은 화살을 재사용하되 문과 충돌 타일 너머로 날아가지는 않게 한다.
            if (!projectile)
            {
                projectile = new GameObject("Arrow").AddComponent<SpriteRenderer>();
                projectile.sharedMaterial = owner.GetComponent<SpriteRenderer>().sharedMaterial;
                projectile.enabled = false;
            }
            projectile.transform.SetParent(owner.transform, false);
            projectile.sprite = arrows[facing];
            start = owner.transform.position;
            int range = skill == Skill.Shot ? SkillInfo.ShotRange : 5;
            Vector2 feet = start - owner.map.transform.position;
            distance = 0;
            for (int step = 1; step <= range * 4; step++)
            {
                float travel = step / 4f;
                if (owner.map.IsBlocked(VillageMap.Cell(feet + Directions[facing] * travel))) break;
                distance = travel;
            }
        }

        public Sprite Pose()
        {
            float elapsed = (float)(Time.timeAsDouble - started);
            int frame = Mathf.Min(Frames - 1, (int)(elapsed * Frames / duration));
            return frames[facing * Frames + frame];
        }

        public void UpdateArrow(VillageMap map)
        {
            if (!projectile || distance <= 0) return;
            float travel = ((float)(Time.timeAsDouble - started) - ReleaseTime) * 24f;
            if (travel < 0) return;
            if (travel > distance)
            {
                projectile.enabled = false;
                distance = 0;
                return;
            }

            var feet = start + (Vector3)Directions[facing] * travel;
            projectile.transform.position = feet + Vector3.up * .55f;
            projectile.sortingOrder = VillageMap.ActorOrder(feet.y - map.transform.position.y) + 3;
            projectile.enabled = true;
        }

        public void Stop()
        {
            frames = null;
            distance = 0;
            if (projectile) projectile.enabled = false;
        }
    }
}
