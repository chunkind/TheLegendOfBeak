using UnityEngine;
using UnityEngine.Tilemaps;

namespace Beak.World
{
    // 원본 맵은 왼쪽 위부터 오른쪽과 아래로 칸을 센다. 한 칸은 32픽셀이며 Unity의 1유닛에 해당한다.
    public sealed class VillageMap : MonoBehaviour
    {
        public const int PixelsPerCell = 32;
        public const int RowOrder = 256;
        public const int Street = 1, Forest = 2, NeutiVillage = 3, Rooftop = 37, RoofRoom = 38, ArcheryGym = 39;
        [HideInInspector] public GameObject westVillagePrefab;
        [HideInInspector] public Texture2D sleepers, hosts;
        public string displayName;
        public static bool IsNeutiInterior(int id) => id >= 5 && id <= 20 && id != 9;
        public static bool IsCliffHome(int id) => id == 4 || id >= 21 && id <= 30 || id == 35 || id == 36;
        public int mapId;
        public VillageAquarium aquarium { get; private set; }
        public Tilemap ground;
        public Tilemap collision;
        [HideInInspector] public GameObject portals;
        [HideInInspector] public VillagePortal[] passages;
        [HideInInspector] public SpriteRenderer fade;
        public VillagePlayer LocalPlayer { get; internal set; }
        ResidentRoutes routes;
        internal ResidentRoutes Routes => routes ??= new ResidentRoutes(this);
        VillageCamera clock;
        internal VillageCamera Clock
        {
            get
            {
                if (!clock) clock = FindFirstObjectByType<VillageCamera>();
                return clock;
            }
        }
        internal float Hour => Clock ? clock.Hour : VillageClock.Hour;
        internal bool Storming => Clock && clock.Climate.weather == Weather.Storm;
        internal Texture2D RainUmbrellas => Clock ? clock.RainUmbrellas : null;
        public Vector2Int size;
        public GameObject barriers => collision.gameObject;

        // PC판과 같은 수면 표시를 읽어 담장이나 건물의 충돌 칸을 물로 오인하지 않는다.
        bool[] water;
        static readonly Vector2Int[] CastDirections =
            { Vector2Int.up, Vector2Int.right, Vector2Int.left, Vector2Int.down };

        bool LoadWater()
        {
            if (mapId != Street && mapId != Forest && mapId != NeutiVillage) return false;
            if (water == null)
            {
                water = new bool[size.x * size.y];
                string folder = mapId == Street ? "CliffVillage" : mapId == Forest ? "Forest" : "NeutiVillage";
                var mask = Resources.Load<TextAsset>($"Data/Maps/{folder}/Ice/{mapId}");
                if (!mask) { Debug.LogError($"수면 데이터 누락 {folder}"); return false; }
                foreach (var line in mask.text.Split('\n'))
                {
                    var row = line.Trim().Split(' ', System.StringSplitOptions.RemoveEmptyEntries);
                    if (row.Length != 2 || !int.TryParse(row[0], out int y) || (uint)y >= size.y ||
                        row[1].Length != size.x) continue;
                    for (int x = 0; x < size.x; x++) water[y * size.x + x] = row[1][x] == '+';
                }
            }
            return true;
        }

        internal bool IsWater(Vector2Int cell) =>
            (uint)cell.x < size.x && (uint)cell.y < size.y && LoadWater() && water[cell.y * size.x + cell.x];

        // 주민 경로와 원본 충돌 타일은 유지하고 플레이어의 발 판정에만 얼음을 허용한다.
        internal bool BlocksFoot(Vector2Int cell, bool winter) =>
            IsBlocked(cell) && !(winter && IsWater(cell));

        // 돌과 둑이 섞인 가장자리까지 수면 효과를 그리되 물색은 셰이더에서 판별한다. 보행 허용 범위는 확장하지 않는다.
        internal Texture2D CreateWaterMask()
        {
            if (!LoadWater()) return null;
            var data = new byte[water.Length];
            for (int i = 0; i < water.Length; i++)
            {
                if (!water[i]) continue;
                int x = i % size.x, y = i / size.x;
                for (int v = Mathf.Max(y - 1, 0); v <= Mathf.Min(y + 1, size.y - 1); v++)
                for (int u = Mathf.Max(x - 1, 0); u <= Mathf.Min(x + 1, size.x - 1); u++)
                    data[v * size.x + u] = 255;
            }
            var mask = new Texture2D(size.x, size.y, TextureFormat.R8, false, true)
                { filterMode = FilterMode.Point, wrapMode = TextureWrapMode.Clamp };
            mask.LoadRawTextureData(data);
            mask.Apply(false, true);
            return mask;
        }

        internal bool FishingSpot(Vector2Int cell, Vector2Int look, bool ice, out Vector2Int spot)
        {
            spot = cell;
            if (!LoadWater()) return false;
            // 얼음 위에서는 바로 옆 수면에만 구멍을 낸다. 위쪽 한 칸은 캐릭터에 가려져 마지막에 검사한다.
            if (ice)
            {
                if (!water[cell.y * size.x + cell.x]) return false;
                for (int d = -1; d < CastDirections.Length; d++)
                {
                    var dir = d < 0 ? look : CastDirections[d];
                    if (d < 0 && dir == Vector2Int.down) continue;
                    var p = cell + dir;
                    if ((uint)p.x >= size.x || (uint)p.y >= size.y || !water[p.y * size.x + p.x]) continue;
                    spot = p;
                    return true;
                }
                return false;
            }
            // 석축이나 난간 너머 세 칸까지 허용하되 물 사이에 땅이 나오면 그 앞에서 멈춘다.
            for (int d = -1; d < CastDirections.Length; d++)
            {
                var dir = d < 0 ? look : CastDirections[d];
                if (d >= 0 && dir == look) continue;
                for (int n = 1; n <= 3; n++)
                {
                    var p = cell + dir * n;
                    if ((uint)p.x >= size.x || (uint)p.y >= size.y) break;
                    if (water[p.y * size.x + p.x]) spot = p;
                    else if (spot != cell) break;
                }
                if (spot != cell) return true;
            }
            return false;
        }

        void Awake()
        {
            if (mapId == Street) ConnectHomes();
            // 씬 편집 시 원본 가구가 개별 프리팹으로 교체되므로 실제 배치된 어항을 찾는다.
            if (mapId == RoofRoom) aquarium = GetComponentInChildren<VillageAquarium>(true);
            if (!westVillagePrefab) return;
            // 숲이 처음 켜질 때만 마을을 만든다. 숲을 꺼도 마을과 하리가 함께 꺼지지 않도록 같은 층에 둔다.
            var district = Instantiate(westVillagePrefab, transform.parent);
            district.name = westVillagePrefab.name;
            var village = district.GetComponentInChildren<VillageMap>();
            district.transform.localPosition = transform.localPosition + Vector3.left * (village.size.x + 28);
            village.SetCurrent(false);

            // 씬에 연결된 절벽마을 출구는 그대로 두고, 배치표의 반대편 도착 칸을 기준으로 짝을 찾는다.
            var exits = portals.GetComponentsInChildren<VillagePortal>(true);
            var linked = new System.Collections.Generic.List<VillagePortal>(passages);
            foreach (var back in village.passages)
            {
                if (back.destinationMap != Forest) continue;
                var exit = System.Array.Find(exits, p => p.destinationMap == village.mapId &&
                    Cell(p.transform.localPosition) == back.destinationCell &&
                    p.destinationCell == Cell(back.transform.localPosition) && p.direction == -back.direction);
                if (!exit) throw new System.InvalidOperationException($"숲으로 돌아오는 연결을 확인하세요. {back.name}");
                back.arrival = exit;
                exit.arrival = back;
                linked.Add(exit);
            }
            passages = linked.ToArray();
        }

        void ConnectHomes()
        {
            // 편집된 거리 씬은 유지하고 실내만 별도 위치에 불러온다. 창밖에 보이는 거리도 계속 동작한다.
            var homes = Instantiate(Resources.Load<GameObject>("CliffHomes"), transform.parent);
            homes.name = "CliffHomes";
            homes.transform.localPosition = transform.localPosition + Vector3.right * (size.x + 64);
            var doors = portals.GetComponentsInChildren<VillagePortal>(true);
            var linked = new System.Collections.Generic.List<VillagePortal>(passages);
            foreach (var room in homes.GetComponentsInChildren<VillageMap>(true))
            {
                var door = System.Array.Find(doors, p => p.destinationMap == room.mapId);
                if (!door) continue;
                // 실내 출구는 최대 세 칸이다. 중앙 칸으로 들어오고 어느 칸에서 나가도 같은 문으로 돌아온다.
                foreach (var exit in room.passages)
                {
                    exit.arrival = door;
                    exit.destinationCell = Cell(door.transform.localPosition);
                    if (Cell(exit.transform.localPosition) == door.destinationCell) door.arrival = exit;
                }
                if (!door.arrival || room.IsBlocked(door.destinationCell))
                    throw new System.InvalidOperationException($"주택 출입구를 확인하세요. {room.displayName}");
                linked.Add(door);
            }
            passages = linked.ToArray();
        }

        // 옥상 난간 너머와 옥탑방 창문으로 거리를 지나는 주민이 보여야 하므로 거리 자체는 계속 켜 둔다.
        // 이동을 막는 타일과 출입구는 플레이어가 있는 층에서만 활성화한다.
        public void SetCurrent(bool current)
        {
            if (mapId == Street)
            {
                barriers.SetActive(current);
                portals.SetActive(current);
            }
            else gameObject.SetActive(current);
        }

        // 타일맵은 칸의 왼쪽 아래가 기준이다. 원본 첫 칸은 타일 (0, -1)이고 중심은 (0.5, -0.5)다.
        public static Vector3Int TileCell(Vector2Int cell) => new(cell.x, -1 - cell.y, 0);

        // 맵 밖이거나 충돌 타일맵에 타일이 칠해진 칸은 바닥 그림과 관계없이 이동을 막는다.
        public bool IsBlocked(Vector2Int cell) =>
            (uint)cell.x >= size.x || (uint)cell.y >= size.y || collision.HasTile(TileCell(cell));

        // 칸의 중심은 왼쪽 위에서 오른쪽과 아래로 반 칸씩 떨어진 위치다.
        public static Vector2 Center(Vector2Int cell) => new Vector2(cell.x + .5f, -cell.y - .5f);
        public static Vector2Int Cell(Vector2 position) =>
            new Vector2Int(Mathf.FloorToInt(position.x), Mathf.FloorToInt(-position.y));

        // 각 행의 그리기 순서 중 앞 절반은 원본 시트와 배치 순서를 따르는 건물과 소품에 배정한다.
        // 뒤 절반은 캐릭터에 배정해 같은 행의 소품보다 앞에 보이게 한다.
        public static int ActorOrder(float worldY)
        {
            float row = -worldY - .5f;
            int y = Mathf.FloorToInt(row);
            // 같은 높이에서 그림자, 주민, 플레이어 순으로 그리도록 픽셀마다 세 자리를 확보한다.
            return y * RowOrder + RowOrder / 2 + Mathf.FloorToInt((row - y) * PixelsPerCell) * 3;
        }
    }
}
