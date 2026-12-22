using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.AssetImporters;
using UnityEngine;

namespace Beak.World.Editor
{
    // 원본에서 그림자가 서로 겹치지 않는 부분을 모양별로 하나씩 뽑는다.
    // 추출한 그림자를 하나의 아틀라스에 모아 여러 건물과 소품 프리팹이 함께 쓴다.
    internal sealed class SceneryShadows
    {
        readonly Dictionary<(string, int, int), RectInt> footprints = new();
        readonly Dictionary<Vector2Int, Sprite> sprites = new();

        public SceneryShadows(AssetImportContext context, Dictionary<string, Texture2D> sources,
            IEnumerable<string[]> bounds, IEnumerable<string[]> samples)
        {
            foreach (var row in bounds)
            {
                int left = int.Parse(row[3]), top = int.Parse(row[4]);
                footprints.Add((row[0], int.Parse(row[1]), int.Parse(row[2])),
                    new RectInt(left, top, int.Parse(row[5]) - left, int.Parse(row[6]) - top));
            }

            const int side = 512;
            var pixels = new Color32[side * side];
            var atlas = new Texture2D(side, side, TextureFormat.RGBA32, false)
            {
                name = "SceneryShadows", filterMode = FilterMode.Point, wrapMode = TextureWrapMode.Clamp
            };
            int x = 0, y = 0, next = 0;
            bool linear = PlayerSettings.colorSpace == ColorSpace.Linear;
            foreach (var group in samples.GroupBy(r => r[0]))
            {
                Texture2D texture = sources[group.Key];
                var source = HouseView.Pixels(context, texture);
                // 높은 그림자부터 한 줄씩 채워 아틀라스에서 비는 공간을 줄인다.
                foreach (var row in group.OrderByDescending(r => int.Parse(r[4])))
                {
                    int left = int.Parse(row[1]), top = int.Parse(row[2]);
                    int width = int.Parse(row[3]), height = int.Parse(row[4]);
                    if (x + width > side) { x = 0; y = next; }
                    if (y + height > side || left < 0 || top < 0 ||
                        left + width > texture.width || top + height > texture.height)
                        throw new InvalidDataException("Invalid shadow region: " + string.Join(" ", row));
                    for (int j = 0; j < height; j++)
                    {
                        int offset = (texture.height - top - height + j) * texture.width + left;
                        for (int i = 0; i < width; ++i)
                        {
                            var color = source[offset + i];
                            pixels[(y + j) * side + x + i] = linear ? LinearBlend(color) : color;
                        }
                    }

                    var sprite = Sprite.Create(atlas, new Rect(x, y, width, height), Vector2.one * .5f,
                        VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
                    sprite.name = $"Shadow_{width}x{height}";
                    context.AddObjectToAsset(sprite.name, sprite);
                    sprites.Add(new Vector2Int(width, height), sprite);
                    x += width + 1;
                    next = Math.Max(next, y + height + 1);
                }
            }
            atlas.SetPixels32(pixels);
            atlas.Apply(false, true);
            context.AddObjectToAsset(atlas.name, atlas);
        }

        // 원본 그림자는 sRGB 공간에서 바닥과 합성한 색을 기준으로 한다.
        // Unity의 선형 색 공간에서도 같은 바닥 위에 비슷한 색이 나오도록 색상과 불투명도를 함께 보정한다.
        static Color32 LinearBlend(Color32 value) => value.a switch
        {
            80 => new Color32(69, 57, 68, 129),
            48 => new Color32(73, 59, 63, 82),
            55 => new Color32(70, 68, 75, 95),
            _ => value
        };

        public void Attach(GameObject owner, string sheet, int x, int y, int width, int height)
        {
            if (!footprints.TryGetValue((sheet, x, y), out var rect)) return;
            var shadow = new GameObject("Shadow", typeof(SpriteRenderer));
            shadow.transform.SetParent(owner.transform, false);
            // 그림 중심과 그림자 중심의 차이를 부모 기준 좌표로 바꿔 소품을 옮길 때 그림자도 따라가게 한다.
            shadow.transform.localPosition = new Vector2(rect.center.x - width * .5f,
                height * .5f - rect.center.y) / VillageMap.PixelsPerCell;
            var renderer = shadow.GetComponent<SpriteRenderer>();
            renderer.sprite = sprites[rect.size];
            // 그림자는 거리 바닥 위에, 건물과 주민 아래에 그린다.
            renderer.sortingOrder = -4;
        }
    }
}
