using System.Collections.Generic;
using UnityEngine;

namespace Beak.World
{
    public sealed partial class VillageResident
    {
        // Common/ResidentHomes.h의 배치 번호와 집 번호를 따른다. 4번은 축구공, 9번은 실내 주민이다.
        static readonly int[] NeutiHomes = { 15,16,13,19,0,12,12,13,18,0,20,18,19,20,19,16,17,17,14 };
        static readonly int[] HillHomes = { 21,21,22,23,29,28,25,26,35,24,26,27,28,30,35,4 };
        // PC판 Residents.cpp의 실내 위치를 주민 번호 순으로 정렬한다.
        static readonly Vector2Int[] HillSeats =
        {
            new(15,5), new(8,7), new(15,6), new(13,6), new(15,4), new(13,5), new(3,7), new(13,8),
            new(15,7), new(1,8), new(15,8), new(13,5), new(15,5), new(4,8), new(17,7), new(5,9)
        };
        static readonly Vector2Int[] Seats =
        {
            new(2,6), new(9,6), new(13,5), new(1,5), default, new(3,7), new(5,7),
            new(13,8), new(15,5), default, new(4,7), new(15,8), new(3,5), new(1,4),
            new(3,8), new(11,6), new(8,7), new(10,7), new(5,6)
        };

        internal static int Home(int area, int id)
        {
            if (area == VillageMap.Street && (uint)(id - 47) < HillHomes.Length) return HillHomes[id - 47];
            if (area == VillageMap.NeutiVillage && (uint)id < NeutiHomes.Length) return NeutiHomes[id];
            return 0;
        }

        internal bool Sheltering => guest && map.Storming;
        internal bool Present => isActiveAndEnabled && body && body.enabled;
        bool scheduled, guest, initialized, inside, travelling, goingHome;
        VillageResident streetResident, indoorResident;
        Vector2Int doorway;
        Vector2 walking;
        Stack<Vector2Int> path;
        float retry, stride;
        Sprite bench;
        SpriteRenderer ball;

        void Start() => InitializeSchedule();

        internal void InitializeSchedule()
        {
            if (scheduled) return;
            int home = Home(map.mapId, residentId);
            if (home == 0 || !map.Routes.Door(home, out doorway)) return;
            scheduled = true;
            path = new Stack<Vector2Int>();
            if (residentId == 1)
            {
                // 평상에 앉은 그림은 발 기준점이 다르다. 이동할 때는 같은 시트의 보행 기준점을 쓴다.
                bench = frames[0];
                var sheet = bench.texture;
                frames = new Sprite[12];
                stepMs = 550;
                for (int i = 0; i < frames.Length; i++)
                    frames[i] = Sprite.Create(sheet, new Rect(32, sheet.height - (i + 1) * 64, 32, 64),
                        new Vector2(.5f, .25f), VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
            }
            if (residentId == 2)
                foreach (var prop in map.GetComponentsInChildren<VillageScenery>())
                    if (prop.name == "neuti95_people_004") ball = prop.GetComponent<SpriteRenderer>();

            foreach (var door in map.passages)
            {
                if (door.destinationMap != home || !door.arrival) continue;
                var room = door.arrival.area;
                var seat = map.mapId == VillageMap.Street ? HillSeats[residentId - 47] : Seats[residentId];
                if (room.IsBlocked(seat))
                {
                    Debug.LogError($"{room.displayName} 주민 {residentId}의 실내 위치가 막혀 있습니다.");
                    break;
                }
                // 실내에서도 같은 주민 번호로 대화한다.
                var obj = new GameObject("Resident " + residentId);
                obj.transform.SetParent(room.transform, false);
                obj.transform.localPosition = VillageMap.Center(seat);
                var renderer = obj.AddComponent<SpriteRenderer>();
                renderer.sprite = frames[0];
                renderer.sortingOrder = VillageMap.ActorOrder(obj.transform.localPosition.y) + 1;
                renderer.enabled = false;
                var visitor = obj.AddComponent<VillageResident>();
                visitor.guest = true;
                if (map.mapId == VillageMap.Street)
                {
                    visitor.streetResident = this;
                    indoorResident = visitor;
                }
                visitor.residentId = residentId;
                visitor.frames = frames;
                visitor.stops = new[] { new Stop { cell = seat } };
                break;
            }
        }

        void OnDestroy()
        {
            if (umbrellaFrames != null)
                foreach (var frame in umbrellaFrames) if (frame) Destroy(frame);
            if (sleepFrames != null)
                foreach (var frame in sleepFrames) Destroy(frame);
            if (bench)
                foreach (var frame in frames) Destroy(frame);
        }

        void OnEnable() => initialized = false;

        void OnDisable()
        {
            if (umbrella) umbrella.enabled = false;
        }

        void Show(bool visible)
        {
            body.enabled = visible;
            if (shadow) shadow.enabled = visible;
        }

        bool UpdateSchedule()
        {
            if (!scheduled && !guest && !map.hosts) return false;
            float hour = map.Hour;
            if (!scheduled && !guest) return UpdateSleep(hour >= 23 || hour < 6);
            float offset = residentId * 7 % 10 / 60f;
            // 폭우는 귀가 목적지만 바꾼다. 낮에 대피한 주민은 집에서도 깨어 있다.
            bool storm = map.Storming;
            bool stayHome = storm || hour >= 19 + offset || hour < 6 + offset;
            if (guest)
            {
                // 절벽마을은 실내에서도 거리 순찰이 계속되므로 실제 도착한 뒤에만 모습을 보인다.
                bool present = streetResident ? streetResident.inside : stayHome;
                if (!present)
                {
                    if (Sleeping) UpdateSleep(false);
                    if (body.enabled) Show(false);
                    return true;
                }
                if (!body.enabled)
                {
                    if (map.LocalPlayer && map.LocalPlayer.Occupies(transform.localPosition)) return true;
                    Show(true);
                }
                UpdateSleep(hour >= 23 || hour < 6 + offset);
                return true;
            }
            if (ball) ball.enabled = !storm && hour >= 6 && hour < 20;
            if (!initialized)
            {
                // 비활성 지도에서는 경로를 진행하지 않으므로 다시 열 때 현재 날씨와 일과에 맞춘다.
                initialized = true;
                if (!stayHome && !inside && !travelling) return false;
                travelling = false;
                inside = stayHome;
                Show(!inside);
                if (!inside) ResumePatrol();
            }
            if (!travelling && stayHome == inside) return inside;
            if (!travelling || stayHome != goingHome)
            {
                if (inside)
                {
                    // 폭우가 그치거나 아침이 되어도 실내 대화를 마친 뒤에 출발한다.
                    if (indoorResident && indoorResident.talking) return true;
                    var door = VillageMap.Center(doorway + Vector2Int.up);
                    if (map.LocalPlayer && map.LocalPlayer.Occupies(door)) return true;
                    transform.localPosition = door;
                    inside = false;
                    Show(true);
                    facing = 0;
                    Pose(door, 0);
                }
                // 평상은 충돌 칸이므로 바로 아래 칸에서 일어나고 다시 그 칸까지 걸어온다.
                if (bench && seated)
                {
                    var approach = VillageMap.Center(stops[0].cell + Vector2Int.up);
                    if (!Pose(approach, 0)) return true;
                }
                travelling = true;
                goingHome = stayHome;
                seated = false;
                walking = transform.localPosition;
                retry = stride = 0;
                path.Clear();
            }
            Travel(storm);
            return true;
        }

        void ResumePatrol(int index = 0)
        {
            stop = index;
            facing = 0;
            elapsedMs = 0;
            seated = bench != null;
            transform.localPosition = VillageMap.Center(stops[stop].cell);
            body.sprite = bench ? bench : frames[0];
            body.sortingOrder = VillageMap.ActorOrder(transform.localPosition.y) + 1;
            if (shadow) shadow.sortingOrder = body.sortingOrder - 1;
        }

        void Travel(bool storm)
        {
            if (Time.time < retry) return;
            if (path.Count == 0)
            {
                var start = VillageMap.Cell(walking);
                var goal = goingHome ? doorway + Vector2Int.up : stops[0].cell;
                if (!goingHome && bench) goal += Vector2Int.up;
                if (!goingHome && !bench && map.LocalPlayer && map.LocalPlayer.Occupies(VillageMap.Center(goal)))
                {
                    // 첫 경유지가 막히면 빈 경유지부터 원래 순찰을 이어 간다.
                    for (int i = 1; i < stops.Length; i++)
                        if (!map.LocalPlayer.Occupies(VillageMap.Center(stops[i].cell)))
                        {
                            goal = stops[i].cell;
                            break;
                        }
                }
                if (!map.Routes.Find(start, goal, path, goingHome))
                {
                    retry = Time.time + 1;
                    return;
                }
                if (path.Count == 0)
                {
                    travelling = false;
                    inside = goingHome;
                    if (inside) Show(false);
                    else ResumePatrol(bench ? 0 : System.Array.FindIndex(stops, s => s.cell == goal));
                    return;
                }
                // 순찰 중 칸 사이에서 방향을 바꿔도 모서리를 가로지르지 않는다.
                if (walking != VillageMap.Center(start)) path.Push(start);
            }
            var target = VillageMap.Center(path.Peek());
            var delta = target - walking;
            facing = delta.x < 0 ? 1 : delta.x > 0 ? 2 : delta.y > 0 ? 3 : 0;
            // PC판처럼 폭우 대피 중에는 한 칸을 걷는 시간을 평소의 80%로 줄인다.
            float pace = storm ? Mathf.Min(stepMs, 375) * .8f : stepMs;
            float step = Mathf.Min(.1f, Time.deltaTime) * 1000 / pace;
            var next = Vector2.MoveTowards(walking, target, step);
            stride = (stride + step) % 1;
            int phase = (int)(stride * 4);
            if (!Pose(next, phase == 1 ? 1 : phase == 3 ? 2 : 0))
            {
                path.Clear();
                retry = Time.time + .5f;
                return;
            }
            walking = next;
            if (walking == target) path.Pop();
        }
    }
}
