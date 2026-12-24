using UnityEngine;
using UnityEngine.Tilemaps;

namespace Beak.World
{
    // 타일 팔레트에서 칠할 수 있도록 렌더러는 켜 두고, 편집 중에 선택한 충돌 레이어만 표시한다.
    // 플레이 모드로 전환할 때는 선택 상태와 관계없이 빨간 충돌 표시를 숨긴다.
    [ExecuteAlways, RequireComponent(typeof(TilemapRenderer))]
    public sealed class VillageCollisionOverlay : MonoBehaviour
    {
        void OnEnable()
        {
            Refresh();
#if UNITY_EDITOR
            UnityEditor.Selection.selectionChanged += Refresh;
            UnityEditor.EditorApplication.playModeStateChanged += ChangeMode;
#endif
        }

#if UNITY_EDITOR
        void ChangeMode(UnityEditor.PlayModeStateChange mode) => Refresh();

        void OnDisable()
        {
            UnityEditor.Selection.selectionChanged -= Refresh;
            UnityEditor.EditorApplication.playModeStateChanged -= ChangeMode;
        }
#endif

        public void Refresh()
        {
            bool visible = false;
#if UNITY_EDITOR
            visible = !UnityEditor.EditorApplication.isPlayingOrWillChangePlaymode &&
                UnityEditor.Selection.activeGameObject == gameObject;
#endif
            // 표시만 끄므로 타일의 충돌 판정은 그대로 유지된다.
            GetComponent<TilemapRenderer>().forceRenderingOff = !visible;
        }
    }
}
