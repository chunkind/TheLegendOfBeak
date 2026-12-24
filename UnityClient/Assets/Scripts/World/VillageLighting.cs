using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Tilemaps;

namespace Beak.World
{
    internal sealed partial class VillageLighting
    {
        // PC판의 하늘색을 곱셈과 덧셈 성분으로 나눠 새벽과 해 질 무렵을 보간한다.
        static readonly (float hour, Vector3 scale, Vector3 lift)[] Sky =
        {
            (5, new(.42f,.52f,.74f), new(4,8,23)),
            (6, new(.82f,.74f,.83f), new(15,11,21)),
            (7, Vector3.one, Vector3.zero),
            (17, Vector3.one, Vector3.zero),
            (18.5f, new(1.02f,.75f,.63f), new(13,6,12)),
            (19.4f, new(.68f,.57f,.72f), new(15,6,24)),
            (20, new(.42f,.52f,.74f), new(4,8,23))
        };

        readonly VillageLightAssets assets = Resources.Load<VillageLightAssets>("Data/VillageLighting");
        internal Texture2D Umbrellas => assets.umbrellas;
        readonly Dictionary<string, Material> windows = new();
        readonly HashSet<VillageMap> bound = new();
        readonly Material outdoor, indoor;
        readonly MaterialPropertyBlock props = new();
        VillageMap current;
        readonly VillageMap street;
        SpriteRenderer sky;
        Texture2D house, stairs;
        float houseDelay;
        readonly List<(SpriteRenderer part, Sprite sprite)> facade = new();
        internal bool HasSky => sky;
        SpriteRenderer shade;
        readonly List<(SpriteRenderer light, float delay, float strength)> halos = new();
        readonly Dictionary<string, List<Vector3Int>> bulbs = new();
        Sprite glow;
        float previousLamps = -1;
        int tick = -1;

        public VillageLighting(VillageMap initialMap)
        {
            // 저장 위치 복원으로 첫 프레임부터 옥상이나 옥탑방을 따라가도 배경 지도를 기억한다.
            if (initialMap && initialMap.mapId == VillageMap.Street) street = initialMap;
            outdoor = new Material(assets.shader);
            indoor = new Material(assets.shader);
            ground = new Material(assets.shader);
            ground.EnableKeyword("_SEASON_FLOOR");
            foreach (var sheet in assets.seasons) sheets.Add(sheet.name, sheet);
            foreach (var mask in assets.lamps)
            {
                var mat = new Material(assets.shader);
                mat.EnableKeyword("_LIT_WINDOWS");
                mat.SetTexture("_LightMask", mask);
                windows.Add(mask.name.Replace("_lights", ""), mat);
                if (mask.name == "hill_rooftop_base_a_lights")
                {
                    mat.EnableKeyword("_SEASON_ROOF");
                    mat.SetTexture("_Roof", sheets["roof"]);
                }
                var points = new List<Vector3Int>();
                var data = Resources.Load<TextAsset>("Data/Maps/CliffVillage/Lighting/" + mask.name);
                foreach (var row in data.text.Split('\n'))
                {
                    var fields = row.Trim().Split(' ');
                    if (fields.Length == 3)
                        points.Add(new Vector3Int(int.Parse(fields[0]), int.Parse(fields[1]), int.Parse(fields[2])));
                }
                bulbs.Add(mask.name.Replace("_lights", ""), points);
            }
        }

        readonly List<Texture2D> waterMasks = new();

        void Bind(VillageMap map)
        {
            current = map;
            bool outside = map.mapId is VillageMap.Street or VillageMap.Forest or VillageMap.NeutiVillage or VillageMap.Rooftop;
            var surface = outside ? outdoor : indoor;
            if (map.LocalPlayer)
                foreach (var part in map.LocalPlayer.GetComponentsInChildren<SpriteRenderer>(true))
                    part.sharedMaterial = surface;
            if (!bound.Add(map)) return;
            if (map.mapId == VillageMap.Rooftop) ExtendFacade(map);
            // 창밖 거리는 실내와 겹쳐 보이므로 각 지도의 직속 사물에만 같은 조명을 적용한다.
            foreach (var r in map.GetComponentsInChildren<Renderer>(true))
            {
                if (!(r is SpriteRenderer || r is TilemapRenderer) || r == map.fade ||
                    r.GetComponentInParent<VillageMap>(true) != map || r.gameObject == map.collision.gameObject) continue;
                r.sharedMaterial = surface;
                if (outside && map.mapId != VillageMap.Rooftop && r.gameObject == map.ground.gameObject)
                {
                    r.sharedMaterial = ground;
                    var mask = map.CreateWaterMask();
                    if (mask)
                    {
                        waterMasks.Add(mask);
                        var origin = map.transform.position;
                        var block = new MaterialPropertyBlock();
                        r.GetPropertyBlock(block);
                        block.SetTexture("_WaterMask", mask);
                        block.SetVector("_WaterGrid", new Vector4(origin.x, origin.y, 1f / map.size.x, -1f / map.size.y));
                        r.SetPropertyBlock(block);
                    }
                }
                if (!outside) continue;
                var sprite = (r as SpriteRenderer)?.sprite;
                string key = sprite ? sprite.texture.name : "";
                if (key == "old_house")
                {
                    house = sprite.texture;
                    key = "main01_oldhouse";
                }
                if (key == "old_stairs") stairs = sprite.texture;
                if (sprite && r is SpriteRenderer item) Track(item, sprite, key, map.mapId);
                if (map.mapId == VillageMap.Rooftop && r.gameObject == map.ground.gameObject)
                    key = "hill_rooftop_base_a";
                if (!windows.TryGetValue(key, out var mat)) continue;
                if (key == "neuti95_props" && (sprite.rect.height != 160 || sprite.rect.width != 32 ||
                    sprite.rect.x != 0 || sprite.rect.yMax != sprite.texture.height)) continue;
                r.sharedMaterial = mat;
                // 위치를 기준으로 점등 순서를 고정해서 다시 들어와도 같은 집이 켜져 있게 한다.
                var building = r.GetComponentInParent<VillageScenery>();
                var anchor = building ? building.transform : r.transform;
                var cell = VillageMap.Cell(map.transform.InverseTransformPoint(anchor.position));
                float delay = (Mathf.Abs(cell.x) * 37 + Mathf.Abs(cell.y) * 71) % 155 / 255f;
                // 거리에서 본 창문과 옥상 아래 같은 창문은 동시에 켜져야 한다.
                if (key == "main01_oldhouse")
                {
                    if (map.mapId == VillageMap.Street) houseDelay = delay;
                    else if (map.mapId == VillageMap.Rooftop) delay = houseDelay;
                }
                r.GetPropertyBlock(props);
                props.SetFloat("_Seed", delay);
                r.SetPropertyBlock(props);
                AddLights(r, sprite, key, delay);
            }
            if (map.mapId == VillageMap.Street) ExtendSky(map);
            if (map.mapId == VillageMap.RoofRoom)
            {
                shade = new GameObject("Window shade").AddComponent<SpriteRenderer>();
                shade.transform.SetParent(map.transform, false);
                shade.sprite = Sprite.Create(assets.shade, new Rect(0, 0, assets.shade.width, assets.shade.height),
                    Vector2.up, VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
                shade.sharedMaterial = indoor;
                shade.sortingOrder = map.ground.GetComponent<TilemapRenderer>().sortingOrder + 1;
            }
            tick = -1;
            previousLamps = -1;
        }

        void ExtendFacade(VillageMap map)
        {
            // 옥상 전용 바닥은 창문 중간에서 끝난다. 거리의 라디오집에서 같은 층을 잘라 난간 아래에 맞춘다.
            if (!house || !stairs) return;
            var floor = map.ground.GetComponent<TilemapRenderer>();
            void Strip(Texture2D source, Rect rect, int x, int y, int scale)
            {
                var part = new GameObject("Roof facade").AddComponent<SpriteRenderer>();
                part.transform.SetParent(map.transform, false);
                part.transform.localPosition = new Vector3(x, -y, 0) / VillageMap.PixelsPerCell;
                part.transform.localScale = new Vector3(scale, scale, 1);
                part.sortingLayerID = floor.sortingLayerID;
                part.sortingOrder = floor.sortingOrder + 1;
                part.sprite = Sprite.Create(source, rect, Vector2.up, VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
                facade.Add((part, part.sprite));
            }
            Strip(house, new Rect(12, 88, 202, 81), 100, 544, 3);
            Strip(stairs, new Rect(0, 4, 64, 176), 698, 608, 1);
        }

        void ExtendSky(VillageMap map)
        {
            // 지평선 그림을 늘리지 않고 맨 위 하늘색만 연장한다. 타일과 충돌 범위는 유지한다.
            var tile = map.ground.GetSprite(VillageMap.TileCell(new Vector2Int(51, 0)));
            if (!tile) return;
            var rect = tile.textureRect;
            sky = new GameObject("Lookout sky").AddComponent<SpriteRenderer>();
            sky.transform.SetParent(map.transform, false);
            sky.transform.localScale = new Vector3(map.size.x, VillageCamera.LookoutLift, 1);
            sky.sprite = Sprite.Create(tile.texture, new Rect(rect.xMin, rect.yMax - 1, 1, 1),
                Vector2.zero, 1, 0, SpriteMeshType.FullRect);
            sky.sharedMaterial = outdoor;
            var floor = map.ground.GetComponent<TilemapRenderer>();
            sky.sortingLayerID = floor.sortingLayerID;
            sky.sortingOrder = floor.sortingOrder - 1;
        }

        void AddLights(Renderer r, Sprite sprite, string key, float delay)
        {
            // 조명 좌표는 시트 왼쪽 위 기준이다. 현재 스프라이트에 해당하는 빛만 잘라 붙인다.
            var rect = sprite ? sprite.rect : new Rect(0, 0, current.size.x * VillageMap.PixelsPerCell, current.size.y * VillageMap.PixelsPerCell);
            if (sprite) rect.y = sprite.texture.height - rect.yMax;
            var pivot = sprite ? new Vector2(sprite.pivot.x, rect.height - sprite.pivot.y) : Vector2.zero;
            foreach (var point in bulbs[key])
            {
                var pixel = new Vector2(point.x, point.y);
                if (!rect.Contains(pixel)) continue;
                var offset = pixel - rect.position - pivot;
                AddGlow(r, offset, point.z, delay, false);
                if (key == "neuti95_props") AddGlow(r, offset + Vector2.up * 111, 66, delay, true);
            }
        }

        void AddGlow(Renderer source, Vector2 pixel, float radius, float delay, bool pool)
        {
            if (!glow)
            {
                const int size = 64;
                var tex = new Texture2D(size, size, TextureFormat.RGBA32, false) { wrapMode = TextureWrapMode.Clamp };
                for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++)
                {
                    float a = Mathf.Clamp01(1 - new Vector2(x - 31.5f, y - 31.5f).magnitude / 32);
                    tex.SetPixel(x, y, new Color(1, 1, 1, a * a));
                }
                tex.Apply(false, true);
                glow = Sprite.Create(tex, new Rect(0, 0, size, size), Vector2.one * .5f,
                    VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
            }
            var light = new GameObject(pool ? "Street light" : "Glow").AddComponent<SpriteRenderer>();
            light.transform.SetParent(source.transform, false);
            light.transform.localPosition = new Vector3(pixel.x, -pixel.y) / VillageMap.PixelsPerCell;
            light.transform.localScale = new Vector3(1, pool ? .42f : 1, 1) * (radius * 2 / glow.rect.width);
            light.sprite = glow;
            light.sortingLayerID = source.sortingLayerID;
            light.sortingOrder = pool ? -2 : source.sortingOrder + 1;
            halos.Add((light, delay, pool ? .29f : .19f));
        }

        static float Ramp(float a, float b, float hour) =>
            Mathf.SmoothStep(0, 1, Mathf.InverseLerp(a, b, hour));

        static void Set(Material mat, Vector3 scale, Vector3 lift, float lamps)
        {
            mat.SetVector("_Multiply", scale);
            mat.SetVector("_Lift", lift / 255f);
            mat.SetFloat("_Lamps", lamps);
        }

        public void Apply(VillageMap map, float hour, VillageClimate climate)
        {
            if (map != current)
            {
                // 먼저 배경을 등록한 뒤 현재 층의 인물과 조명을 연결한다.
                if (map.mapId is VillageMap.Rooftop or VillageMap.RoofRoom && street && !bound.Contains(street))
                    Bind(street);
                Bind(map);
            }
            if (lastSeason != climate.season || changed) ChangeSeason(climate.season);
            long age = climate.time - climate.strike;
            float flash = climate.strike > 0 && age >= 0 && age < 580 ?
                Ramp(0, 58, age) * (1 - Ramp(58, 580, age)) : 0;
            int next = Mathf.FloorToInt(hour * 300) * 256 + Mathf.RoundToInt(climate.clouds * 100) +
                (climate.weather == Weather.Storm ? 128 : 0);
            next = next * 64 + Mathf.RoundToInt(flash * 60);
            // 시각이 고정된 미리보기에서도 계절이나 강수 상태가 바뀌면 윤슬을 즉시 갱신한다.
            bool sunny = climate.season == Season.Summer && climate.weather == Weather.Clear;
            next = next * 2 + (sunny ? 1 : 0);
            if (next == tick) return;
            tick = next;
            int i = 1;
            while (i < Sky.Length - 1 && hour > Sky[i].hour) i++;
            var a = Sky[i - 1];
            var b = Sky[i];
            float t = Ramp(a.hour, b.hour, hour);
            var scale = Vector3.Lerp(a.scale, b.scale, t);
            var lift = Vector3.Lerp(a.lift, b.lift, t);
            float lamps = 1 - Ramp(5.4f, 6.4f, hour) + Ramp(18, 19, hour);
            if (lamps != previousLamps)
            {
                previousLamps = lamps;
                foreach (var (light, delay, strength) in halos)
                {
                    float alpha = Mathf.Clamp01((lamps - delay) * 3) * strength;
                    light.enabled = alpha > 0;
                    light.color = new Color(1, .79f, .39f, alpha);
                }
            }
            float dark = 1 - Ramp(5, 7, hour) + Ramp(17, 19.5f, hour);
            ground.SetFloat("_WaterSun", sunny ? (1 - dark) * (1 - climate.clouds) : 0);
            float dim = climate.clouds * (1 - .56f * dark) * (climate.weather == Weather.Storm ? 1.44f : 1);
            // 번개는 실외 조명에만 더해 옥탑방 안과 조작부의 밝기를 유지한다.
            var tint = Vector3.one - new Vector3(.33f,.24f,.12f) * dim;
            scale = Vector3.Scale(scale, tint) * (1 - .24f * flash);
            lift = Vector3.Lerp(Vector3.Scale(lift, tint) + new Vector3(9,12,18) * dim,
                new Vector3(239,244,255), .24f * flash);
            Set(ground, scale, lift, lamps);
            Set(outdoor, scale, lift, lamps);
            foreach (var mat in windows.Values) Set(mat, scale, lift, lamps);
            Set(indoor, Vector3.one - new Vector3(.08f,.15f,.21f) * dark, new Vector3(3,2,6) * dark, 0);
            if (shade) shade.color = new Color(1, 1, 1, Mathf.Max(dark, climate.clouds));
        }

        public void Dispose()
        {
            if (sky)
            {
                Object.Destroy(sky.sprite);
                Object.Destroy(sky.gameObject);
            }
            foreach (var (part, sprite) in facade)
            {
                Object.Destroy(sprite);
                if (part) Object.Destroy(part.gameObject);
            }
            Object.Destroy(outdoor);
            Object.Destroy(ground);
            foreach (var mask in waterMasks) Object.Destroy(mask);
            foreach (var sprite in variants.Values) Object.Destroy(sprite);
            Object.Destroy(indoor);
            foreach (var mat in windows.Values) Object.Destroy(mat);
            foreach (var halo in halos)
                if (halo.light) Object.Destroy(halo.light.gameObject);
            if (glow)
            {
                Object.Destroy(glow.texture);
                Object.Destroy(glow);
            }
            if (shade)
            {
                Object.Destroy(shade.sprite);
                Object.Destroy(shade.gameObject);
            }
        }
    }
}
