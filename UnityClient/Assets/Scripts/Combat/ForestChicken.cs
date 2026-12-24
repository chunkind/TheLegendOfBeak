using UnityEngine;

namespace Beak.World
{
    // 방향은 원본 시트의 위·아래·왼쪽·오른쪽 순서다. 쪼기 다섯째 장에서만 피해를 판정한다.
    internal sealed class ForestChicken
    {
        public const int MaxHP = 50, Attack = 10;
        const float Ppu = VillageMap.PixelsPerCell;
        static readonly int[] IdleEnds = { 420, 630, 890, 1120, 1400, 1560, 1660, 2000 };
        static readonly int[] PeckEnds = { 100, 230, 440, 500, 580, 670, 780, 1000 };
        static readonly int[] HurtEnds = { 50, 120, 210, 300 };
        static readonly int[] DeathEnds = { 110, 250, 340, 410, 510, 620, 760, 1000 };

        internal ulong NetworkId;
        internal int PendingBoxingHit = -1;
        int boxingRow = -1;
        Vector2 contact;
        int netState = -1;
        float phase;
        readonly ForestCombat forest;
        readonly SpriteRenderer body, shadow, track, fill, effect;
        int hp, facing, fullHp;
        float idle, cooldown, peck, hit, stagger;
        bool pushed;
        internal void Stagger(float seconds)
        {
            stagger = Mathf.Max(stagger, seconds);
            peck = 0;
        }

        internal void Push(Vector2Int destination)
        {
            Target = destination;
            pushed = true;
            Stagger(.32f);
        }
        public bool Alive => hp > 0;
        public int HP => hp;
        internal double DefeatedAt { get; private set; }
        public double ReturnAt => DefeatedAt + ForestCombat.RespawnSeconds;
        public Vector2 Position { get; private set; }
        public Vector2Int Cell { get; private set; }
        public Vector2Int Target { get; private set; }

        public ForestChicken(ForestCombat forest, Transform parent, int index)
        {
            this.forest = forest;
            body = new GameObject($"Chicken {index + 1:00}").AddComponent<SpriteRenderer>();
            body.transform.SetParent(parent, false);
            shadow = Part("Shadow", forest.shadow, 0);
            track = Part("Health", forest.track, 52.5f);
            fill = Part("Remaining", forest.fill, 52.5f);
            effect = Part("Hit", null, 16.5f);
            body.gameObject.SetActive(false);
        }

        SpriteRenderer Part(string name, Sprite sprite, float height)
        {
            var part = new GameObject(name).AddComponent<SpriteRenderer>();
            part.transform.SetParent(body.transform, false);
            part.transform.localPosition = Vector2.up * (height / Ppu);
            part.sprite = sprite;
            return part;
        }

        public void Spawn(Vector2Int cell, int health = MaxHP)
        {
            Cell = Target = cell;
            Position = VillageMap.Center(cell);
            hp = fullHp = health;
            facing = Random.Range(0, 4);
            idle = Random.value * 2;
            pushed = false;
            stagger = hit = cooldown = peck = 0;
            PendingBoxingHit = boxingRow = -1;
            effect.enabled = track.enabled = fill.enabled = false;
            shadow.enabled = true;
            body.gameObject.SetActive(true);
            Draw(forest.idle, Frame(IdleEnds, idle));
        }

        public void Leave()
        {
            // 10초 안에 왕복해도 죽은 닭은 되살리지 않는다. 떠나기 직전의 쪼기는 취소한다.
            peck = hit = 0;
            PendingBoxingHit = boxingRow = -1;
            effect.enabled = false;
            if (!Alive) body.gameObject.SetActive(false);
        }

        public bool Hit(int power, int boxingHit = -1)
        {
            if (!Alive || power <= 0) return false;
            PendingBoxingHit = -1;
            BeginEffect(boxingHit);
            hp = Mathf.Max(0, hp - power);
            hit = .42f;
            track.enabled = fill.enabled = Alive;
            if (!Alive)
            {
                DefeatedAt = Time.timeAsDouble;
                peck = 0;
                return true;
            }
            // 원본 38픽셀 막대의 왼쪽 끝을 고정하고 정수 픽셀만큼 채운다.
            int width = Mathf.Max(1, Mathf.RoundToInt(hp * 38f / fullHp));
            fill.transform.localScale = new Vector3(width / 38f, 1, 1);
            fill.transform.localPosition = new Vector2((width - 38) * .5f, 52.5f) / Ppu;
            return false;
        }

        // 서버 개체는 수신한 칸 사이만 보간한다. 추적과 피해, 재등장은 서버가 결정한다.
        internal void Display(FriendSession.Monster bird, float dt)
        {
            bool spawn = NetworkId != bird.id;
            if (spawn)
            {
                Spawn(bird.cell);
                NetworkId = bird.id;
                netState = -1;
            }
            if (hp > bird.hp) Hit(hp - bird.hp, PendingBoxingHit);
            if (netState != bird.state) { netState = bird.state; phase = 0; }
            phase += dt;
            facing = bird.facing;
            Target = bird.cell;
            Position = Vector2.MoveTowards(Position, VillageMap.Center(Target), dt * 1.6f);
            Cell = VillageMap.Cell(Position);
            UpdateHit(dt);
            if (hit > .12f) Draw(forest.hurt, Frame(HurtEnds, .42f - hit));
            else if (netState == 2) Draw(forest.peck, Frame(PeckEnds, phase));
            else if (Position != VillageMap.Center(Target)) Draw(forest.move, (int)(phase * 8) % 4);
            else Draw(forest.idle, Frame(IdleEnds, phase % 2));
        }

        internal void Disappear(float dt)
        {
            if (NetworkId == 0) return;
            if (Alive) Hit(hp, PendingBoxingHit);
            UpdateHit(dt);
            float elapsed = (float)(Time.timeAsDouble - DefeatedAt);
            if (elapsed < 1) Draw(forest.death, Frame(DeathEnds, elapsed));
            else { NetworkId = 0; body.gameObject.SetActive(false); }
        }

        void BeginEffect(int code)
        {
            if (code < 0 || forest.boxingHit == null || forest.boxingHit.Length != 36)
            {
                boxingRow = -1;
                effect.transform.localRotation = Quaternion.identity;
                effect.transform.localPosition = Vector2.up * (16.5f / Ppu);
                return;
            }
            boxingRow = code / 4;
            int direction = code % 4;
            // 위를 보는 자세 기준으로 잽은 위로, 왼훅은 오른쪽으로 그렸다. 어퍼컷은 항상 화면 위로 솟는다.
            float angle = boxingRow >= 4 ? 0 : direction switch { 1 => 180, 2 => 90, 3 => -90, _ => 0 };
            effect.transform.localRotation = Quaternion.Euler(0, 0, angle);
            contact = (Vector2)Vector2Int.RoundToInt(Position * Ppu) / Ppu + Vector2.up * (16 / Ppu);
        }

        void UpdateHit(float dt)
        {
            if (hit > 0)
            {
                float elapsed = .42f - hit;
                hit = Mathf.Max(0, hit - dt);
                if (boxingRow >= 0)
                {
                    // 2타가 바로 이어져도 앞 타격의 불꽃이 남지 않도록 6장을 0.18초 안에 표시한다.
                    int frame = (int)(elapsed / .03f);
                    effect.enabled = frame < 6;
                    if (effect.enabled) effect.sprite = forest.boxingHit[boxingRow * 6 + frame];
                    return;
                }
                effect.enabled = hit > 0;
                effect.sprite = forest.hit[Mathf.Min(5, (int)((.42f - hit) / .07f))];
            }
        }

        public void Tick(ForestPaths paths, VillagePlayer player, Vector2 feet, float dt)
        {
            if (!body.gameObject.activeSelf) return;
            UpdateHit(dt);
            if (!Alive)
            {
                float elapsed = (float)(Time.timeAsDouble - DefeatedAt);
                if (elapsed >= 1) body.gameObject.SetActive(false);
                else Draw(forest.death, Frame(DeathEnds, elapsed));
                return;
            }

            if (stagger > 0 || pushed)
            {
                stagger = Mathf.Max(0, stagger - dt);
                if (pushed)
                {
                    var dest = VillageMap.Center(Target);
                    Position = Vector2.MoveTowards(Position, dest, 8 * dt);
                    if (Position == dest) { Cell = Target; pushed = false; }
                }
                Draw(forest.hurt, Frame(HurtEnds, Mathf.Min(.29f, .42f - hit)));
                return;
            }
            idle = (idle + dt) % 2;
            cooldown = Mathf.Max(0, cooldown - dt);
            Vector2 delta = feet - Position;
            bool safe = paths.Safe(player.CurrentCell);
            if (peck > 0)
            {
                // 준비 동작이 시작된 뒤에는 방향을 고정한다. 부리가 닿을 때 비켜나거나 회피할 수 있다.
                float before = peck;
                peck = Mathf.Max(0, peck - dt);
                if (before > .5f && peck <= .5f && !safe && InReach(delta, facing) && paths.ClearLine(Position, feet))
                    forest.Peck(player, feet);
            }
            else if (cooldown <= 0 && !safe && InReach(delta, Look(delta)) && paths.ClearLine(Position, feet))
            {
                facing = Look(delta);
                peck = 1;
            }
            else
            {
                if (Cell == Target && cooldown <= 0 && !safe)
                    Pursue(paths, player.CurrentCell);
                if (Cell != Target)
                {
                    var dest = VillageMap.Center(Target);
                    var next = Vector2.MoveTowards(Position, dest, 50f / Ppu * dt);
                    if (!ForestCombat.Touching(next, feet))
                    {
                        facing = Look(dest - Position);
                        Position = next;
                        if (Position == dest) Cell = Target;
                    }
                }
            }

            // 피격 동작이 쪼기나 이동 시간을 초기화하지 않게 표시만 잠시 바꾼다.
            if (hit > .12f) Draw(forest.hurt, Frame(HurtEnds, .42f - hit));
            else if (peck > 0) Draw(forest.peck, Frame(PeckEnds, 1 - peck));
            else if (Cell != Target) Draw(forest.move, (int)(idle * 8) % 4);
            else Draw(forest.idle, Frame(IdleEnds, idle));
        }

        void Pursue(ForestPaths paths, Vector2Int player)
        {
            var gap = player - Cell;
            if (Mathf.Abs(gap.x) + Mathf.Abs(gap.y) >= ForestPaths.Sight) return;
            int best = paths.Cost(Cell);
            if (best == int.MaxValue) return;
            foreach (var step in ForestPaths.Steps)
            {
                var next = Cell + step;
                int distance = paths.Cost(next);
                if (distance >= best || distance == 0 || forest.Reserved(next, this)) continue;
                best = distance;
                Target = next;
            }
            if (Target != Cell) cooldown = 1;
        }

        static int Look(Vector2 delta) => Mathf.Abs(delta.x) > Mathf.Abs(delta.y)
            ? (delta.x < 0 ? 2 : 3) : (delta.y > 0 ? 0 : 1);

        static bool InReach(Vector2 delta, int dir)
        {
            Vector2 forward = ForestPaths.Steps[dir];
            forward.y = -forward.y;
            float along = Vector2.Dot(delta, forward);
            return along > 0 && along <= 1.5f && Mathf.Abs(delta.x * forward.y - delta.y * forward.x) < .82f;
        }

        static int Frame(int[] ends, float time)
        {
            int i = 0;
            while (i < ends.Length - 1 && time * 1000 >= ends[i]) ++i;
            return i;
        }

        void Draw(Sprite[] frames, int column)
        {
            body.sprite = frames[facing * (frames.Length / 4) + column];
            Vector2 pixel = (Vector2)Vector2Int.RoundToInt(Position * Ppu) / Ppu;
            body.transform.localPosition = pixel;
            // 어퍼컷으로 대상이 밀려도 불꽃은 처음 맞은 곳에서 터진다.
            if (boxingRow >= 0 && effect.enabled) effect.transform.localPosition = contact - pixel;
            int order = VillageMap.ActorOrder(pixel.y);
            shadow.sortingOrder = order;
            body.sortingOrder = order + 1;
            effect.sortingOrder = order + 4;
            track.sortingOrder = order + 5;
            fill.sortingOrder = order + 6;
        }
    }
}
