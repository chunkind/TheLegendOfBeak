using System.Collections.Generic;
using UnityEngine;

namespace Beak.World
{
    internal sealed partial class VillageLighting
    {
        readonly Material ground;
        readonly Dictionary<string,Texture2D> sheets = new();
        readonly Dictionary<(Sprite, Season, int), Sprite> variants = new();
        readonly List<(SpriteRenderer renderer, Sprite original, string kind, uint seed, bool town)> scenery = new();
        Season lastSeason = Season.Summer;
        bool changed;

        void Track(SpriteRenderer item, Sprite sprite, string key, int mapId)
        {
            string kind = key switch
            {
                "neuti95_nature" => "woodland", "northforest_objects" => "forest",
                "neuti95_buildings" => "buildings", "neuti95_props" => "props",
                "main01_garden" => "garden", "main01_oldhouse" => "oldhouse",
                "hill_rooftop" => "roof_props", _ => null
            };
            if (kind == null || item.GetComponent<VillageGate>()) return;
            var pos = Vector2Int.RoundToInt((Vector2)item.transform.localPosition * VillageMap.PixelsPerCell);
            uint seed = VillageClimate.Mix(unchecked((uint)(pos.x * 193 - pos.y * 17)));
            scenery.Add((item, sprite, kind, seed, mapId == VillageMap.NeutiVillage));
            changed = true;
        }

        static int SeasonBank(Season season) =>
            season switch { Season.Spring => 0, Season.Autumn => 1, Season.Winter => 2, _ => -1 };

        // 여름은 원본을 쓰며, 나머지 계절은 한 주민당 네 방향과 세 걸음으로 구성된다.
        internal Sprite Outfit(Sprite original, int column, int pose, Season season)
        {
            int bank = SeasonBank(season);
            return bank < 0 ? original : SliceVariant(original, "town_outfits", season,
                column * 32, (bank * 12 + pose) * 64);
        }

        void ChangeSeason(Season season)
        {
            lastSeason = season;
            changed = false;
            int bank = SeasonBank(season);
            ground.SetFloat("_Bank", bank);
            windows["hill_rooftop_base_a"].SetFloat("_Bank", bank);
            foreach (var (renderer, original, kind, seed, town) in scenery)
            {
                if (!renderer) continue;
                // 계절이 여러 번 바뀌어도 항상 여름 원본에서 시작해 기준점과 문 위치를 보존한다.
                renderer.sprite = bank < 0 ? original : Variant(original, kind, season, bank, seed, town);
            }
        }

        Sprite Variant(Sprite src, string kind, Season season, int bank, uint seed, bool town)
        {
            var rect = src.rect;
            int x = (int)rect.x, y = src.texture.height - (int)rect.yMax;
            bool winter = season == Season.Winter;
            if (kind == "forest")
            {
                // 숲과 마을의 같은 수종은 원본 시트에서 위치만 다르다.
                var tree = (x, y) switch
                {
                    (576,0) => (608,0), (736,0) => (0,384), (576,160) => (128,384),
                    (0,0) => (192,0), (416,256) => (288,384), (672,256) => (352,384),
                    (736,256) => (416,384), _ => (-1,-1)
                };
                if (tree.Item1 >= 0) { (x,y) = tree; kind = "woodland"; }
            }
            if (kind == "woodland")
            {
                if (y == 384 && (x == 480 || x == 544)) return src;
                if (winter && town && x == 352 && y == 384 && seed % 11 == 6)
                    (x,y) = (608,320);
                else if (seed % 10 < (bank == 0 ? 4 : 5))
                {
                    if (x == 608 && y == 0) (x,y) = (480,384);
                    else if (x == 0 && y == 384) x = 640;
                }
                y += bank * 544;
            }
            else if (kind == "buildings" && x == 576 && y == 160 && rect.width == 160)
            {
                kind = "yard";
                (x,y) = (0, bank * 128);
            }
            else if (!winter) return src;

            return SliceVariant(src, kind, season, x, y);
        }

        Sprite SliceVariant(Sprite src, string kind, Season season, int x, int y)
        {
            var key = (src, season, y * 2048 + x);
            if (variants.TryGetValue(key, out var cached)) return cached;
            var rect = src.rect;
            var sheet = sheets[kind];
            var region = new Rect(x, sheet.height - y - rect.height, rect.width, rect.height);
            if (region.y < 0 || region.xMax > sheet.width) return src;
            var sprite = Sprite.Create(sheet, region, src.pivot / rect.size, src.pixelsPerUnit, 0, SpriteMeshType.FullRect);
            variants.Add(key, sprite);
            return sprite;
        }
    }
}
