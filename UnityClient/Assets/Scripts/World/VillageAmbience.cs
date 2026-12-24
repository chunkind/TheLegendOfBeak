using System.Collections.Generic;
using UnityEngine;
using static UnityEngine.Object;

namespace Beak.World
{
    internal sealed class VillageAmbience
    {
        readonly VillageSoundscape soundscape = new();
        AudioSource rain, thunder;
        long played;
        VillageMap area;
        Sprite silhouette;
        readonly List<(SpriteRenderer body, Vector2 center, float radius)> schools = new();

        // 한 번 만든 잡음에 저역 필터와 감쇠를 적용해 빗소리와 천둥의 잔향을 분리한다.
        static AudioSource Create(GameObject parent, bool loop)
        {
            var source = parent.AddComponent<AudioSource>();
            source.playOnAwake = false;
            source.loop = loop;
            source.volume = 0;
            const int rate = 24000;
            var samples = new float[rate * (loop ? 5 : 4)];
            var random = new System.Random(loop ? 95 : 96);
            float low = 0, rumble = 0, drop = 0;
            for (int i = 0; i < samples.Length; i++)
            {
                float t = (float)i / rate;
                float n = (float)random.NextDouble()*2-1;
                low += (n-low) * .27f;
                rumble += (low-rumble) * .026f;
                if (n > .998f) drop = .55f;
                drop *= .988f;
                samples[i] = loop ? .55f*low + n*(.07f+drop) :
                    Mathf.Clamp((rumble*4 + low*.7f*Mathf.Exp(-12*t)) * Mathf.Min(1,t*100) *
                        Mathf.Exp(-1.1f*t) * (1.25f+.42f*Mathf.Cos(t*17)), -1, 1);
            }
            source.clip = AudioClip.Create(loop ? "Rain" : "Thunder", samples.Length, 1, rate, false);
            source.clip.SetData(samples, 0);
            return source;
        }

        internal void Draw(VillageCamera camera, VillageClimate sky)
        {
            var map = camera.map;
            bool outside = map.mapId is 1 or 2 or 3 or 37;
            bool wet = sky.weather is Weather.Rain or Weather.Storm;
            bool effects = VillageInventory.EffectsEnabled;
            soundscape.Update(camera.gameObject, sky, camera.Hour, outside, VillageInventory.MusicEnabled,
                effects, Mathf.Min(.1f, Time.unscaledDeltaTime));
            float gain = effects ? outside ? 1 : .32f : 0;
            if (wet && !rain)
            {
                rain = Create(camera.gameObject, true);
                thunder = Create(camera.gameObject, false);
                rain.Play();
            }
            if (rain)
            {
                float step = 3 * Time.unscaledDeltaTime;
                rain.volume = Mathf.MoveTowards(rain.volume, wet ? gain*sky.strength*.68f : 0, step);
                thunder.volume = Mathf.MoveTowards(thunder.volume, gain, step);
                uint seed = unchecked((uint)(sky.strike ^ (sky.strike >> 32))*2654435761u);
                long age = sky.time - sky.strike - 600 - (seed >> 8)%901;
                if (sky.weather == Weather.Storm && sky.strike > 0 && sky.strike != played && age >= 0 && age < 750)
                {
                    played = sky.strike;
                    thunder.pitch = .92f + (seed & 255)/255f*.16f;
                    if (gain > 0) thunder.Play();
                }
            }

            if (area != map && map.LocalPlayer && map.LocalPlayer.dialoguePrefab)
                Populate(map, map.LocalPlayer.dialoguePrefab.fishSheet);
            float time = (VillageClock.Now % 3600000) * .001f;
            int index = 0;
            foreach (var fish in schools)
            {
                var body = fish.body;
                body.enabled = sky.season != Season.Winter;
                if (!body.enabled) continue;
                float phase = time*(.35f+.06f*(index%5)) + index++*2.4f;
                float x = fish.center.x + Mathf.Sin(phase)*fish.radius;
                float y = fish.center.y + Mathf.Sin(phase*3)*.13f;
                body.flipX = Mathf.Cos(phase) < 0;
                body.transform.localPosition = new Vector3(Mathf.Round(x*32)/32, Mathf.Round(y*32)/32, 0);
            }
        }

        void Populate(VillageMap map, Texture2D sheet)
        {
            foreach (var fish in schools) if (fish.body) Destroy(fish.body.gameObject);
            schools.Clear();
            area = map;
            if (!sheet || map.mapId is not (1 or 2 or 3)) return;
            if (!silhouette) silhouette = Sprite.Create(sheet, new Rect(sheet.width/2, sheet.height*5/6,
                sheet.width/2, sheet.height/6), Vector2.one*.5f, sheet.width*.65f, 0, SpriteMeshType.FullRect);
            // 수면이 연속된 구간 안에서만 왕복해 강둑을 가로지르지 않는다.
            for (int y = 1; y < map.size.y; y += 3)
            {
                int start = 0;
                for (int x = 0; x <= map.size.x; x++)
                {
                    if (map.IsWater(new Vector2Int(x,y))) continue;
                    while (x-start >= 3)
                    {
                        int width = Mathf.Min(7, x-start);
                        var body = new GameObject("Water shadow").AddComponent<SpriteRenderer>();
                        body.transform.SetParent(map.transform, false);
                        body.sprite = silhouette;
                        body.sortingOrder = -8;
                        body.color = new Color(.38f,.58f,.62f,.49f);
                        body.transform.localScale = Vector3.one*(.65f+.1f*(schools.Count%4));
                        schools.Add((body, new Vector2(start+width*.5f, -y-.5f), (width-1)*.5f));
                        start += width;
                    }
                    start = x+1;
                }
            }
        }

        internal void Dispose()
        {
            foreach (var fish in schools) if (fish.body) Destroy(fish.body.gameObject);
            soundscape.Dispose();
            if (silhouette) Destroy(silhouette);
            if (rain) { Destroy(rain.clip); Destroy(rain); }
            if (thunder) { Destroy(thunder.clip); Destroy(thunder); }
        }
    }
}