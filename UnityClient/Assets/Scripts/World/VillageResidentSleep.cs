using UnityEngine;

namespace Beak.World
{
    public sealed partial class VillageResident
    {
        // 원본 이불 배치표에서 가족용으로 비워 둔 마지막 자리를 상주 주민이 사용한다.
        static readonly Vector2Int[] NeutiBeds =
        {
            new(3,4), new(4,6), new(4,7), new(5,8), new(3,4), new(2,4), new(12,4), new(1,8), new(12,5)
        };
        static readonly Vector2Int[] HillBeds =
        {
            new(6,5), new(3,4), new(15,4), new(15,5), new(5,7), new(3,6), new(17,6),
            new(12,8), new(12,5), new(4,4), new(12,8)
        };

        internal bool Sleeping { get; private set; }
        Sprite[] sleepFrames;

        bool UpdateSleep(bool bedtime)
        {
            if (!bedtime)
            {
                if (!Sleeping) return false;
                // 기상 지점에 하리가 있으면 다른 경유지에서 일어나 겹치지 않게 한다.
                int index = 0;
                if (!guest && map.LocalPlayer)
                {
                    while (index < stops.Length && map.LocalPlayer.Occupies(VillageMap.Center(stops[index].cell)))
                        index++;
                    if (index == stops.Length) return true;
                }
                Sleeping = false;
                if (shadow) shadow.enabled = true;
                ResumePatrol(index);
                return false;
            }

            if (!Sleeping)
            {
                var foot = guest ? stops[0].cell : map.mapId == 35 ? HillBeds[10] :
                    map.mapId >= 21 ? HillBeds[map.mapId - 21] : NeutiBeds[map.mapId - 12];
                var head = foot + Vector2Int.down;
                // 맵의 위쪽은 행 번호가 작다. 두 칸 모두 비어야 이불을 펴고, 막히면 다음에 다시 확인한다.
                if (map.LocalPlayer && (map.LocalPlayer.Occupies(VillageMap.Center(head)) ||
                    map.LocalPlayer.Occupies(VillageMap.Center(foot)))) return false;
                if (map.IsBlocked(head) || map.IsBlocked(foot)) return false;

                sleepFrames ??= CreateSleepFrames(foot);
                transform.localPosition = VillageMap.Center(foot);
                body.sortingOrder = VillageMap.ActorOrder(transform.localPosition.y) + 1;
                if (shadow) shadow.enabled = false;
                Sleeping = true;
            }
            // 이불이 한 픽셀씩 오르내리는 간격은 1.45초다. 가족끼리 동시에 숨 쉬지 않도록 시차를 둔다.
            int phase = (int)((VillageClock.Now + residentId * 719L) / 1450 % 2);
            if (body.sprite != sleepFrames[phase]) body.sprite = sleepFrames[phase];
            return true;
        }

        Sprite[] CreateSleepFrames(Vector2Int foot)
        {
            var sheet = guest ? map.sleepers : map.hosts;
            // 거리 시트는 축구공(4)과 오락실 아이(9)를 건너뛰고, 상주 시트는 상점 직원을 제외한다.
            int column = residentId switch
            {
                < 19 => residentId - (residentId > 4 ? 1 : 0) - (residentId > 9 ? 1 : 0),
                < 47 => residentId - 38,
                < 63 => 17 + residentId - 47,
                77 => 19,
                _ => 9 + residentId - 63
            };
            // 꽃마당 집의 좁은 통로 옆 이불은 원본처럼 오른쪽으로 4픽셀 옮긴다.
            int shift = map.mapId == 13 && foot.x == 13 ? 4 : 0;
            var pivot = new Vector2((24 - shift) / 48f, 24 / 80f);
            var poses = new Sprite[2];
            for (int i = 0; i < poses.Length; i++)
                poses[i] = Sprite.Create(sheet, new Rect(column * 48, sheet.height - (i + 1) * 80, 48, 80),
                    pivot, VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
            return poses;
        }
    }
}
