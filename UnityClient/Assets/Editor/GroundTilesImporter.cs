using System;
using System.IO;
using UnityEditor;
using UnityEditor.AssetImporters;
using UnityEngine;
using UnityEngine.Tilemaps;

namespace Beak.World.Editor
{
    // 32×32픽셀 바닥 조각을 하나의 타일 에셋으로 만든다.
    // 같은 그림을 쓰는 칸은 원본 파일에 기록된 대응표에 따라 타일을 공유한다.
    // 이미지 수정 후에도 기존 타일의 ID가 유지되어 다른 곳에 칠한 타일의 참조가 끊어지지 않는다.
    [ScriptedImporter(1, "beaktiles")]
    public sealed class GroundTilesImporter : ScriptedImporter
    {
        public override void OnImportAsset(AssetImportContext context)
        {
            var lines = File.ReadAllLines(context.assetPath);
            string path = lines[0].Trim();
            context.DependsOnArtifact(path);
            var texture = AssetDatabase.LoadAssetAtPath<Texture2D>(path);
            const int px = VillageMap.PixelsPerCell;
            if (!texture || texture.width % px != 0 || texture.height % px != 0)
                throw new InvalidDataException("Invalid 32px terrain source " + path);

            int width = texture.width / px, height = texture.height / px;
            var sources = new int[width * height];
            Array.Fill(sources, -1);
            for (int i = 1; i < lines.Length; i++)
            {
                if (lines[i].Length == 0 || lines[i][0] == '#') continue;
                var pair = lines[i].Split(' ', StringSplitOptions.RemoveEmptyEntries);
                int id = int.Parse(pair[0]), source = int.Parse(pair[1]);
                // 앞에서 만든 타일만 참조하게 제한해 순환 참조를 막고 한 번의 순회로 타일을 채운다.
                if (id < 0 || id >= sources.Length || source < 0 || source >= id || sources[id] != -1)
                    throw new InvalidDataException("Invalid tile alias on line " + (i + 1));
                sources[id] = source;
            }

            var tiles = new TileBase[sources.Length];
            // 왼쪽 위부터 매긴 원본 번호를 맨 아래 행부터 채우는 타일맵 배열의 인덱스로 바꾼다.
            int Index(int id) => (height - 1 - id / width) * width + id % width;
            for (int id = 0; id < sources.Length; id++)
            {
                if (sources[id] >= 0)
                {
                    tiles[Index(id)] = tiles[Index(sources[id])];
                    continue;
                }
                int x = id % width, y = id / width;
                var rect = new Rect(x * px, (height - 1 - y) * px, px, px);
                var sprite = Sprite.Create(texture, rect, Vector2.one * .5f, px, 0, SpriteMeshType.FullRect);
                string name = $"Ground_{x:D2}_{y:D2}";
                sprite.name = name;
                context.AddObjectToAsset("sprite_" + name, sprite);
                var tile = ScriptableObject.CreateInstance<Tile>();
                tile.name = name;
                tile.sprite = sprite;
                // 통행 여부는 별도 충돌 레이어에서 정하므로 바닥 타일에는 충돌 영역을 만들지 않는다.
                tile.colliderType = Tile.ColliderType.None;
                context.AddObjectToAsset("tile_" + name, tile);
                tiles[Index(id)] = tile;
            }

            string area = Path.GetFileName(Path.GetDirectoryName(context.assetPath));
            var root = new GameObject((area == "CliffVillage" ? "Cliff" : area) + " Ground", typeof(Grid));
            var layer = new GameObject("Terrain", typeof(Tilemap), typeof(TilemapRenderer));
            layer.transform.SetParent(root.transform, false);
            var terrain = layer.GetComponent<Tilemap>();
            terrain.SetTilesBlock(new BoundsInt(0, -height, 0, width, height, 1), tiles);
            terrain.CompressBounds();
            context.AddObjectToAsset("grid", root);
            context.SetMainObject(root);
        }
    }
}
