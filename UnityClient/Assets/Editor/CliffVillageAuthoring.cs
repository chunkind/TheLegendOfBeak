using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.Tilemaps;
using UnityEngine;
using UnityEngine.Tilemaps;
using Object = UnityEngine.Object;

namespace Beak.World.Editor
{
    // 처음 가져온 절벽마을 원본을 씬에서 직접 편집할 수 있는 오브젝트로 변환한다.
    // 이미지를 다시 가져오거나 게임을 시작할 때는 변환을 반복하지 않아 직접 수정한 배치가 유지된다.
    public static class CliffVillageAuthoring
    {
        const string Catalog = "Assets/Maps/CliffVillage/Scenery.txt";
        const string Palettes = "Assets/Maps/CliffVillage/Palettes";
        const string Prefabs = "Assets/Resources/Prefabs/Maps/CliffVillage";
        const string Model = "Assets/Maps/CliffVillage.beakmap";

        [MenuItem("Tools/Cliff Village/Edit Ground", false, 1)]
        static void EditGround() => SelectLayer(false);

        [MenuItem("Tools/Cliff Village/Edit Collision", false, 2)]
        static void EditCollision() => SelectLayer(true);

        [MenuItem("Tools/Cliff Village/Edit Ground", true)]
        [MenuItem("Tools/Cliff Village/Edit Collision", true)]
        static bool CanEdit() => !EditorApplication.isPlayingOrWillChangePlaymode && Street();

        static VillageMap Street()
        {
            var scene = UnityEngine.SceneManagement.SceneManager.GetActiveScene();
            if (!scene.isLoaded) return null;
            foreach (var root in scene.GetRootGameObjects())
                if (root.TryGetComponent(out VillageMap map) && map.mapId == VillageMap.Street &&
                    map.ground && map.collision && !PrefabUtility.IsPartOfPrefabInstance(root)) return map;
            return null;
        }

        static void SelectLayer(bool collision)
        {
            var street = Street();
            if (!street) return;
            var target = (collision ? street.collision : street.ground).gameObject;
            string name = collision ? "Cliff Collision" : "Cliff Basics";
            var palette = AssetDatabase.LoadAssetAtPath<GameObject>($"{Palettes}/{name}.prefab");
            if (!palette) throw new FileNotFoundException("Missing Tile Palette " + name);
            // 도구 메뉴에서 고른 레이어와 타일 팔레트의 실제 그리기 대상을 일치시킨다.
            EditorApplication.ExecuteMenuItem("Window/2D/Tile Palette");
            Selection.activeGameObject = target;
            GridPaintingState.palette = palette;
            GridPaintingState.scenePaintTarget = target;
            street.collision.GetComponent<VillageCollisionOverlay>().Refresh();
            // 레이어를 바꿀 때 이전 타일이 잘못 칠해지지 않도록 임시 브러시를 비운다.
            if (GridPaintingState.gridBrush is GridBrush brush && !EditorUtility.IsPersistent(brush))
            {
                brush.Reset();
                if (collision) brush.SetTile(Vector3Int.zero,
                    palette.GetComponentInChildren<Tilemap>().GetTile(Vector3Int.zero));
            }
            SceneView.RepaintAll();
        }

        [MenuItem("Tools/Cliff Village/Make Selected Source Editable", true)]
        static bool CanConvert() => !EditorApplication.isPlaying && Selection.activeGameObject &&
            Selection.activeGameObject.scene.IsValid() &&
            PrefabUtility.GetPrefabAssetPathOfNearestInstanceRoot(Selection.activeGameObject) == Model;

        [MenuItem("Tools/Cliff Village/Make Selected Source Editable")]
        static void ConvertSelected() =>
            Convert(PrefabUtility.GetOutermostPrefabInstanceRoot(Selection.activeGameObject));

        public static void Convert(GameObject root)
        {
            if (PrefabUtility.GetPrefabAssetPathOfNearestInstanceRoot(root) != Model)
                throw new InvalidOperationException("Select a fresh CliffVillage.beakmap instance.");
            var names = File.ReadLines(Catalog).Where(l => l.Length > 0 && l[0] != '#')
                .Select(l => l.Split(' ')).ToDictionary(r => $"{r[0]}_{r[1]}_{r[2]}", r => r[3]);
            var maps = root.GetComponentsInChildren<VillageMap>(true);
            var props = root.GetComponentsInChildren<VillageScenery>(true);
            var paths = props.ToDictionary(p => p, p => PrefabPath(p, names));

            EnsureFolder(Palettes);
            foreach (string path in paths.Values.Distinct())
                EnsureFolder(path.Substring(0, path.LastIndexOf('/')));
            CreatePalettes(maps);
            MakePrefabs(paths);

            // 마을 전체를 묶은 원본 프리팹만 풀고, 건물과 소품은 각각의 프리팹에 연결한다.
            // 교체 전의 상대 위치와 같은 행 안에서의 그리기 순서를 유지한다.
            PrefabUtility.UnpackPrefabInstance(root, PrefabUnpackMode.Completely, InteractionMode.UserAction);
            var assets = paths.Values.Distinct().ToDictionary(p => p, AssetDatabase.LoadAssetAtPath<GameObject>);
            foreach (var prop in props)
            {
                var prefab = assets[paths[prop]];
                var obj = (GameObject)PrefabUtility.InstantiatePrefab(prefab, prop.transform.parent);
                obj.name = $"{prefab.name} ({prop.name})";
                obj.transform.localPosition = prop.transform.localPosition;
                obj.transform.SetSiblingIndex(prop.transform.GetSiblingIndex());
                var instance = obj.GetComponent<VillageScenery>();
                instance.anchorOffset = prop.anchorOffset;
                instance.orderInRow = prop.orderInRow;
                instance.RefreshOrder();
                // 씬을 다시 열어도 각 건물과 소품의 개별 배치가 남도록 프리팹 기본값과 다른 속성을 기록한다.
                PrefabUtility.RecordPrefabInstancePropertyModifications(obj);
                PrefabUtility.RecordPrefabInstancePropertyModifications(obj.transform);
                PrefabUtility.RecordPrefabInstancePropertyModifications(instance);
                PrefabUtility.RecordPrefabInstancePropertyModifications(obj.GetComponent<SpriteRenderer>());
                if (instance.door) PrefabUtility.RecordPrefabInstancePropertyModifications(instance.door);
                Undo.RegisterCreatedObjectUndo(obj, "Place village scenery");
                Undo.DestroyObjectImmediate(prop.gameObject);
            }
            UnityEditor.SceneManagement.EditorSceneManager.MarkSceneDirty(root.scene);
        }

        static void EnsureFolder(string folder)
        {
            if (AssetDatabase.IsValidFolder(folder)) return;
            int split = folder.LastIndexOf('/');
            string parent = folder.Substring(0, split);
            EnsureFolder(parent);
            AssetDatabase.CreateFolder(parent, folder.Substring(split + 1));
        }

        static string PrefabPath(VillageScenery prop, Dictionary<string, string> names)
        {
            var area = prop.GetComponentInParent<VillageMap>(true);
            string folder = area.mapId == VillageMap.Street ? prop.transform.parent.name : area.name;
            string sprite = prop.GetComponent<SpriteRenderer>().sprite.name;
            // 스프라이트 이름 끝에서 너비, 높이, 기준점을 빼고 시트 이름과 원본 좌표만 남긴다.
            // 마당 대문은 여닫는 동작에 별도 시트를 쓰므로 목록에서 찾을 때는 원래 소품의 좌표를 쓴다.
            string key = prop.GetComponent<VillageGate>() ? "neuti95_props_128_256" :
                string.Join("_", sprite.Split('_').SkipLast(3));
            if (!names.TryGetValue(key, out string name))
                throw new InvalidDataException("Missing prefab entry for " + key);
            return $"{Prefabs}/{folder}/{name}.prefab";
        }

        static void MakePrefabs(Dictionary<VillageScenery, string> paths)
        {
            AssetDatabase.StartAssetEditing();
            try
            {
                foreach (var group in paths.GroupBy(pair => pair.Value))
                {
                    // 이미 만든 프리팹은 편집한 내용이 보존되도록 건너뛴다.
                    if (File.Exists(group.Key)) continue;
                    // 같은 그림을 여러 위치에 썼다면 가장 자주 쓰인 정렬 기준점을 프리팹 기본값으로 삼는다.
                    var source = group.GroupBy(p => p.Key.anchorOffset).OrderByDescending(g => g.Count()).First().First().Key;
                    var copy = Object.Instantiate(source.gameObject);
                    try
                    {
                        copy.name = Path.GetFileNameWithoutExtension(group.Key);
                        copy.transform.localPosition = Vector3.zero;
                        var prop = copy.GetComponent<VillageScenery>();
                        prop.orderInRow = 0;
                        prop.RefreshOrder();
                        PrefabUtility.SaveAsPrefabAsset(copy, group.Key, out bool saved);
                        if (!saved) throw new IOException("Cannot create " + group.Key);
                    }
                    finally { Object.DestroyImmediate(copy); }
                }
            }
            finally { AssetDatabase.StopAssetEditing(); }
        }

        static void CreatePalettes(VillageMap[] maps)
        {
            var street = maps.Single(m => m.mapId == VillageMap.Street);
            Palette("Cliff Basics", target =>
            {
                // 팔레트 윗줄에는 자주 칠하는 풀밭, 흙길, 포장도로, 물을 둔다.
                // 계단과 담장, 밭은 가장자리가 자연스럽게 이어지도록 주변 타일까지 묶어서 가져온다.
                Patch(2, 11, 4, 4, 0, 0);
                Patch(7, 27, 4, 4, 5, 0);
                Patch(24, 44, 4, 4, 10, 0);
                Patch(6, 75, 4, 4, 15, 0);
                Patch(18, 19, 5, 5, 0, 5);
                Patch(27, 18, 6, 5, 6, 5);
                Patch(39, 69, 6, 5, 13, 5);
                Patch(4, 92, 6, 3, 0, 11);
                Patch(76, 89, 6, 5, 7, 11);
                Patch(19, 27, 3, 5, 14, 11);

                void Patch(int x, int y, int w, int h, int dx, int dy)
                {
                    // 원본 영역의 왼쪽 위에서 높이만큼 내려가 타일맵이 요구하는 왼쪽 아래 좌표를 구한다.
                    var cells = street.ground.GetTilesBlock(new BoundsInt(x, -y - h, 0, w, h, 1));
                    target.SetTilesBlock(new BoundsInt(dx, -dy - h, 0, w, h, 1), cells);
                }
            });
            Palette("Cliff Collision", target =>
            {
                var rect = street.collision.cellBounds;
                var tile = street.collision.GetTilesBlock(rect).First(t => t);
                target.SetTile(Vector3Int.zero, tile);
            });
            foreach (var area in maps)
            {
                string name = area == street ? "Cliff Ground" : "Cliff " + area.name;
                Palette(name, target =>
                {
                    var rect = area.ground.cellBounds;
                    target.SetTilesBlock(rect, area.ground.GetTilesBlock(rect));
                });
            }
        }

        static void Palette(string name, Action<Tilemap> paint)
        {
            string path = $"{Palettes}/{name}.prefab";
            // 사용자가 바꾼 타일 배열을 유지하기 위해 없는 팔레트만 새로 만든다.
            if (File.Exists(path)) return;
            GridPaletteUtility.CreateNewPalette(Palettes, name, GridLayout.CellLayout.Rectangle,
                GridPalette.CellSizing.Manual, new Vector3(1, 1, 0), GridLayout.CellSwizzle.XYZ);
            using var scope = new PrefabUtility.EditPrefabContentsScope(path);
            var tiles = scope.prefabContentsRoot.GetComponentInChildren<Tilemap>();
            tiles.name = name;
            paint(tiles);
            tiles.CompressBounds();
        }
    }
}
