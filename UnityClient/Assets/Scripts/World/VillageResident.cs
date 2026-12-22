using UnityEngine;

namespace Beak.World
{
    // 마을별 원본 경로를 따라 순찰한다.
    // 모퉁이마다 멈추는 시간과 한 칸을 걷는 시간은 원본 맵의 밀리초 단위를 그대로 쓴다.
    [RequireComponent(typeof(SpriteRenderer))]
    public sealed partial class VillageResident : MonoBehaviour
    {
        [System.Serializable]
        public struct Stop
        {
            public Vector2Int cell;
            public int pauseMs;
        }

        public int residentId;
        public bool seated;
        public Sprite portraitOverride;
        public int counterDepth;
        public Vector3 TalkPoint => transform.position + Vector3.down * counterDepth;
        [Min(1)] public int stepMs;
        public Stop[] stops;
        public Sprite[] frames;
        public SpriteRenderer shadow;
        SpriteRenderer body;
        VillageMap map;
        int stop, facing;
        double elapsedMs;
        bool talking;

        // 상인은 12장이 모두 정면 대기 동작이고, 순찰 주민은 방향마다 세 장씩 쓴다.
        public Sprite Portrait => portraitOverride ? portraitOverride : frames != null && frames.Length > 0 ? frames[0] : null;
        // 평상에 앉으면 충돌 기준점보다 그림이 높아져 터치와 말풍선만 그림을 따라간다.
        public Vector3 VisualFeet => seated
            ? transform.position + Vector3.up * (16f - frames[0].pivot.y) / VillageMap.PixelsPerCell
            : transform.position;
        public bool CanTalkOn(VillageMap area) =>
            Present && !Sleeping && map == area && stops != null && stops.Length > 0 && Portrait && (seated || frames.Length >= 12);

        public void BeginTalk(Vector2 towardPlayer)
        {
            talking = true;
            int direction = Mathf.Abs(towardPlayer.x) > Mathf.Abs(towardPlayer.y)
                ? (towardPlayer.x < 0 ? 1 : 2)
                : (towardPlayer.y > 0 ? 3 : 0);
            body.sprite = stops.Length == 1 && !travelling ? frames[0] : frames[direction * 3];
        }

        public void EndTalk()
        {
            talking = false;
            if (guest) body.sprite = frames[0];
        }

        void Awake()
        {
            body = GetComponent<SpriteRenderer>();
            map = GetComponentInParent<VillageMap>();
        }

        void Update()
        {
            // 대화가 끝날 때까지 출발과 이동을 보류한다.
            if (talking || UpdateSchedule()) return;
            if (seated) return;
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
            if (shadow) shadow.sortingOrder = order;
            body.sortingOrder = order + 1;
            body.sprite = frames[3 * facing + stride];
            return true;
        }
    }
}
