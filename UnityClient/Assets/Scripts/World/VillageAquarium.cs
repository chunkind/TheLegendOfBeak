using System.Collections.Generic;
using UnityEngine;

namespace Beak.World
{
    [RequireComponent(typeof(SpriteRenderer))]
    public sealed class VillageAquarium : MonoBehaviour
    {
        public Texture2D sheet;
        VillageMap room;
        internal bool Visitor => room.LocalPlayer.Friends.Visiting;
        internal PlayerInventory.TankFish InTank(int i) => Visitor
            ? room.LocalPlayer.Friends.HostTank[i] : room.LocalPlayer.Inventory.InTank(i);
        readonly SpriteRenderer[] swimmers = new SpriteRenderer[PlayerInventory.TankSize];
        readonly Dictionary<RectInt, Sprite> frames = new();
        float fedAt = -10;
        internal float FeedAge => Time.time - fedAt;
        internal void ScatterFood() => fedAt = Time.time;

        void Awake()
        {
            room = GetComponentInParent<VillageMap>();
            var cabinet = GetComponent<SpriteRenderer>();
            for (int i = 0; i < swimmers.Length; i++)
            {
                var body = new GameObject("Fish " + (i + 1)).AddComponent<SpriteRenderer>();
                body.transform.SetParent(transform, false);
                body.sortingOrder = cabinet.sortingOrder + 1;
                swimmers[i] = body;
            }
        }

        internal bool Near(Vector2Int cell, out Vector2 toward)
        {
            // 가구의 그림 중심과 충돌 기준점이 다르므로 배치표의 세로 기준점을 복원한다.
            var anchor = (Vector2)(transform.position - room.transform.position) +
                Vector2.down * (GetComponent<VillageScenery>().anchorOffset / (float)VillageMap.PixelsPerCell);
            var offset = cell - VillageMap.Cell(anchor);
            toward = offset.y != 0 ? Vector2.up * offset.y : Vector2.left * offset.x;
            return Mathf.Abs(offset.y) == 1 && Mathf.Abs(offset.x) <= 1 ||
                offset.y == 0 && Mathf.Abs(offset.x) == 2;
        }

        void LateUpdate()
        {
            if (!room.LocalPlayer) return;
            for (int i = 0; i < swimmers.Length; i++)
            {
                var fish = InTank(i);
                var body = swimmers[i];
                body.enabled = !fish.Empty;
                if (fish.Empty) continue;
                body.sprite = Pose(i, fish, false, out var point);
                body.transform.localPosition = new Vector2(point.x - 48, 32 - point.y) / VillageMap.PixelsPerCell;
            }
        }

        internal Sprite Pose(int slot, PlayerInventory.TankFish fish, bool large, out Vector2 point)
        {
            // 방 안의 작은 어항과 확대 화면은 각각 따로 그린 24×16, 64×32 프레임을 쓴다.
            int w = large ? 64 : 24, h = large ? 32 : 16;
            int row = Fishing.Species[fish.Species].row;
            float t = Time.time;
            int lane = slot - 1;
            float rate = 2 * Mathf.PI / (13.3f + slot * 1.9f + row * .232f);
            float phase = t * rate + slot * 2.1f;
            float radius = large ? 116 : 20;
            float cruise = lane * (large ? 50 : 8) + Mathf.Sin(phase) * radius;
            float target = lane * (large ? 111 : 25);
            float age = FeedAge;
            float u = Mathf.Clamp01(Mathf.Min(age * .93f, (4.5f - age) * .68f));
            float eat = Mathf.SmoothStep(0, 1, u);
            float speed = 6 * u * (1 - u) * (age < 2 ? .93f : -.68f);
            bool right = eat >= 1 ? lane <= 0 :
                Mathf.Cos(phase) * radius * rate * (1 - eat) + (target - cruise) * speed > 0;
            float depth = (large ? 41 + 24 * lane : 12 + 7 * lane) +
                Mathf.Sin(2 * phase + row) * (large ? 3 : 1);
            point = new Vector2((large ? 210 : 48) + Mathf.Round(Mathf.Lerp(cruise, target, eat)),
                (large ? 12 : 11) + Mathf.Round(Mathf.Lerp(depth, large ? 13 : 5, eat)));
            int beat = (Mathf.FloorToInt(t / (.145f + .011f * slot)) + slot) % 4;
            int x = (fish.growth + (right ? 4 : 0)) * w;
            int y = (large ? 112 : 688) + (row * 3 + (beat == 3 ? 1 : beat)) * h;
            var region = new RectInt(x, sheet.height - y - h, w, h);
            if (!frames.TryGetValue(region, out var sprite))
            {
                sprite = Sprite.Create(sheet, new Rect(region.position, region.size), Vector2.one * .5f,
                    VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
                frames.Add(region, sprite);
            }
            return sprite;
        }

        void OnDestroy()
        {
            foreach (var sprite in frames.Values) Destroy(sprite);
        }
    }
}