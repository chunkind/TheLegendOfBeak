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
        // 서버는 첫 명중 시점으로부터 180ms, 420ms 뒤에 후속타를 판정한다.
        // 첫 타격은 기본 공격과 같은 시점에 보내 연속 입력이 서버의 공격 간격에 걸리지 않게 한다.
        const float Windup = .08f;
        // 원투어퍼 세 동작의 길이. 모션 단계(PunchPhase)와 전체 길이가 같은 값을 쓴다.
        const float JabLength = .19f, CrossLength = .18f, UppercutLength = .36f;
        const float PunchLength = Windup + JabLength + CrossLength + UppercutLength;
        // 각 타격 시점(시작으로부터의 초). 첫 타격은 기본 공격과 같고 나머지는 각 동작의 가운데쯤이다.
        static readonly float[] PunchTimes = { ReleaseTime, .36f, .60f };
        int strikeIndex, swingIndex, confirmed;
        ForestChicken comboTarget;
        double freezeUntil;
        float heldTime;
        float PoseTime => Time.timeAsDouble < freezeUntil ? heldTime : (float)(Time.timeAsDouble - started);

        static float PunchPhase(float time, out int phase)
        {
            time = Mathf.Max(0, time - Windup);
            phase = time < JabLength ? 0 : time < JabLength + CrossLength ? 1 : 2;
            return phase switch
            {
                0 => time / JabLength,
                1 => (time - JabLength) / CrossLength,
                _ => (time - JabLength - CrossLength) / UppercutLength
            };
        }

        // 충돌 좌표는 유지하고 원투에 이어 마지막 주먹만 위로 치켜올린다.
        internal Vector2 Offset
        {
            get
            {
                if (move != Skill.Punch) return Vector2.zero;
                float t = Mathf.Clamp01(PunchPhase(PoseTime, out int phase));
                float reach = Mathf.Sin(Mathf.PI * t);
                if (phase < 2) return Directions[facing] * (reach * (phase == 0 ? .12f : .23f));
                return Directions[facing] * (.36f * reach) + Vector2.up * (.28f * reach * (2*t - .4f));
            }
        }
        bool sent, online, swung;
        AudioSource sound;
        AudioClip swing, punchHit, heavyHit, release, arrowHit, hurt, impact;

        float duration, distance, traveled;
        double started;
        Vector2 start;
        SpriteRenderer projectile;

        // 발사 뒤에 무기나 스킬 단계가 바뀌어도 공격을 시작했던 시점의 수치를 쓴다.
        public int Power { get; private set; }
        public bool Playing => frames != null && (distance > 0 || Time.timeAsDouble - started < duration);

        internal void InitializeAudio(GameObject owner)
        {
            sound = owner.AddComponent<AudioSource>();
            sound.playOnAwake = false;
            sound.spatialBlend = 0;
            swing = Resources.Load<AudioClip>("CombatAudio/Swing");
            punchHit = Resources.Load<AudioClip>("CombatAudio/PunchHit");
            heavyHit = Resources.Load<AudioClip>("CombatAudio/HeavyHit");
            release = Resources.Load<AudioClip>("CombatAudio/BowRelease");
            arrowHit = Resources.Load<AudioClip>("CombatAudio/ArrowHit");
            hurt = Resources.Load<AudioClip>("CombatAudio/Hurt");
        }

        void Play(AudioClip clip)
        {
            if (sound && clip && VillageInventory.EffectsEnabled) sound.PlayOneShot(clip);
        }

        // 피격과 공격 성공은 실제 피해가 발생한 경우에만 재생한다.
        internal void PlayHit(bool incoming)
        {
            if (incoming) { Play(hurt); return; }
            if (move != Skill.Punch) { Play(impact); return; }
            bool last = ++confirmed == 3;
            Play(last ? heavyHit : punchHit);
            if (last && Playing)
            {
                heldTime = (float)(Time.timeAsDouble - started);
                freezeUntil = Time.timeAsDouble + .05;
            }
        }

        public void Start(VillagePlayer owner, Skill skill, int direction)
        {
            Stop();
            Power = owner.Inventory.SkillAttack(skill);
            move = skill;
            rank = owner.Inventory.SkillRank(skill);
            sent = swung = false;
            online = owner.Friends.Online;
            facing = direction;
            started = Time.timeAsDouble;
            duration = skill == Skill.Punch ? PunchLength : SkillInfo.For(Skill.Basic).Cooldown;
            frames = owner.Inventory.Equipment.Weapon == PlayerWeapon.Bow ? bow : punch;
            start = owner.Feet;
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
            float progress = move == Skill.Punch ? PunchPhase(PoseTime, out _) : PoseTime / duration;
            int frame = Mathf.Clamp((int)(progress * Frames), 0, Frames - 1);
            column = (frames == bow ? PlayerOutfit.Bow : PlayerOutfit.Punch) + frame;
            return frames[facing * Frames + frame];
        }

        void TickPunch(VillagePlayer player, ForestCombat forest, float elapsed)
        {
            // 긴 프레임에도 각 타격은 정확히 한 번만 처리한다.
            while (swingIndex < PunchTimes.Length && elapsed >= PunchTimes[swingIndex] - .06f)
            {
                swingIndex++;
                Play(swing);
            }
            while (strikeIndex < PunchTimes.Length && elapsed >= PunchTimes[strikeIndex])
            {
                int index = strikeIndex++;
                if (!forest || distance <= 0) continue;
                if (index == 0)
                {
                    if (online) player.Friends.Strike(player.CurrentPose(), move, rank, facing);
                    else player.Friends.LocalStrike(move, facing, false);
                }
                if (online || (index > 0 && comboTarget == null)) continue;
                int light = Power * 3 / 10;
                int damage = index == 2 ? Power - light * 2 : light;
                comboTarget = forest.Strike(player, start, Directions[facing], 0, distance, damage,
                    comboTarget, index == 2 ? Impact.Uppercut : Impact.Light);
            }
            if (strikeIndex == PunchTimes.Length) distance = 0;
        }

        public void Tick(VillagePlayer player, ForestCombat forest)
        {
            if (frames == null || (swung && distance <= 0)) return;
            float elapsed = (float)(Time.timeAsDouble - started);
            if (move == Skill.Punch)
            {
                TickPunch(player, forest, elapsed);
                return;
            }
            // 주먹은 닿기 직전부터 바람 소리가 나며, 활은 시위를 놓는 순간 소리가 난다.
            if (!swung && elapsed >= (frames == bow ? ReleaseTime : ReleaseTime - .08f))
            {
                swung = true;
                Play(frames == bow ? release : swing);
            }
            if (distance <= 0 || elapsed < ReleaseTime) return;
            // 주먹은 뻗는 프레임에 한 번, 화살은 직전 위치부터 이번 위치까지 한 번씩만 검사한다.
            float to = frames == bow ? Mathf.Min(distance, (elapsed - ReleaseTime) * 24f) : distance;
            if (!sent && forest)
            {
                sent = true;
                // 서버 응답이 공격 동작보다 늦게 도착해도 발사한 무기의 소리를 쓴다.
                impact = frames == bow ? arrowHit : punchHit;
                if (online) player.Friends.Strike(player.CurrentPose(), move, rank, facing);
                else player.Friends.LocalStrike(move, facing, frames == bow);
            }
            bool hit = !online && forest && forest.Strike(player, start, Directions[facing], traveled, to, Power) != null;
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
            strikeIndex = swingIndex = confirmed = 0;
            comboTarget = null;
            freezeUntil = 0;
            frames = null;
            Power = 0;
            distance = traveled = 0;
            if (projectile) projectile.enabled = false;
        }
    }
}
