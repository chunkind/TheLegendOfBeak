using System;

namespace Beak.World
{
    internal static class VillageClock
    {
        // 원본 PC판과 같은 UTC 기준이다. 현실 2초가 게임 1분이며 종료 중에도 시간이 흐른다.
        public const long DaySeconds = 48 * 60;
        // 기기 시각은 그대로 두고 현재 캐릭터가 잠으로 건너뛴 시간만 더한다.
        internal static long Offset { get; set; }
        public static long Now => DateTimeOffset.UtcNow.ToUnixTimeMilliseconds() + Offset;
        const long DayMilliseconds = DaySeconds * 1000;
        public static long Day => Now / DayMilliseconds;
        public static float Hour => (Now % DayMilliseconds) * 24f / DayMilliseconds;
        public const int WakeHour = 6, NightHour = 20;
        public static bool IsNight(float hour) => hour >= NightHour || hour < WakeHour;

        public static long NextMorning(long now)
        {
            long dawn = now - now % DayMilliseconds + DayMilliseconds / 24 * WakeHour;
            if (now < dawn) return dawn;
            // 입력 판정과 시각 조회 사이에 이미 아침이 됐으면 오늘 그대로 일어난다.
            return now - dawn < (NightHour - WakeHour) * (DayMilliseconds / 24) ? now : dawn + DayMilliseconds;
        }

        public static string Period(int hour) => hour switch
        {
            >= 5 and < WakeHour => "새벽",
            >= WakeHour and < 12 => "아침",
            >= 12 and < 17 => "낮",
            >= 17 and < NightHour => "저녁",
            _ => "밤"
        };
    }
}
