using UnityEngine;

namespace Beak.World
{
    // 문이나 계단 앞을 스쳐 지나갈 때는 이동하지 않고, 입구를 향해 밀어야 맵이 바뀐다.
    public sealed class VillagePortal : MonoBehaviour
    {
        public Vector2Int direction;
        public int destinationMap;
        public Vector2Int destinationCell;
        [HideInInspector] public VillageMap area;
        [HideInInspector] public VillagePortal arrival;
        public SpriteRenderer door;
        public Sprite[] frames;

        public bool Accepts(Vector2 position, Vector2 input)
        {
            // 입력 크기에 비례해 기준을 정하므로 조이스틱을 약하게 밀어도 같은 각도에서 진입할 수 있다.
            float push = Vector2.Dot(input, direction);
            if (push <= 0 || push < .8f * input.magnitude) return false;
            Vector2 offset = position - (Vector2)transform.localPosition;
            // 문턱을 기준으로 전후 거리와 좌우 거리를 따로 구해 폭 한 칸 안에 들어왔는지 확인한다.
            float along = Vector2.Dot(offset, direction);
            float across = Mathf.Abs(offset.x * direction.y - offset.y * direction.x);
            // 라디오집 2층은 폭 한 칸인 외부 계단에서 바로 왼쪽으로 꺾는다.
            // 계단을 오르며 벽 쪽으로 치우쳐도 문과 같은 칸이면 들어갈 수 있어야 한다.
            if (direction.x != 0 && VillageMap.IsCliffHome(destinationMap))
                return Mathf.Abs(along) <= .4f && across <= .5f;
            return along >= -.05f && along <= .4f && across <= .5f;
        }

        public void ShowDoor(float open)
        {
            if (door) door.sprite = frames[Mathf.FloorToInt(Mathf.Clamp01(open) * (frames.Length - 1))];
        }
    }
}
