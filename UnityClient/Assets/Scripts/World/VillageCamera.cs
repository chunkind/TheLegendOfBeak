using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.Rendering.Universal;

namespace Beak.World
{
    // 조이스틱이 터치 위치를 계산하기 전에 카메라가 화면 크기와 배율을 갱신한다.
    [DefaultExecutionOrder(-100)]
    [RequireComponent(typeof(Camera), typeof(PixelPerfectCamera))]
    public sealed class VillageCamera : MonoBehaviour
    {
        public VillageMap map;
        public const int ReferenceWidth = 432;
        public const int ReferenceHeight = 768;

        PixelPerfectCamera pixels;
        Vector2 home, center, previous;
        Pointer drag;
        bool lookingAround;
        int screenWidth, screenHeight;

        public Vector2 ViewSize { get; private set; }
        public Rect Viewport { get; private set; }
        public float DisplayScale { get; private set; }

        void Awake()
        {
            pixels = GetComponent<PixelPerfectCamera>();
            center = home = transform.position;
            UpdateViewport();
            if (Application.isMobilePlatform) Application.targetFrameRate = 60;
        }

        void Update()
        {
            if (screenWidth != Screen.width || screenHeight != Screen.height) UpdateViewport();
        }

        void UpdateViewport()
        {
            screenWidth = Mathf.Max(1, Screen.width);
            screenHeight = Mathf.Max(1, Screen.height);
            float aspect = (float)screenWidth / screenHeight;
            // 가로 화면에서는 세로형 구도를 유지하고, 세로로 긴 휴대폰에서는 거리의 위아래를 더 보여 준다.
            int width = ReferenceWidth, height = ReferenceHeight;
            if (aspect < 1f)
            {
                width = Mathf.Max(width, 2 * Mathf.RoundToInt(ReferenceHeight * aspect / 2));
                height = Mathf.Max(height, 2 * Mathf.RoundToInt(ReferenceWidth / aspect / 2));
            }
            // 작은 실내에 들어가도 픽셀 배율과 터치 좌표가 달라지지 않도록 화면 크기를 기준으로 삼는다.
            pixels.refResolutionX = width;
            pixels.refResolutionY = height;
            ViewSize = new Vector2(width, height);
            DisplayScale = Mathf.Min((float)screenWidth / width, (float)screenHeight / height);
            var size = ViewSize * DisplayScale;
            // 화면 중앙에서 여백을 제외한 실제 게임 영역을 구해 드래그와 조이스틱에 함께 쓴다.
            Viewport = new Rect((new Vector2(screenWidth, screenHeight) - size) * .5f, size);
            drag = null;
        }

        public void Follow(VillageMap next)
        {
            map = next;
            drag = null;
            lookingAround = false;
        }

        void LateUpdate()
        {
            var player = map.LocalPlayer;
            var keys = Keyboard.current;
            // 주변을 둘러보다가 캐릭터를 조작하거나 Home 키를 누르면 다시 캐릭터를 따라간다.
            if ((player && player.Controlling) || (keys != null && keys.homeKey.wasPressedThisFrame))
            {
                drag = null;
                lookingAround = false;
            }
            else
            {
                var pointer = Pointer.current;
                if (pointer != null && pointer.press.wasPressedThisFrame && Viewport.Contains(pointer.position.ReadValue()))
                {
                    drag = pointer;
                    previous = pointer.position.ReadValue();
                }
                if (drag != null)
                {
                    if (!drag.added || !drag.press.isPressed) drag = null;
                    else
                    {
                        Vector2 now = drag.position.ReadValue();
                        if (now != previous) lookingAround = true;
                        // 드래그한 만큼 배경이 따라오도록 화면 픽셀을 칸 단위로 바꿔 카메라를 반대로 움직인다.
                        center -= (now - previous) / (DisplayScale * VillageMap.PixelsPerCell);
                        previous = now;
                    }
                }
            }

            if (!lookingAround)
                center = player ? (Vector2)(player.transform.position - map.transform.position) + Vector2.up * .5f : home;
            Focus(center);
        }

        public void Focus(Vector2 point)
        {
            const float ppu = VillageMap.PixelsPerCell;
            var half = ViewSize / (2 * ppu);
            // 화면이 옥상보다 길면 아래쪽을 맞춰 난간 너머의 실제 언덕을 보여 준다.
            // 조이스틱을 잡은 엄지가 장독을 가리지 않도록 왼쪽으로 한 칸 더 보여 준다.
            bool roof = map.mapId == VillageMap.Rooftop;
            float left = roof ? -1 : 0;
            center.x = 2 * half.x >= map.size.x ? map.size.x * .5f :
                Mathf.Clamp(point.x, half.x + left, map.size.x - half.x);
            center.y = 2 * half.y >= map.size.y ?
                (roof ? half.y - map.size.y : -map.size.y * .5f) :
                Mathf.Clamp(point.y, half.y - map.size.y, -half.y);
            var world = (Vector2)map.transform.position + center;
            // 맵의 위치까지 더한 뒤 픽셀 경계에 맞춰 카메라 이동 중 픽셀 아트가 흔들리지 않게 한다.
            transform.position = new Vector3(Mathf.Round(world.x * ppu) / ppu,
                Mathf.Round(world.y * ppu) / ppu, transform.position.z);
        }

        void OnApplicationFocus(bool focused) { if (!focused) drag = null; }
    }
}
