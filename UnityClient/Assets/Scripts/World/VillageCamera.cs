using UnityEngine;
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
        Vector2 home;
        int screenWidth, screenHeight;

        public Vector2 ViewSize { get; private set; }
        public Rect Viewport { get; private set; }
        public float DisplayScale { get; private set; }
        VillageLighting lighting;
        VillagePrecipitation particles;
        long summerStart;
        uint weatherSeed;
        internal VillageClimate Climate { get; private set; }

        internal FriendSession SharedWorld
        {
            get
            {
                var session = map && map.LocalPlayer ? map.LocalPlayer.Friends : null;
                return session != null && session.Online && session.HasEnvironment ? session : null;
            }
        }

        internal Texture2D RainUmbrellas => Climate.weather is Weather.Rain or Weather.Storm ? lighting.Umbrellas : null;

        internal Sprite ResidentOutfit(Sprite original, int column, int pose) =>
            lighting.Outfit(original, column, pose, Climate.season);

        internal void SetCalendar(long day, string character)
        {
            summerStart = day;
            weatherSeed = 5297;
            foreach (char c in character) weatherSeed = unchecked(weatherSeed * 31 + c);
        }
#if UNITY_EDITOR
        public bool previewSeason;
        public Season season = Season.Spring;
        public Weather previewWeather = Weather.Auto;
        [Tooltip("조명과 표시 시각만 미리 봅니다. 어항 등 저장 기록에는 영향을 주지 않습니다.")]
        public bool previewTime;
        [Range(0f, 23.99f)] public float previewHour = 12;
#endif
        public float Hour { get; private set; }

        void Awake()
        {
            pixels = GetComponent<PixelPerfectCamera>();
            home = transform.position;
            lighting = new VillageLighting(map);
            particles = new VillagePrecipitation(transform);
            UpdateViewport();
            if (Application.isMobilePlatform) Application.targetFrameRate = 60;
        }

        void Update() => RefreshClock();

        internal void RefreshClock()
        {
            // 주민과 조명이 같은 프레임의 시각을 읽도록 주민 이동보다 먼저 갱신한다.
            Hour = VillageClock.Hour;
            long now = VillageClock.Now;
            var shared = SharedWorld;
            if (shared != null)
            {
                Climate = shared.ServerClimate(now);
                if (screenWidth != Screen.width || screenHeight != Screen.height) UpdateViewport();
                return;
            }
            int selected = -1;
            Weather mode = Weather.Auto;
#if UNITY_EDITOR
            if (previewTime)
            {
                Hour = previewHour;
                now = VillageClock.Day * VillageClock.DaySeconds * 1000 + (long)(Hour * 120000);
            }
            if (previewSeason) selected = (int)season;
            mode = previewWeather;
#endif
            Climate = VillageClimate.Evaluate(now, summerStart, weatherSeed, selected, mode);
#if UNITY_EDITOR
            if (mode == Weather.Storm)
            {
                var preview = Climate;
                preview.time = (long)(Time.timeAsDouble * 1000);
                preview.strike = preview.time / 20000 * 20000 + 3000;
                Climate = preview;
            }
#endif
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
            // 화면 여백을 제외한 실제 게임 영역을 조이스틱과 대화·퀵슬롯의 공통 기준으로 쓴다.
            Viewport = new Rect((new Vector2(screenWidth, screenHeight) - size) * .5f, size);
        }

        public void Follow(VillageMap next) => map = next;

        readonly VillageAmbience ambience = new();

        void LateUpdate()
        {
            lighting.Apply(map, Hour, Climate);
            // 이동과 맵 전환이 끝난 뒤 하리의 발에서 반 칸 위를 바라본다. 터치는 조작 UI에서만 처리한다.
            var player = map.LocalPlayer;
            Focus(player ? player.Feet + Vector2.up * .5f : home);
            particles.Draw(this, Climate);
            ambience.Draw(this, Climate);
        }

        void OnDestroy()
        {
            ambience.Dispose();
            particles?.Dispose();
            lighting?.Dispose();
        }

        // PC판의 600px 화면에서 전망대 13행 중앙까지 올리는 거리다.
        internal const float LookoutLift = 13.5f - 300f / VillageMap.PixelsPerCell;

        internal static float LookoutOffset(Vector2 point)
        {
            // 추적점은 발보다 반 칸 위다. 셀로 반올림하지 않아 방향을 바꿔도 화면이 튀지 않는다.
            float dx = Mathf.Abs(point.x - 51.5f);
            float across = Mathf.SmoothStep(0, 1, (14f - dx) / 6f);
            float approach = Mathf.SmoothStep(0, 1, (19f + point.y) / 6f);
            return LookoutLift * across * approach;
        }

        public void Focus(Vector2 point)
        {
            const float ppu = VillageMap.PixelsPerCell;
            var half = ViewSize / (2 * ppu);
            // 옥상 아래 실제 거리와 건물 외벽을 더 보여 줘 조작부와 캐릭터를 분리한다.
            // 조이스틱을 잡은 엄지가 장독을 가리지 않도록 왼쪽으로 한 칸 더 보여 준다.
            bool roof = map.mapId == VillageMap.Rooftop;
            float left = roof ? -1 : 0;
            Vector2 center;
            center.x = 2 * half.x >= map.size.x ? map.size.x * .5f :
                Mathf.Clamp(point.x, half.x + left, map.size.x - half.x);
            center.y = 2 * half.y >= map.size.y ?
                (roof ? half.y - map.size.y : -map.size.y * .5f) :
                Mathf.Clamp(point.y, half.y - map.size.y, -half.y);
            if (roof && half.y * 2 >= map.size.y)
                center.y -= Mathf.Min(half.y * .36f, 176f / ppu);
            // 세로 화면은 전망대에 닿기 전에 상단 제한에 걸리므로 제한 후에 하늘을 더 보여 준다.
            if (map.mapId == VillageMap.Street && lighting.HasSky)
                center.y += LookoutOffset(point);
            var world = (Vector2)map.transform.position + center;
            // 맵의 위치까지 더한 뒤 픽셀 경계에 맞춰 카메라 이동 중 픽셀 아트가 흔들리지 않게 한다.
            transform.position = new Vector3(Mathf.Round(world.x * ppu) / ppu,
                Mathf.Round(world.y * ppu) / ppu, transform.position.z);
        }
    }
}
