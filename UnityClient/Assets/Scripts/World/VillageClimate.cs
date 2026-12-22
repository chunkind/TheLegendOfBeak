using UnityEngine;

namespace Beak.World
{
    public enum Season { Spring, Summer, Autumn, Winter }
    public enum Weather { Auto, Clear, Rain, Storm, Snow }

    internal struct VillageClimate
    {
        public Season season;
        public int day;
        public Weather weather;
        public float clouds, strength;
        public long time, strike;

        public string SeasonName => season switch
        {
            Season.Spring => "봄", Season.Summer => "여름", Season.Autumn => "가을", _ => "겨울"
        };
        public string WeatherName => weather switch
        {
            Weather.Rain => "비", Weather.Storm => "폭우", Weather.Snow => "눈", _ => clouds > .1f ? "흐림" : "맑음"
        };

        // PC판 WorldWeather와 같은 날짜별 추첨을 사용해 재접속이나 맵 전환으로 예보가 바뀌지 않는다.
        internal static uint Mix(uint n)
        {
            unchecked
            {
                n = (n ^ (n >> 16)) * 0x7feb352du;
                n = (n ^ (n >> 15)) * 0x846ca68bu;
                return n ^ (n >> 16);
            }
        }

        static float Fraction(ref uint state)
        {
            state = (uint)(state * 48271L % 2147483647);
            return state % 10000 / 10000f;
        }

        static float Ramp(float v) => Mathf.SmoothStep(0, 1, v);

        public static VillageClimate Evaluate(long now, long summerStart, uint seed, int previewSeason = -1,
            Weather mode = Weather.Auto)
        {
            const long period = VillageClock.DaySeconds * 1000 / 6;
            long date = now / (period * 6);
            int index = (int)(((date - summerStart + 7) % 28 + 28) % 28);
            var season = (Season)(previewSeason < 0 ? index / 7 : previewSeason);
            var result = new VillageClimate { season = season, day = index % 7 + 1, time = now, weather = Weather.Clear };
            if (mode == Weather.Clear) return result;
            bool winter = season == Season.Winter;
            int chance = season switch { Season.Spring => 15, Season.Summer => 35, Season.Autumn => 20, _ => 0 };
            uint roll = Mix(seed ^ unchecked((uint)date * 0x9e3779b9u));
            long window = (now + period / 2) / period;
            bool storm = roll % 100 < chance && window - date * 6 == 1 + roll / 100 % 5;
            uint state = unchecked((uint)window + seed) % 2147483647;
            if (state == 0) state = 1;
            Fraction(ref state);
            float duration = storm ? 210 + 90 * Fraction(ref state) : winter ? 130 + 80 * Fraction(ref state) : 90 + 90 * Fraction(ref state);
            float start = storm ? (480 - duration) * .5f + 90 * (Fraction(ref state) - .5f) : 45 + (390 - duration) * Fraction(ref state);
            long begin = window * period - period / 2 + (long)(start * 1000);
            float elapsed = (now - begin) / 1000f;
            float edge = Mathf.Min(elapsed, duration - elapsed);
            result.clouds = Ramp((edge + 19) / 26) * (winter ? .38f : 1);
            if (mode != Weather.Auto)
            {
                result.clouds = mode == Weather.Snow ? .38f : 1;
                result.strength = mode == Weather.Rain ? .85f : .96f;
                result.weather = mode;
            }
            else if (edge > 0)
            {
                result.weather = storm ? Weather.Storm : winter ? Weather.Snow : Weather.Rain;
                float peak = .62f + .38f * Fraction(ref state);
                float gust = .9f + .1f * Mathf.Sin(elapsed * .32f + Fraction(ref state) * 6.28f);
                result.strength = Ramp(edge / 12) * (storm ? .96f + .04f * Mathf.Sin(elapsed * .32f) :
                    peak * gust * (season == Season.Spring ? .68f : season == Season.Autumn ? .76f : 1));
            }
            if (result.weather == Weather.Storm)
            {
                uint bolt = Mix(unchecked(seed + (uint)window));
                long first = mode == Weather.Auto ? begin + 12000 + bolt % 5000 : 0;
                long slot = (now - first) / 20000;
                long strike = first + slot * 20000 + (slot == 0 ? 0 : Mix(unchecked(bolt + (uint)slot)) % 8001);
                if (mode != Weather.Auto || strike + 6000 < begin + duration * 1000) result.strike = strike;
            }
            return result;
        }
    }
}
