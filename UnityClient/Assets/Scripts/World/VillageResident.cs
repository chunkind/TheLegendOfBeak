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
        bool talking, followingServer;
        Vector3 localBallPosition;
        int pose;
        Season outfitSeason = Season.Summer;
        Sprite outfitPortrait;

        void ShowPose(int row)
        {
            pose = row;
            // 평상에 앉은 자세는 발 기준점이 다르므로 서 있는 그림과 따로 보관한다.
            var original = seated && bench ? bench : frames[row];
            body.sprite = outfitSeason == Season.Summer ? original :
                map.Clock.ResidentOutfit(original, StreetColumn, row);
        }

        void UpdateOutfit()
        {
            var clock = map.Clock;
            if (!clock || clock.Climate.season == outfitSeason) return;
            outfitSeason = clock.Climate.season;
            outfitPortrait = clock.ResidentOutfit(frames[0], StreetColumn, 0);
            // 수면 중에는 이불을 유지한다. 기상 시 원래 자세를 복원할 때 새 계절 옷이 적용된다.
            if (!Sleeping) ShowPose(pose);
        }

        // 거리 주민 시트는 축구공(4)과 실내 아이(9)를 건너뛰고 느티나무 마을 17명 뒤에 절벽마을 16명이 이어진다.
        int StreetColumn => residentId >= 47 ? 17 + residentId - 47 :
            residentId - (residentId > 4 ? 1 : 0) - (residentId > 9 ? 1 : 0);
        SpriteRenderer umbrella;
        Sprite[] umbrellaFrames;
        internal bool HasUmbrella => umbrella && umbrella.enabled;

        // 상인은 12장이 모두 정면 대기 동작이고, 순찰 주민은 방향마다 세 장씩 쓴다.
        public Sprite Portrait => portraitOverride ? portraitOverride : outfitPortrait ? outfitPortrait :
            frames != null && frames.Length > 0 ? frames[0] : null;
        // 평상에 앉으면 충돌 기준점보다 그림이 높아져 터치와 말풍선만 그림을 따라간다.
        public Vector3 VisualFeet => seated
            ? transform.position + Vector3.up * (16f - body.sprite.pivot.y) / VillageMap.PixelsPerCell
            : transform.position;
        public bool CanTalkOn(VillageMap area) =>
            Present && !Sleeping && map == area && stops != null && stops.Length > 0 && Portrait && (seated || frames.Length >= 12);

        public void BeginTalk(Vector2 towardPlayer)
        {
            talking = true;
            int direction = Mathf.Abs(towardPlayer.x) > Mathf.Abs(towardPlayer.y)
                ? (towardPlayer.x < 0 ? 1 : 2)
                : (towardPlayer.y > 0 ? 3 : 0);
            if (!seated) ShowPose(stops.Length == 1 && !travelling ? 0 : direction * 3);
        }

        public void EndTalk()
        {
            talking = false;
            if (guest) ShowPose(0);
        }

        void Awake()
        {
            body = GetComponent<SpriteRenderer>();
            map = GetComponentInParent<VillageMap>();
        }

        void Update()
        {
            if (scheduled || guest) UpdateOutfit();
            if (FollowServer()) return;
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
                ShowPose(3 * facing);
            }
        }

        bool FollowServer()
        {
            var session = map.Clock ? map.Clock.SharedWorld : null;
            if (session == null || !session.TryResident(map.mapId, residentId, out var step))
            {
                if (followingServer)
                {
                    // 개인 월드에서 마지막 서버 경로의 중간 칸을 출발점으로 쓰지 않는다.
                    followingServer = initialized = travelling = inside = Sleeping = false;
                    path?.Clear();
                    Show(!guest);
                    ResumePatrol();
                    if (ball) ball.transform.localPosition = localBallPosition;
                }
                return false;
            }
            if (ball && session.TryResident(map.mapId, 4, out var pass))
            {
                if (!followingServer) localBallPosition = ball.transform.localPosition;
                ball.enabled = !pass.hidden;
                ball.transform.localPosition = pass.Point;
                ball.sortingOrder = VillageMap.ActorOrder(pass.Point.y) + 1;
            }
            followingServer = true;
            inside = scheduled && step.hidden;
            seated = step.seated || frames.Length == 1;
            if (body.enabled == step.hidden) Show(!step.hidden);
            if (step.hidden) return true;

            Sleeping = step.sleeping;
            if (shadow) shadow.enabled = !Sleeping;
            if (Sleeping)
            {
                transform.localPosition = VillageMap.Center(step.from);
                body.sortingOrder = VillageMap.ActorOrder(transform.localPosition.y) + 1;
                sleepFrames ??= CreateSleepFrames(step.from);
                UpdateSleep(true);
                return true;
            }
            // PC 방향과 Unity 시트의 방향 순서가 다르다. 본인과 충돌해도 서버 경로를 되돌리지 않는다.
            facing = step.direction switch { 0 => 3, 2 => 1, 3 => 2, _ => 0 };
            int phase = (int)(step.Progress * 4);
            Pose(step.Point, phase == 1 ? 1 : phase == 3 ? 2 : 0);
            return true;
        }

        void LateUpdate()
        {
            // 거리의 원본만 우산을 쓴다. 집 안에 생성한 같은 번호의 주민과 잠든 주민은 제외한다.
            if (!scheduled) return;
            var sheet = body.enabled && !Sleeping ? map.RainUmbrellas : null;
            if (!sheet)
            {
                if (HasUmbrella) umbrella.enabled = false;
                return;
            }

            if (!umbrella)
            {
                umbrella = new GameObject("Umbrella").AddComponent<SpriteRenderer>();
                umbrella.transform.SetParent(transform, false);
                umbrella.sortingLayerID = body.sortingLayerID;
                umbrella.sharedMaterial = body.sharedMaterial;
                umbrellaFrames = new Sprite[12];
            }
            // 대화와 귀가까지 모두 끝난 뒤 실제 몸의 방향과 걸음에 맞춰 필요한 그림만 한 번씩 자른다.
            int row = seated ? 0 : pose;
            if (!umbrellaFrames[row])
            {
                var rect = new Rect(StreetColumn * 48, sheet.height - (row + 1) * 72, 48, 72);
                umbrellaFrames[row] = Sprite.Create(sheet, rect, new Vector2(.5f, 4f / 72),
                    VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
            }
            umbrella.sprite = umbrellaFrames[row];
            umbrella.transform.localPosition = seated ? VisualFeet - transform.position : Vector3.zero;
            umbrella.sortingOrder = body.sortingOrder + 1;
            umbrella.enabled = true;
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
            if (!followingServer && map.LocalPlayer && map.LocalPlayer.Occupies(pos)) return false;
            transform.localPosition = pos;
            int order = VillageMap.ActorOrder(pos.y);
            if (shadow) shadow.sortingOrder = order;
            body.sortingOrder = order + 1;
            ShowPose(seated ? 0 : 3 * facing + stride);
            return true;
        }
    }
}
