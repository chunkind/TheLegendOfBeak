using System;
using System.IO;
using UnityEditor;
using UnityEditor.AssetImporters;
using UnityEngine;

namespace Beak.World.Editor
{
    // 옥상에서 보이는 풍경의 왼쪽 위는 원본 마을 맵 Main01의 (816, 568) 픽셀에 해당한다.
    // 창틀 안쪽의 (11, 11) 픽셀이 옥상 풍경의 (568, 38) 픽셀과 겹치도록 창문 원점을 구한다.
    static class HouseView
    {
        public static readonly Vector2Int RoofOrigin = new(816, 568);
        public static readonly Vector2Int WindowOrigin = RoofOrigin + new Vector2Int(568 - 11, 38 - 11);

        // PNG의 픽셀 데이터는 에디터에서 가져올 때만 읽는다.
        // 게임에서는 투명한 부분으로 실제 거리가 보이므로 카메라나 주민을 따로 복제할 필요가 없다.
        internal static Color32[] Pixels(AssetImportContext context, Texture2D source)
        {
            string path = AssetDatabase.GetAssetPath(source);
            context.DependsOnSourceAsset(path);
            var copy = new Texture2D(2, 2, TextureFormat.RGBA32, false);
            try
            {
                if (!copy.LoadImage(File.ReadAllBytes(path)) || copy.width != source.width || copy.height != source.height)
                    throw new InvalidDataException("The view requires an unscaled PNG: " + path);
                return copy.GetPixels32();
            }
            finally { UnityEngine.Object.DestroyImmediate(copy); }
        }

        // 깊이 마스크에서 흰색으로 표시된 집 구조물은 원본 그림을 남긴다.
        // 나머지는 투명하게 처리해 실제 거리에서 움직이는 주민과 주변 건물이 그대로 보이게 한다.
        public static Texture2D Cutout(AssetImportContext context, Texture2D source,
            Texture2D mask, Vector2Int topLeft)
        {
            var pixels = Pixels(context, source);
            var depth = Pixels(context, mask);
            // 마스크의 왼쪽 위 좌표를 픽셀 배열의 시작점인 왼쪽 아래 기준으로 바꾼다.
            int bottom = source.height - topLeft.y - mask.height;
            if (topLeft.x < 0 || topLeft.y < 0 || topLeft.x + mask.width > source.width || bottom < 0)
                throw new InvalidDataException("Invalid view bounds in " + source.name);
            for (int y = 0; y < mask.height; ++y)
                for (int x = 0; x < mask.width; ++x)
                    if (depth[y * mask.width + x].r != 255)
                        pixels[(bottom + y) * source.width + topLeft.x + x] = default;
            return Store(context, source.name + "_view", source.width, source.height, pixels);
        }

        public static Texture2D Ink(AssetImportContext context) =>
            Store(context, "TransitionInk", 1, 1, new[] { new Color32(38, 31, 41, 255) });

        internal static Texture2D Store(AssetImportContext context, string name, int width, int height, Color32[] colors)
        {
            var result = new Texture2D(width, height, TextureFormat.RGBA32, false)
            {
                name = name, filterMode = FilterMode.Point, wrapMode = TextureWrapMode.Clamp
            };
            result.SetPixels32(colors);
            // 완성한 텍스처는 더 이상 픽셀을 읽지 않으므로 GPU에 올린 뒤 CPU 복사본을 해제한다.
            result.Apply(false, true);
            context.AddObjectToAsset(name, result);
            return result;
        }
    }
}
