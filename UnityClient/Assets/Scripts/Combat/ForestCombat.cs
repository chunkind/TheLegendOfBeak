using UnityEngine;

namespace Beak.World
{
    internal enum Impact { Normal, Light, Uppercut }

    // 숲을 떠나도 같은 무리를 보관한다. 다시 들어왔을 때 처치 시각에서 10초가 지난 개체만 돌아온다.
    [RequireComponent(typeof(VillageMap))]
    public sealed class ForestCombat : MonoBehaviour
    {
        [Min(1)] public int count;
        public RectInt[] safe, noSpawn;
        public Sprite[] idle, move, peck, hurt, death;
        public Sprite shadow, track, fill;
        public Sprite[] hit, damage, boxingHit;

        public const float RespawnSeconds = 10f;
        ForestPaths paths;
        internal ForestPaths Paths => paths;
        ForestChicken[] flock, solo, shared;
        GameObject localGroup, sharedGroup;
        bool[] visible;
        internal System.ReadOnlySpan<ForestChicken> Chickens => flock;
        SpriteRenderer playerHit;
        float hitTime;
        internal bool Safe(Vector2 position) => paths.Safe(VillageMap.Cell(position));

        void Awake()
        {
            var map = GetComponent<VillageMap>();
            var entrance = VillageMap.Cell(map.portals.GetComponentInChildren<VillagePortal>(true).transform.localPosition);
            paths = new ForestPaths(map, safe, noSpawn, entrance);
            var group = new GameObject("Chickens").transform;
            group.SetParent(transform, false);
            localGroup = group.gameObject;
            flock = solo = new ForestChicken[count];
            // 첫 전투는 동쪽 표지판 아래에서 한 마리만 상대할 수 있게 주변을 비운다.
            var trail = new Vector2Int(90, 89);
            if (!paths.Spawns.Contains(trail)) trail = entrance;
            for (int i = 0; i < count; i++)
            {
                var bird = flock[i] = new ForestChicken(this, group, i);
                if (i == 0 && trail != entrance) bird.Spawn(trail);
                else Spawn(bird, trail, ForestPaths.Sight + 2);
            }
            playerHit = new GameObject("Peck hit").AddComponent<SpriteRenderer>();
            playerHit.transform.SetParent(transform, false);
            playerHit.enabled = false;
        }

        void OnDisable()
        {
            if (playerHit) playerHit.enabled = false;
            hitTime = 0;
            if (flock != null)
                foreach (var bird in flock) bird.Leave();
        }

        // 위치가 겹치거나 이동 중인 닭이 이미 예약한 칸은 비워 둔다.
        internal bool Reserved(Vector2Int cell, ForestChicken except, int spacing = 1)
        {
            int gap = spacing * spacing;
            foreach (var other in flock)
                if (other != null && other != except && other.Alive &&
                    ((other.Cell - cell).sqrMagnitude < gap || (other.Target - cell).sqrMagnitude < gap))
                    return true;
            return false;
        }

        internal bool Blocks(Vector2 feet)
        {
            foreach (var bird in flock)
                if (bird.Alive && Touching(feet, bird.Position)) return true;
            return false;
        }

        internal static bool Touching(Vector2 a, Vector2 b) =>
            Mathf.Abs(a.x - b.x) < .82f && Mathf.Abs(a.y - b.y) < .82f;

        void Spawn(ForestChicken bird, Vector2Int origin, int distance = 6)
        {
            // 재등장할 때는 하리에게서 여섯 칸 이상 떨어지고 닭끼리도 되도록 네 칸씩 띄운다.
            var cells = paths.Spawns;
            Vector2Int? fallback = null;
            for (int n = cells.Count; n > 0; --n)
            {
                int i = Random.Range(0, n);
                var cell = cells[i];
                cells[i] = cells[n - 1];
                cells[n - 1] = cell;
                if ((cell - origin).sqrMagnitude < distance * distance || Reserved(cell, bird)) continue;
                if (Reserved(cell, bird, 4))
                {
                    fallback ??= cell;
                    continue;
                }
                bird.Spawn(cell);
                return;
            }
            if (fallback.HasValue) bird.Spawn(fallback.Value);
        }

        internal void Sync(FriendSession session, float dt)
        {
            if (!session.Online)
            {
                if (flock != solo)
                {
                    sharedGroup.SetActive(false);
                    localGroup.SetActive(true);
                    flock = solo;
                }
                return;
            }
            if (!sharedGroup)
            {
                sharedGroup = new GameObject("Server Chickens");
                sharedGroup.transform.SetParent(transform, false);
                shared = new ForestChicken[count];
                visible = new bool[count];
                for (int i = 0; i < count; i++)
                    shared[i] = new ForestChicken(this, sharedGroup.transform, i);
            }
            if (flock != shared)
            {
                localGroup.SetActive(false);
                sharedGroup.SetActive(true);
                flock = shared;
            }
            System.Array.Clear(visible, 0, count);
            if (session.MonsterMap == VillageMap.Forest)
                for (int i = 0; i < session.MonsterCount; i++)
                {
                    var state = session.Monsters[i];
                    int slot = -1;
                    for (int j = 0; j < count; j++)
                    {
                        if (shared[j].NetworkId == state.id) { slot = j; break; }
                        if (shared[j].NetworkId == 0) slot = j;
                    }
                    if (slot < 0) continue;
                    visible[slot] = true;
                    shared[slot].Display(state, dt);
                }
            for (int i = 0; i < count; i++) if (!visible[i]) shared[i].Disappear(dt);
        }

        // 타격 통지 이후의 체력 감소 또는 처치에만 적용한다. 밀려난 칸에는 다른 개체가 있을 수 있다.
        internal void QueueBoxingHit(ulong targetId, byte code)
        {
            if (shared == null || targetId == 0 || code >= 24) return;
            foreach (var bird in shared)
            {
                if (bird.NetworkId != targetId || !bird.Alive) continue;
                bird.PendingBoxingHit = code;
                return;
            }
        }

        internal void Tick(VillagePlayer player, Vector2 feet, float dt)
        {
            if (flock == solo) Simulate(player, feet, dt);
            UpdateDamage(feet, dt);
        }

        void Simulate(VillagePlayer player, Vector2 feet, float dt)
        {
            var cell = VillageMap.Cell(feet);
            paths.Follow(cell);
            foreach (var bird in flock)
            {
                if (!bird.Alive && Time.timeAsDouble >= bird.ReturnAt) Spawn(bird, cell);
                bird.Tick(paths, player, feet, dt);
                if (player.Inventory.HP == 0) break;
            }
        }

        void UpdateDamage(Vector2 feet, float dt)
        {
            if (hitTime > 0)
            {
                hitTime = Mathf.Max(0, hitTime - dt);
                playerHit.enabled = hitTime > 0;
                if (playerHit.enabled)
                {
                    playerHit.sprite = damage[Mathf.Clamp((int)((.42f - hitTime) / .07f), 0, damage.Length - 1)];
                    playerHit.transform.localPosition = feet + Vector2.up * .7f;
                    playerHit.sortingOrder = VillageMap.ActorOrder(feet.y) + 4;
                }
            }
        }

        internal void FlashDamage() => hitTime = .42f;

        internal void Peck(VillagePlayer player, Vector2 feet)
        {
            int before = player.Inventory.HP;
            if (player.Inventory.TryTakeDamage(ForestChicken.Attack)) hitTime = .42f;
            else if (!player.Inventory.Dodging) return;
            player.ShowHit(feet, before - player.Inventory.HP, true);
        }

        // 발사 후 한 프레임에 지나간 구간을 통째로 검사한다. 관통하지 않고 가장 가까운 한 마리만 맞는다.
        internal ForestChicken Strike(VillagePlayer player, Vector2 origin, Vector2 direction,
            float from, float to, int power, ForestChicken required = null, Impact impact = Impact.Normal,
            int boxingHit = -1)
        {
            if (flock != solo || player.Friends.Online || Safe(origin)) return null;
            ForestChicken target = null;
            float closest = float.PositiveInfinity;
            foreach (var bird in flock)
            {
                if (!bird.Alive) continue;
                Vector2 delta = bird.Position - origin;
                float along = Vector2.Dot(delta, direction);
                float across = Mathf.Abs(delta.x * direction.y - delta.y * direction.x);
                if (across > .82f || along <= 0 || along < from - .32f || along > to || along >= closest ||
                    !paths.ClearLine(origin, bird.Position)) continue;
                target = bird;
                closest = along;
            }
            if (target == null || (required != null && target != required)) return null;
            player.ShowHit(target.Position, Mathf.Min(power, target.HP), false);
            if (target.Hit(power, boxingHit)) player.RewardKill();
            else if (impact == Impact.Light) target.Stagger(.30f);
            else if (impact == Impact.Uppercut)
            {
                // 이동 중인 개체는 현재 예약을 지키고, 빈칸으로 밀 수 없으면 제자리에서 경직된다.
                var dest = target.Cell + Vector2Int.RoundToInt(new Vector2(direction.x, -direction.y));
                if (target.Cell != target.Target || paths.Safe(dest) || paths.Cost(dest) == int.MaxValue ||
                    dest == player.CurrentCell) target.Stagger(.65f);
                else if (Reserved(dest, target))
                {
                    target.Stagger(.5f);
                    foreach (var other in flock)
                        if (other != target && other.Alive && (other.Cell == dest || other.Target == dest))
                            other.Stagger(.5f);
                }
                else target.Push(dest);
            }
            return target;
        }
    }
}
