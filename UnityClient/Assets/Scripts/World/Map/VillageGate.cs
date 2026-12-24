using UnityEngine;

namespace Beak.World
{
    // 마당 대문은 플레이어가 가까이 오면 같은 맵 안에서 자동으로 여닫힌다.
    [RequireComponent(typeof(SpriteRenderer))]
    public sealed class VillageGate : MonoBehaviour
    {
        public Sprite[] frames;
        VillageMap map;
        SpriteRenderer gate;
        float open;

        void Awake()
        {
            map = GetComponentInParent<VillageMap>();
            gate = GetComponent<SpriteRenderer>();
        }

        void LateUpdate()
        {
            bool nearby = false;
            if (map && map.LocalPlayer)
            {
                // 대문 그림의 중심이 통행 지점보다 반 칸 위에 있어 거리 계산 시 높이를 보정한다.
                Vector2 delta = map.LocalPlayer.transform.position - transform.position;
                nearby = Mathf.Abs(delta.x) <= 1.5f && Mathf.Abs(delta.y + .5f) <= 1.8f;
                var friends = map.LocalPlayer.Friends;
                for (int i = 0; !nearby && i < friends.Poses.Length; i++)
                {
                    var guest = friends.Poses[i];
                    if (i == friends.Slot || guest.map != map.mapId) continue;
                    delta = guest.point - (Vector2)(transform.position - map.transform.position);
                    nearby = Mathf.Abs(delta.x) <= 1.5f && Mathf.Abs(delta.y + .5f) <= 1.8f;
                }
            }
            // 문이 움직이는 도중에 플레이어가 돌아서도 현재 열린 정도에서 이어서 여닫는다.
            open = Mathf.MoveTowards(open, nearby ? 1 : 0, Time.deltaTime * (nearby ? 5 : 3.5f));
            gate.sprite = frames[Mathf.RoundToInt(open * (frames.Length - 1))];
        }
    }
}
