using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.InputSystem.Controls;

namespace Beak.World
{
    // 조명이 적용되지 않는 조이스틱을 직교 카메라에 붙이고 게임 화면의 픽셀 배율에 맞춘다.
    // 카메라가 화면 영역을 정한 뒤, 플레이어가 이동 입력을 읽기 전에 갱신한다.
    [DefaultExecutionOrder(-50)]
    [RequireComponent(typeof(SpriteRenderer))]
    public sealed class VirtualJoystick : MonoBehaviour
    {
        public SpriteRenderer knob;
        const float HitRadius = 64f, Travel = 31f, DeadZone = 5f;
        const float CenterY = 100f;
        internal const float ControlTop = CenterY + HitRadius;
        bool inputBlocked;

        public bool Held => touch != null || mouse != null;
        public Vector2 Value { get; private set; }

        VillageCamera view;
        SpriteRenderer pad;
        Vector2 origin;
        Rect lastViewport, lastSafe;
        TouchControl touch;
        int finger;
        Mouse mouse;

        void Awake()
        {
            view = GetComponentInParent<VillageCamera>();
            pad = GetComponent<SpriteRenderer>();
            Layout();
        }

        void Layout()
        {
            Release();
            lastViewport = view.Viewport;
            lastSafe = Screen.safeArea;
            // 기기 안전 영역의 여백 중 게임 화면과 겹치는 부분만 더해 검은 띠의 폭이 두 번 반영되지 않게 한다.
            Vector2 inset = Vector2.Max(Vector2.zero, lastSafe.min - lastViewport.min) / view.DisplayScale;
            Vector2 local = Vector2Int.RoundToInt(inset + new Vector2(84, CenterY));
            // 터치 판정에는 화면 좌표를, 조이스틱 배치에는 카메라 기준 좌표를 쓴다.
            origin = lastViewport.min + local * view.DisplayScale;
            var offset = (local - view.ViewSize * .5f) / VillageMap.PixelsPerCell;
            transform.localPosition = new Vector3(offset.x, offset.y, 1f);
        }

        // 대화를 시작할 때 잡고 있던 손가락은 대화가 끝나도 새 터치로 간주하지 않는다.
        internal void BlockInput(bool blocked)
        {
            inputBlocked = blocked;
            if (blocked) Release();
        }

        bool Hits(Vector2 point)
        {
            float radius = HitRadius * view.DisplayScale;
            return (point - origin).sqrMagnitude <= radius * radius;
        }

        void Update()
        {
            if (lastViewport != view.Viewport || lastSafe != Screen.safeArea) Layout();
            if (inputBlocked) return;
            if (touch != null)
            {
                if (!touch.device.added || !touch.press.isPressed || touch.touchId.ReadValue() != finger)
                    Release();
            }
            if (mouse != null && (!mouse.added || !mouse.leftButton.isPressed)) Release();

            // 조이스틱을 처음 누른 손가락의 터치 ID를 유지한다.
            // 다른 손가락으로 퀵슬롯을 눌러도 조이스틱 조작이 끊기지 않게 한다.
            if (!Held && Touchscreen.current != null)
            {
                foreach (var slot in Touchscreen.current.touches)
                {
                    if (!slot.press.wasPressedThisFrame || !slot.press.isPressed || !Hits(slot.position.ReadValue())) continue;
                    touch = slot;
                    finger = slot.touchId.ReadValue();
                    break;
                }
            }
            var cursor = Mouse.current;
            if (!Held && cursor != null && cursor.leftButton.wasPressedThisFrame &&
                cursor.leftButton.isPressed && Hits(cursor.position.ReadValue())) mouse = cursor;

            if (!Held) return;
            Vector2 point = touch != null ? touch.position.ReadValue() : mouse.position.ReadValue();
            // 화면 배율을 제거한 뒤 중심에서 5픽셀 이내는 정지, 31픽셀 이상은 최고 속도로 처리한다.
            Vector2 delta = (point - origin) / view.DisplayScale;
            float amount = Mathf.InverseLerp(DeadZone, Travel, delta.magnitude);
            Vector2 direction = delta.normalized;
            // 폭이 한 칸인 계단에서 손가락이 조금 빗나가도 직진하도록 작은 축 입력을 무시한다.
            if (Mathf.Abs(direction.x) < .16f) direction.x = 0;
            if (Mathf.Abs(direction.y) < .16f) direction.y = 0;
            Value = direction.normalized * amount;
            knob.transform.localPosition = (Vector2)Vector2Int.RoundToInt(Vector2.ClampMagnitude(delta, Travel)) /
                VillageMap.PixelsPerCell;
            pad.color = knob.color = Color.white;
        }

        void Release()
        {
            mouse = null;
            touch = null;
            Value = Vector2.zero;
            if (knob) knob.transform.localPosition = Vector3.zero;
            if (pad) pad.color = new Color(1, 1, 1, .76f);
            if (knob) knob.color = new Color(1, 1, 1, .9f);
        }

        // 앱 전환 중에는 손을 뗀 신호를 놓칠 수 있으므로 입력을 초기화해 복귀 후의 자동 이동을 막는다.
        void OnDisable() => Release();
        void OnApplicationFocus(bool focused) { if (!focused) Release(); }
        void OnApplicationPause(bool paused) { if (paused) Release(); }
    }
}
