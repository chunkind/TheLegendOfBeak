using UnityEngine;
using UnityEngine.Tilemaps;

namespace Beak.World
{
    // 원본 맵은 왼쪽 위부터 오른쪽과 아래로 칸을 센다. 한 칸은 32픽셀이며 Unity의 1유닛에 해당한다.
    public sealed class VillageMap : MonoBehaviour
    {
        public const int PixelsPerCell = 32;
        public const int RowOrder = 256;
        public const int Street = 1, Forest = 2, Rooftop = 37, RoofRoom = 38;
        public int mapId;
        public Tilemap ground;
        public Tilemap collision;
        [HideInInspector] public GameObject portals;
        [HideInInspector] public VillagePortal[] passages;
        [HideInInspector] public SpriteRenderer fade;
        public VillagePlayer LocalPlayer { get; internal set; }
        public Vector2Int size;
        public GameObject barriers => collision.gameObject;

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
