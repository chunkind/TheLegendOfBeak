using UnityEngine;

namespace Beak.World
{
    public sealed partial class VillagePlayer
    {
        bool positionReady;
        Vector2 lastSample;
        double movedAt, savedAt, retryAfter;

        static VillageMap ResolveMap(int id)
        {
            static VillageMap Find(int mapId) => System.Array.Find(
                FindObjectsByType<VillageMap>(FindObjectsInactive.Include, FindObjectsSortMode.None),
                area => area.mapId == mapId);

            var destination = Find(id);
            if (destination || (id != VillageMap.NeutiVillage && !VillageMap.IsNeutiInterior(id)))
                return destination;

            // 느티나무 마을과 그 실내는 숲을 처음 켰을 때 생성된다.
            var woods = Find(VillageMap.Forest);
            if (!woods || woods.gameObject.activeSelf) return null;
            woods.gameObject.SetActive(true);
            woods.gameObject.SetActive(false);
            return Find(id);
        }

        static void PrepareResidents(VillageMap destination)
        {
            // 거리에서 한 프레임도 보내지 않고 집으로 직행해도 귀가 주민을 구성한다.
            if (VillageMap.IsNeutiInterior(destination.mapId))
            {
                var town = System.Array.Find(FindObjectsByType<VillageMap>(FindObjectsInactive.Include,
                    FindObjectsSortMode.None), area => area.mapId == VillageMap.NeutiVillage);
                if (town && !town.gameObject.activeSelf)
                {
                    town.SetCurrent(true);
                    foreach (var npc in town.GetComponentsInChildren<VillageResident>()) npc.InitializeSchedule();
                    town.SetCurrent(false);
                }
            }
        }

        void RestorePosition()
        {
            var saved = Inventory.LastLocation;
            var target = saved.mapId > 0 && Inventory.HP > 0 ? ResolveMap(saved.mapId) : null;
            var point = saved.position;
            // 궁술장 실내를 사무실로 줄이기 전에 저장한 위치가 방 밖이면 입구에서 이어간다.
            if (target && target.mapId == VillageMap.ArcheryGym &&
                (point.x >= target.size.x || point.y <= -target.size.y))
                point = VillageMap.Center(new Vector2Int(target.size.x / 2, target.size.y - 2));
            bool valid = target && point.x >= 0 && point.x < target.size.x && point.y <= 0 && point.y > -target.size.y;
            if (valid)
            {
                PrepareResidents(target);
                Enter(target, VillageMap.Cell(point), Vector2.down);
                position = point;
                if ((uint)saved.facing <= (int)Facing.Right) facing = (Facing)saved.facing;
                // 타일 편집, 해빙 또는 주민 이동으로 발을 디딜 수 없으면 같은 맵의 빈 칸을 먼저 찾는다.
                valid = CanStand(point) || FindLanding(CurrentCell);
            }
            if (!valid && bed) Enter(bed.Room, bed.Bedside(), Vector2.down);
            positionReady = true;
            lastSample = position;
            Draw(0);
        }

        void LateUpdate() => SavePosition(false);
        void OnApplicationPause(bool paused) { if (paused) SavePosition(true); }
        void OnApplicationFocus(bool focused) { if (!focused) SavePosition(true); }
        void OnApplicationQuit() => SavePosition(true);

        internal bool SavePosition(bool flush)
        {
            if (!positionReady || !map || !Inventory.Available || Inventory.HP == 0 || reviving) return false;
            // 문으로 걸어가는 연출 좌표와 이불 안쪽은 재접속 위치로 쓰지 않는다.
            if (visitingWorld) return true;
            var point = sleeping && bed ? VillageMap.Center(bed.Bedside()) :
                crossing && crossing.area == map ? approach : position;
            double now = Time.unscaledTimeAsDouble;
            if (point != lastSample)
            {
                lastSample = point;
                movedAt = now;
            }
            var saved = Inventory.LastLocation;
            if (saved.mapId == map.mapId)
            {
                if (saved.position == point && saved.facing == (int)facing) return true;
                // 이동 중에는 5초마다, 멈추면 0.5초 뒤 저장한다. 맵 변경과 앱 중단은 즉시 기록한다.
                if (!flush && now - movedAt < .5 && now - savedAt < 5) return false;
            }
            if (!flush && now < retryAfter) return false;
            if (Inventory.SaveLocation(new PlayerInventory.Location {
                mapId = map.mapId, position = point, facing = (int)facing }))
            {
                savedAt = now;
                return true;
            }
            retryAfter = now + 5;
            Debug.LogWarning("마지막 위치를 저장하지 못했습니다.", this);
            return false;
        }
    }
}
