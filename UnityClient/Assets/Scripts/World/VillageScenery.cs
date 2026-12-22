using UnityEngine;

namespace Beak.World
{
    // 원본 시트마다 앞뒤 순서를 정하는 기준점이 다르다. 전선이나 다리는 그림 밖에 기준점이 있을 수 있다.
    // 프리팹을 옮긴 뒤에도 앞뒤 순서를 올바르게 계산하도록 그림 중심과 기준점 사이의 거리를 보관한다.
    [ExecuteAlways, RequireComponent(typeof(SpriteRenderer))]
    public sealed class VillageScenery : MonoBehaviour
    {
        // 그림 중심보다 기준점이 아래에 있으면 양수, 위에 있으면 음수로 픽셀 거리를 기록한다.
        [Tooltip("Signed distance in pixels from the image centre down to the sorting anchor.")]
        public int anchorOffset;
        [Range(0, VillageMap.RowOrder / 2 - 2)] public int orderInRow;
        public SpriteRenderer door;
        int lastOrder = int.MinValue;

        void OnEnable() => RefreshOrder();

#if UNITY_EDITOR
        // 배치 중에는 그리기 순서를 즉시 갱신한다. 모바일 빌드에서는 고정된 건물을 매 프레임 검사할 필요가 없다.
        void Update()
        {
            if (!Application.isPlaying) RefreshOrder();
        }
#endif

        public void RefreshOrder()
        {
            // 위로 커지는 Unity 좌표를 아래로 커지는 맵의 행 번호로 바꾼 뒤 기준점까지의 거리를 더한다.
            float y = -transform.localPosition.y + anchorOffset / (float)VillageMap.PixelsPerCell;
            int order = Mathf.Clamp(Mathf.FloorToInt(y), 0, 126) * VillageMap.RowOrder + orderInRow;
            if (lastOrder == order) return;
            lastOrder = order;
            var sprite = GetComponent<SpriteRenderer>();
            if (sprite.sortingOrder != order) sprite.sortingOrder = order;
            // 문은 건물 바로 다음에 그려 같은 행의 캐릭터가 문 앞을 지나갈 수 있게 한다.
            if (door && door.sortingOrder != order + 1) door.sortingOrder = order + 1;
        }
    }
}
