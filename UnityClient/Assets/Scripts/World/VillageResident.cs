using UnityEngine;

namespace Beak.World
{
    // 절벽마을 단독 씬에서 주민이 원본 여름 경로를 따라 순찰한다.
    // 모퉁이마다 멈추는 시간과 한 칸을 걷는 시간은 원본 맵의 밀리초 단위를 그대로 쓴다.
    [RequireComponent(typeof(SpriteRenderer))]
    public sealed class VillageResident : MonoBehaviour
    {
        [System.Serializable]
        public struct Stop
        {
            public Vector2Int cell;
            public int pauseMs;
        }

        public int residentId;
        [Min(1)] public int stepMs;
        public Stop[] stops;
        public Sprite[] frames;
        public SpriteRenderer shadow;
        SpriteRenderer body;
        VillageMap map;
        int stop, facing;
        double elapsedMs;

        void Awake()
        {
            body = GetComponent<SpriteRenderer>();
            map = GetComponentInParent<VillageMap>();
        }

        void Update()
        {
            if (stepMs < 1 || stops == null || stops.Length == 0 || frames == null || frames.Length < 12)
            {
                enabled = false;
                return;
            }
            double dt = Mathf.Min(.1f, Time.deltaTime) * 1000;
            double before = elapsedMs;
            int origin = stop;
            elapsedMs += dt;
            if (stops.Length == 1)
            {
                // 가게 주인은 한자리에 서서 대기 동작 12프레임을 2.4초마다 반복한다.
                elapsedMs %= frames.Length * stepMs;
                body.sprite = frames[(int)(elapsedMs / stepMs)];
                return;
            }

            if (!Advance())
            {
                // 플레이어에게 막히면 경유지와 경과 시간을 이전 값으로 돌려놓아 길이 열릴 때 그 자리에서 출발한다.
                stop = origin;
                elapsedMs = before;
                body.sprite = frames[3 * facing];
            }
        }

        bool Advance()
        {
            while (true)
            {
                Stop source = stops[stop];
                if (elapsedMs < source.pauseMs)
                    return Pose(VillageMap.Center(source.cell), 0);

                int next = (stop + 1) % stops.Length;
                var offset = stops[next].cell - source.cell;
                int length = Mathf.Abs(offset.x) + Mathf.Abs(offset.y);
                if (length == 0) { enabled = false; return false; }
                int duration = source.pauseMs + length * stepMs;
                facing = offset.x < 0 ? 1 : offset.x > 0 ? 2 : offset.y < 0 ? 3 : 0;
                // 경유점을 지날 때 남은 시간을 다음 구간에 넘겨 프레임마다 생기는 오차가 쌓이지 않게 한다.
                if (elapsedMs >= duration)
                {
                    elapsedMs -= duration;
                    stop = next;
                    continue;
                }

                // 한 칸을 네 구간으로 나눠 기본 자세 사이에 양발을 번갈아 내딛는 동작을 넣는다.
                float cells = (float)((elapsedMs - source.pauseMs) / stepMs);
                int phase = (int)(cells * 4) % 4;
                var point = Vector2.Lerp(VillageMap.Center(source.cell), VillageMap.Center(stops[next].cell), cells / length);
                return Pose(point, phase == 1 ? 1 : phase == 3 ? 2 : 0);
            }
        }

        bool Pose(Vector2 pos, int stride)
        {
            const float ppu = VillageMap.PixelsPerCell;
            pos = new Vector2(Mathf.Round(pos.x * ppu), Mathf.Round(pos.y * ppu)) / ppu;
            if (map.LocalPlayer && map.LocalPlayer.Occupies(pos)) return false;
            transform.localPosition = pos;
            int order = VillageMap.ActorOrder(pos.y);
            shadow.sortingOrder = order;
            body.sortingOrder = order + 1;
            body.sprite = frames[3 * facing + stride];
            return true;
        }
    }
}
