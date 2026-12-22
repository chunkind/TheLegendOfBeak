using UnityEngine;

namespace Beak.World
{
    // 집의 침대 프리팹을 옮기면 부활 위치와 일어설 자리도 함께 이동한다.
    [RequireComponent(typeof(SpriteRenderer))]
    public sealed class VillageBed : MonoBehaviour
    {
        const int Ppu = VillageMap.PixelsPerCell;
        SpriteRenderer quilt;
        public VillageMap Room => GetComponentInParent<VillageMap>(true);
        public Vector2Int Cell => VillageMap.Cell(transform.position - Room.transform.position);

        internal bool Near(Vector2Int cell)
        {
            var offset = cell - Cell;
            return offset.x == 2 && (offset.y == 0 || offset.y == 1);
        }

        public Vector2Int Bedside()
        {
            var room = Room;
            var bed = Cell;
            foreach (var offset in new[] { new Vector2Int(2, 0), new Vector2Int(2, 1),
                         new Vector2Int(-2, 0), new Vector2Int(0, 2) })
                if (!room.IsBlocked(bed + offset)) return bed + offset;
            // 침대 주위까지 막았을 때는 방의 출입구로 복귀한다.
            return VillageMap.Cell(room.passages[0].transform.localPosition);
        }

        public void Cover(bool resting)
        {
            if (!quilt && resting)
            {
                // 원본 침대의 이불 윗단을 하리 앞에 한 번 더 그려 얼굴 아래부터 덮는다.
                var bed = GetComponent<SpriteRenderer>();
                var source = bed.sprite;
                var area = new Rect(source.rect.x + 9, source.rect.yMax - 53, 46, 39);
                quilt = new GameObject("Quilt").AddComponent<SpriteRenderer>();
                quilt.transform.SetParent(transform, false);
                quilt.transform.localPosition = Vector2.down * (2.5f / Ppu);
                quilt.sprite = Sprite.Create(source.texture, area, Vector2.one * .5f, Ppu, 0, SpriteMeshType.FullRect);
                quilt.sharedMaterial = bed.sharedMaterial;
                quilt.sortingOrder = VillageMap.ActorOrder(-Cell.y - .5f) + 8;
            }
            if (quilt) quilt.enabled = resting;
        }

        void OnDestroy()
        {
            if (quilt) Destroy(quilt.sprite);
        }
    }
}
