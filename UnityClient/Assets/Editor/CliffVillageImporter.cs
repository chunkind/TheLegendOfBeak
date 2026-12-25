using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEditor.AssetImporters;
using UnityEngine;
using UnityEngine.Rendering;
using UnityEngine.Tilemaps;

namespace Beak.World.Editor
{
    // 에디터에서 배치표와 이미지를 읽어 두 마을과 숲의 원본 프리팹을 만든다.
    // 실행 중에 배치표를 읽거나 에디터 API를 호출하지 않아도 되고, 텍스처의 CPU 복사본도 필요 없다.
    [ScriptedImporter(21, "beakmap", 10)]
    public sealed class CliffVillageImporter : ScriptedImporter
    {
        const string Data = "Assets/Resources/Data/Maps/";
        string directory;
        const int Ppu = VillageMap.PixelsPerCell;

        readonly Dictionary<string, Texture2D> textures = new();
        readonly Dictionary<string, Sprite> sprites = new();
        AssetImportContext context;
        VillageMap map;
        Tile blocked;
        SceneryShadows shadows;
        RectInt eastRoad;

        // 처음 열 때 두 임포터가 동시에 예약돼도 바닥 타일이 만들어진 다음 맵을 조립한다.
        const string NeutiAsset = "Assets/Maps/NeutiVillage.beakmap";
        static string[] GatherDependenciesFromSourceFile(string path)
        {
            if (Path.GetFileNameWithoutExtension(path) == "CliffHomes") return Array.Empty<string>();
            string ground = Path.ChangeExtension(path, null) + "/Ground.beaktiles";
            return Path.GetFileNameWithoutExtension(path) == "Forest"
                ? new[] { ground, NeutiAsset } : new[] { ground };
        }

        public override void OnImportAsset(AssetImportContext ctx)
        {
            context = ctx;
            textures.Clear();
            sprites.Clear();
            foreach (var row in Read(ctx.assetPath))
            {
                string path = "Assets/Art/" + row[1];
                ctx.DependsOnArtifact(path);
                Texture2D image = AssetDatabase.LoadAssetAtPath<Texture2D>(path);
                if (!image) throw new InvalidDataException("Missing map texture " + path);
                textures.Add(row[0], image);
            }

            string area = Path.GetFileNameWithoutExtension(ctx.assetPath);
            bool forest = area == "Forest";
            directory = area + "/";
            GameObject root = new GameObject(area);
            ctx.AddObjectToAsset("village", root);
            ctx.SetMainObject(root);
            textures.Add("ink", HouseView.Ink(ctx));
            blocked = CollisionTile();
            if (area == "CliffHomes")
            {
                directory = "CliffVillage/";
                foreach (var row in Read(Data + "Maps.txt").Where(r => r[0] == "map"))
                {
                    int id = Number(row[1]);
                    if (!VillageMap.IsCliffHome(id) && id != VillageMap.ArcheryGym) continue;
                    var floor = Child(root, string.Join(" ", row.Skip(2).Take(row.Length - 6)).Trim('"'));
                    floor.SetActive(false);
                    var roomMap = BuildMap(floor, id, "floor" + id);
                    roomMap.displayName = floor.name;
                    roomMap.passages = roomMap.portals.GetComponentsInChildren<VillagePortal>(true);
                    AddTransition(floor, roomMap);
                }
                return;
            }
            if (area == "NeutiVillage")
            {
                BuildNeutiVillage(root);
                return;
            }
            string outdoor = forest ? "Main02" : "Main01";
            shadows = new SceneryShadows(ctx, textures, Read(Data + directory + $"Placements/{outdoor}/shadow_bounds.txt"),
                Read("Assets/Maps/" + directory + "Shadows.txt"));
            if (forest)
            {
                var woods = BuildMap(root, VillageMap.Forest, null);
                AddTransition(root, woods);
                ctx.DependsOnArtifact(NeutiAsset);
                var town = AssetDatabase.LoadAssetAtPath<GameObject>(NeutiAsset);
                Require(town, "Missing village " + NeutiAsset);
                woods.westVillagePrefab = town;
                return;
            }
            var street = BuildMap(root, VillageMap.Street, null);

            // 옥상과 창문에서 내려다보는 거리의 위치가 일치하도록 두 층의 원점을 맞춘다.
            // 창문은 별도 가구이므로 배치표에서 창틀 위치를 읽어 실제 유리 부분을 찾는다.
            var window = Read(Data + directory + "Placements/HillVillage/hill_roofroom.txt").First();
            var frame = Cell(window, 2);
            var corner = Anchor(window) - Cell(window, 6);
            var glass = textures["room_depth"];
            Require(Cell(window, 4) == new Vector2Int(glass.width, glass.height), "Invalid window size");
            // 난간 너머는 옥상 배경을 투명하게 처리한다. 창문은 실내 배경과 창문 그림에서 같은 부분을 비운다.
            textures["roof"] = HouseView.Cutout(ctx, textures["roof"], textures["roof_depth"], Vector2Int.zero);
            textures["room"] = HouseView.Cutout(ctx, textures["room"], glass, corner);
            textures["hill_roofroom"] = HouseView.Cutout(ctx, textures["hill_roofroom"], glass, frame);
            var roof = Floor("Rooftop", VillageMap.Rooftop, "roof", HouseView.RoofOrigin);
            var room = Floor("RoofRoom", VillageMap.RoofRoom, "room", HouseView.WindowOrigin - corner);
            FrameRoom(room, corner, glass);
            const int margin = 32;
            var fade = Panel(root, "Transition", -margin, -margin, street.size.x + 2 * margin,
                street.size.y + 2 * margin, 31000);
            fade.enabled = false;
            // 출발지와 도착지가 같은 화면 가림막을 써야 맵을 바꾸는 순간에도 화면이 계속 가려진다.
            street.fade = roof.fade = room.fade = fade;
            Link(street, roof, room);

            VillageMap Floor(string name, int id, string texture, Vector2Int origin)
            {
                var floor = Child(root, name);
                floor.transform.localPosition = new Vector2(origin.x, -origin.y) / Ppu;
                floor.AddComponent<SortingGroup>().sortingOrder = 28000;
                floor.SetActive(false);
                return BuildMap(floor, id, texture);
            }
        }

        void BuildNeutiVillage(GameObject root)
        {
            // 거리와 실내는 같은 좌표를 사용하며 현재 있는 맵만 활성화한다.
            var areas = new Dictionary<int, VillageMap>();
            foreach (var row in Read(Data + "Maps.txt").Where(r => r[0] == "map"))
            {
                int id = Number(row[1]);
                if (id != VillageMap.NeutiVillage && !VillageMap.IsNeutiInterior(id)) continue;
                var floor = Child(root, $"Map {id:D2}");
                floor.SetActive(id == VillageMap.NeutiVillage);
                var area = BuildMap(floor, id, id == VillageMap.NeutiVillage ? null : "floor" + id);
                area.displayName = string.Join(" ", row.Skip(2).Take(row.Length - 6)).Trim('"');
                floor.name = area.displayName;
                area.passages = area.portals.GetComponentsInChildren<VillagePortal>(true);
                AddTransition(floor, area);
                areas.Add(id, area);
            }
            foreach (var area in areas.Values)
            foreach (var p in area.passages)
            {
                if (p.destinationMap == VillageMap.Forest) continue;
                var destination = areas[p.destinationMap];
                Require(!destination.IsBlocked(p.destinationCell), "Blocked arrival " + p.name);
                // 학교 현관은 도착 칸이 출구보다 두 칸 안쪽이고 문 양쪽의 폭도 다르다.
                // 도착 위치는 배치표를 따르고, 바라볼 방향은 가장 가까운 돌아오는 문에서 구한다.
                p.arrival = destination.passages.Where(other => other.destinationMap == area.mapId)
                    .OrderBy(other => (VillageMap.Cell(other.transform.localPosition) - p.destinationCell).sqrMagnitude)
                    .FirstOrDefault();
                Require(p.arrival, "Missing return portal " + p.name);
            }
        }

        void AddTransition(GameObject root, VillageMap area)
        {
            area.fade = Panel(root, "Transition", -32, -32, area.size.x + 64, area.size.y + 64, 31000);
            area.fade.enabled = false;
        }

        void OpenEastRoad(VillageMap town)
        {
            // 포털 네 칸과 바로 아래 한 줄까지 비워 남쪽 나뭇잎이 도착한 하리를 가리지 않게 한다.
            var lanes = town.portals.GetComponentsInChildren<VillagePortal>(true)
                .Where(p => p.destinationMap == VillageMap.Forest).ToArray();
            int top = lanes.Min(p => VillageMap.Cell(p.transform.localPosition).y);
            int last = lanes.Max(p => VillageMap.Cell(p.transform.localPosition).y);
            eastRoad = new RectInt(town.size.x - 3, top, 3, last - top + 2);

            // 다리와 징검다리가 있는 바닥을 유지하고, 출구의 그늘만 지운다.
            // 모바일에서 두 번째 3200픽셀 텍스처 전체를 올리지 않도록 필요한 부분만 저장한다.
            var source = textures["road"];
            var pixels = HouseView.Pixels(context, source);
            int w = eastRoad.width * Ppu, h = eastRoad.height * Ppu;
            var road = new Color32[w * h];
            int start = (source.height - eastRoad.yMax * Ppu) * source.width + eastRoad.xMin * Ppu;
            for (int y = 0; y < h; y++)
                Array.Copy(pixels, start + y * source.width, road, y * w, w);
            textures["road"] = HouseView.Store(context, "EastRoad", w, h, road);
            foreach (var cell in eastRoad.allPositionsWithin)
            {
                var local = cell - eastRoad.position;
                var tile = ScriptableObject.CreateInstance<Tile>();
                tile.name = $"EastRoad_{cell.x}_{cell.y}";
                tile.sprite = Slice("road", local.x * Ppu, local.y * Ppu, Ppu, Ppu);
                tile.colliderType = Tile.ColliderType.None;
                context.AddObjectToAsset(tile.name, tile);
                town.ground.SetTile(VillageMap.TileCell(cell), tile);
            }
        }

        VillageMap BuildMap(GameObject root, int id, string texture)
        {
            map = root.AddComponent<VillageMap>();
            map.mapId = id;
            var rows = Read(Data + "Maps.txt").SkipWhile(r => r[0] != "map" || Number(r[1]) != id).ToArray();
            Require(rows.Length > 0, "No map " + id);
            string collision = rows[0].Single(t => t.StartsWith("Tilemap_", StringComparison.Ordinal));
            BuildGrid(collision, texture);
            BuildPortals();
            var environment = Child(root, "Environment");

            var groups = new Dictionary<string, GameObject>();
            bool street = id == VillageMap.Street;
            bool forest = id == VillageMap.Forest;
            bool neuti = id == VillageMap.NeutiVillage;
            if (neuti) OpenEastRoad(map);
            foreach (string name in forest ? new[] { "Nature", "Props" } :
                street || neuti ? new[] { "Buildings", "Nature", "Walls", "Props", "Foreground" } :
                new[] { "Props" })
                groups.Add(name, Child(environment, name));
            bool interior = VillageMap.IsNeutiInterior(id) || VillageMap.IsCliffHome(id) || id == VillageMap.ArcheryGym;
            if (VillageMap.IsCliffHome(id) || id >= 12 && id <= 20)
            {
                map.sleepers = textures["sleepers"];
                map.hosts = textures["hosts"];
            }
            var residents = street || neuti || interior ? Child(root, "Residents") : null;
            // 남쪽 경계의 나무는 밑동이 맵 밖에 있어도 잎은 보인다. 정렬용 행만 늘린다.
            var order = new int[map.size.y + (neuti ? 4 : forest ? 1 : 0)];
            int layerCount = 0;
            var settings = rows.Skip(1).TakeWhile(r => r[0] != "map").ToArray();
            if (forest) BuildEncounters(root, Number(rows[0][5]), settings);
            foreach (var row in settings)
            {
                switch (row[0])
                {
                    case "layer":
                        Require(row[1] == "atlas", "Unsupported village layer " + row[1]);
                        string folder = neuti ? "Neuti95" : forest ? "Main02" : street ? "Main01" :
                            interior ? rows[0].Last() : row.Length > 3 ? row[3] : "HillVillage";
                        Place(folder, row[2], groups, order, residents);
                        layerCount++;
                        break;
                    case "merchant": Merchant(residents, Cell(row, 1)); break;
                    case "patrol": Patrol(residents, row); break;
                    case "resident" when interior: IndoorResident(residents, row); break;
                }
            }
            if (id == 8)
            {
                FixedResident(residents, 35, new Vector2Int(14, 3), Slice("owner", 0, 0, 32, 64, 48)).counterDepth = 2;
                FixedResident(residents, 9, new Vector2Int(4, 5), Slice("boy", 0, 0, 32, 64, 69)).portraitOverride =
                    Slice("people", 9 * 32, 0, 32, 64, 48);
            }
            Require(layerCount > 0, "Missing village layers in Maps.txt");
            return map;
        }

        void BuildEncounters(GameObject root, int count, string[][] settings)
        {
            var combat = root.AddComponent<ForestCombat>();
            combat.count = count;
            combat.safe = Zones("safe");
            combat.noSpawn = Zones("no_spawn");
            // 자동 분할된 PNG는 투명 여백이 없어 발이 흔들린다. 원본 64픽셀 프레임을 통째로 쓴다.
            combat.idle = Frames("idle", 8);
            combat.move = Frames("move", 4);
            combat.peck = Frames("peck", 8);
            combat.hurt = Frames("hurt", 4);
            combat.death = Frames("death", 8);
            combat.shadow = Slice("shadow", 0, 0, 32, 32, 14);
            combat.track = Slice("hp", 4, 2, 40, 5);
            combat.fill = Slice("hp", 5, 10, 38, 3);
            combat.hit = Effects("hit");
            // 위를 향해 공격할 때의 여섯 동작을 한 줄에 여섯 장씩 저장한다.
            combat.boxingHit = Enumerable.Range(0, 36)
                .Select(i => Slice("boxing_hit", i % 6 * 64, i / 6 * 64, 64, 64)).ToArray();
            combat.damage = Effects("damage");

            // 원본의 마지막 칸은 구역 안에 포함되지만 RectInt의 끝은 포함되지 않는다.
            RectInt[] Zones(string tag) => settings.Where(r => r[0] == tag)
                .Select(r => new RectInt(Cell(r, 1), Cell(r, 3) - Cell(r, 1) + Vector2Int.one)).ToArray();
            Sprite[] Frames(string sheet, int columns) => Enumerable.Range(0, 4 * columns)
                .Select(i => Slice(sheet, i % columns * 64, i / columns * 64, 64, 64, 48)).ToArray();
            Sprite[] Effects(string sheet) => Enumerable.Range(0, 6)
                .Select(i => Slice(sheet, i * 50, 0, 50, 47)).ToArray();
        }

        static void Require(bool condition, string reason)
        {
            if (!condition) throw new InvalidDataException(reason);
        }

        static int Number(string token) => int.Parse(token, CultureInfo.InvariantCulture);
        static Vector2Int Cell(string[] row, int start) =>
            new Vector2Int(Number(row[start]), Number(row[start + 1]));

        IEnumerable<string[]> Read(string path)
        {
            // 배치표가 바뀌면 Unity가 이 맵을 다시 가져오도록 원본 파일과의 의존 관계를 등록한다.
            if (path != context.assetPath) context.DependsOnSourceAsset(path);
            foreach (var line in File.ReadLines(path))
            {
                var parts = line.Split('#')[0].Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
                if (parts.Length > 0) yield return parts;
            }
        }

        static GameObject Child(GameObject parent, string name)
        {
            var obj = new GameObject(name);
            obj.transform.SetParent(parent.transform, false);
            return obj;
        }

        Sprite Slice(string sheet, int x, int y, int width, int height, int pivotY = -1)
        {
            // 이미지 영역이 같아도 기준점이 다르면 배치 위치가 달라지므로 별도 스프라이트로 구분한다.
            string key = $"{sheet}_{x}_{y}_{width}_{height}_{pivotY}";
            if (sprites.TryGetValue(key, out var cached)) return cached;
            var image = textures[sheet];
            Require(x >= 0 && y >= 0 && width > 0 && height > 0 && x + width <= image.width &&
                y + height <= image.height, "Atlas region outside imported texture " + key);
            // 원본은 왼쪽 위, Unity는 왼쪽 아래가 기준이므로 잘라낼 영역과 기준점의 세로 좌표를 함께 뒤집는다.
            var rect = new Rect(x, image.height - y - height, width, height);
            var pivot = new Vector2(.5f, pivotY < 0 ? .5f : 1f - (float)pivotY / height);
            var sprite = Sprite.Create(image, rect, pivot, Ppu, 0, SpriteMeshType.FullRect);
            sprite.name = key;
            context.AddObjectToAsset(key, sprite);
            sprites.Add(key, sprite);
            return sprite;
        }

        static SpriteRenderer Draw(GameObject parent, string name, Sprite sprite, Vector2 position, int order)
        {
            var renderer = Child(parent, name).AddComponent<SpriteRenderer>();
            renderer.transform.localPosition = position;
            renderer.sprite = sprite;
            renderer.sortingOrder = order;
            return renderer;
        }

        static string Group(string sheet, int x, int y)
        {
            switch (sheet)
            {
                case "gym_street" when y == 0:
                case "main01_stairs":
                case "main01_oldhouse":
                case "neuti95_buildings": return "Buildings";
                case "neuti95_nature": return "Nature";
                case "archery_fence" when y != 240: return "Walls";
                case "main01_garden":
                    if (y == 160) return "Foreground"; // 공중을 지나는 전선
                    if (y == 128 || x == 0) return "Walls";
                    break;
                case "neuti95_props":
                    if ((y == 256 && x == 128) || (y == 224 && (x == 96 || x >= 384))) return "Walls";
                    break;
            }
            return "Props";
        }

        static Vector2Int Anchor(string[] fields)
        {
            float x = float.Parse(fields[0], CultureInfo.InvariantCulture);
            return new Vector2Int((int)((x + .5f) * Ppu), Number(fields[1]) * Ppu + Ppu / 2);
        }

        void Place(string folder, string sheet, Dictionary<string, GameObject> groups, int[] order, GameObject residents)
        {
            string path = Data + directory + $"Placements/{folder}/{sheet}.txt";
            int index = 0;
            foreach (var fields in Read(path))
            {
                Require(fields.Length == 8, $"Invalid placement {path} line {index + 1}");
                int row = Number(fields[1]), x = Number(fields[2]), y = Number(fields[3]);
                int width = Number(fields[4]), height = Number(fields[5]);
                Vector2 pivot = Cell(fields, 6);
                Require((uint)row < order.Length, $"Invalid anchor row in {path} line {index + 1}");
                // 전선과 가장자리 나무가 밀리지 않도록 소수점 위치와 그림 바깥의 기준점도 그대로 반영한다.
                Vector2 anchor = Anchor(fields);
                var center = anchor - pivot + new Vector2(width, height) * .5f;
                center.y = -center.y;
                var parent = groups[Group(sheet, x, y)];
                string id = $"{sheet}_{index++:D3}";
                // 걷는 주민은 순찰표에서 생성한다. 배치표에는 평상에 앉은 할머니와 축구공만 남겨 그린다.
                if (sheet == "neuti95_people" && height == 64)
                {
                    if (index - 1 == 1)
                    {
                        var seat = Cell(fields, 0);
                        var pose = Slice("people", 32, 0, 32, 64, (int)pivot.y);
                        FixedResident(residents, 1, seat, pose);
                    }
                    continue;
                }
                if (map.mapId == VillageMap.NeutiVillage && sheet == "neuti95_nature" &&
                    height >= 5 * Ppu && row >= eastRoad.yMin && row < eastRoad.yMax &&
                    anchor.x >= eastRoad.xMin * Ppu) continue;
                bool gate = sheet == "neuti95_props" && x == 128 && y == 256 && width == 96 && height == 64;
                Sprite sprite = gate ? Slice("gate", 0, 0, 96, 64) : Slice(sheet, x, y, width, height);
                // 같은 행에서는 Maps.txt의 레이어 순서를 먼저 따르고, 같은 레이어 안에서는 배치표 순서를 따른다.
                int start = row * VillageMap.RowOrder;
                var placement = Draw(parent, id, sprite, center / Ppu, start + order[row]++);
                var prop = placement.gameObject.AddComponent<VillageScenery>();
                prop.anchorOffset = (int)pivot.y - height / 2;
                prop.orderInRow = order[row] - 1;
                if (map.mapId == VillageMap.RoofRoom && sheet == "hero_home_bed")
                    placement.gameObject.AddComponent<VillageBed>();
                if (map.mapId == VillageMap.RoofRoom && sheet == "hill_aquarium")
                {
                    placement.gameObject.AddComponent<VillageAquarium>().sheet = textures["tank"];
                }
                if (map.mapId == VillageMap.Street || map.mapId == VillageMap.Forest)
                    shadows.Attach(placement.gameObject, sheet, x, y, width, height);
                if (gate)
                {
                    var door = placement.gameObject.AddComponent<VillageGate>();
                    door.frames = new Sprite[7];
                    for (int i = 0; i < door.frames.Length; ++i)
                        door.frames[i] = Slice("gate", i * width, 0, width, height);
                }
                // 파란 지붕 집의 문은 건물과 따로 그리므로 건물 바로 다음 순서를 배정한다.
                if (sheet == "neuti95_buildings" && x == 0 && y == 416 && width == 224 && height == 192)
                    prop.door = Draw(placement.gameObject, "Blue house door", Slice("door", 0, 0, 64, 96, 96),
                        (new Vector2(anchor.x, -anchor.y) - center) / Ppu, start + order[row]++);
                prop.RefreshOrder();
                Require(order[row] <= VillageMap.RowOrder / 2, "Too many scenery sprites on row " + row);
            }
        }

        void BuildGrid(string file, string texture)
        {
            using var rows = Read(Data + directory + "Collision/" + file).GetEnumerator();
            int Dimension()
            {
                Require(rows.MoveNext(), "Incomplete collision header");
                return Number(rows.Current[0]);
            }
            int width = Dimension(), height = Dimension();
            map.size = new Vector2Int(width, height);
            var rect = new BoundsInt(0, -height, 0, width, height, 1);
            // 충돌표의 첫 행이 타일맵 맨 위에 오도록 배열에 저장할 때 행 순서를 뒤집는다.
            var blockers = new TileBase[width * height];
            for (int y = 0; y < height; y++)
            {
                Require(rows.MoveNext(), "Missing collision row " + y);
                var line = rows.Current[0];
                Require(line.Length == width && line.Trim('0', '1').Length == 0, "Bad collision row " + y);
                for (int x = 0; x < width; ++x)
                    if (line[x] == '1') blockers[(height - 1 - y) * width + x] = blocked;
            }
            Require(!rows.MoveNext(), "Unexpected collision data");

            bool outdoor = map.mapId == VillageMap.Street || map.mapId == VillageMap.Forest || map.mapId == VillageMap.NeutiVillage;
            var grid = Child(map.gameObject, "Grid");
            grid.AddComponent<Grid>();
            // 바닥을 다시 칠해도 통행 가능 여부가 달라지지 않도록 바닥과 충돌을 별도 타일맵으로 만든다.
            map.ground = Layer("Ground", outdoor ? -10 : -1);
            map.ground.SetTilesBlock(rect, GroundTiles(rect, texture));
            map.ground.CompressBounds();
            map.collision = Layer("Collision", 29700);
            map.collision.SetTilesBlock(rect, blockers);
            map.collision.CompressBounds();

            var walls = map.collision.gameObject;
            walls.AddComponent<VillageCollisionOverlay>();
            // 절벽 전체를 하나로 합쳐 삼각형으로 나누면 대각선 경계가 막힌 칸의 내부를 가로지를 수 있다.
            // 칸마다 사각형 충돌 영역을 유지해 원본 충돌표의 경계와 일치시킨다.
            walls.AddComponent<TilemapCollider2D>();

            Tilemap Layer(string name, int order)
            {
                var go = Child(grid, name);
                var tiles = go.AddComponent<Tilemap>();
                var renderer = go.AddComponent<TilemapRenderer>();
                renderer.mode = TilemapRenderer.Mode.Chunk;
                renderer.sortingOrder = order;
                return tiles;
            }
        }

        TileBase[] GroundTiles(BoundsInt rect, string texture)
        {
            if (texture == null)
            {
                string path = "Assets/Maps/" + directory + "Ground.beaktiles";
                context.DependsOnArtifact(path);
                var grid = AssetDatabase.LoadAssetAtPath<GameObject>(path);
                Require(grid, "Missing ground palette " + path);
                var source = grid.GetComponentInChildren<Tilemap>();
                Require(source.cellBounds == rect, "Terrain and collision dimensions differ");
                return source.GetTilesBlock(rect);
            }

            // 옥상과 옥탑방은 난간 너머와 창밖을 투명하게 처리한 뒤 타일로 나눈다.
            var image = textures[texture];
            int w = rect.size.x, h = rect.size.y;
            Require(image.width == w * Ppu && image.height == h * Ppu, "Check import size: " + texture);
            var tiles = new TileBase[w * h];
            for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                var tile = ScriptableObject.CreateInstance<Tile>();
                tile.name = $"{texture}_{x:D2}_{y:D2}";
                tile.sprite = Slice(texture, x * Ppu, y * Ppu, Ppu, Ppu);
                tile.colliderType = Tile.ColliderType.None;
                context.AddObjectToAsset(tile.name, tile);
                tiles[(h - 1 - y) * w + x] = tile;
            }
            return tiles;
        }

        Tile CollisionTile()
        {
            // 빨간 빗금은 타일 팔레트와 편집 중인 충돌 레이어에서만 보인다.
            var ink = new Texture2D(Ppu, Ppu, TextureFormat.RGBA32, false)
            {
                name = "BlockedCell", filterMode = FilterMode.Point, wrapMode = TextureWrapMode.Clamp
            };
            var pixels = new Color32[Ppu * Ppu];
            for (int y = 0; y < Ppu; ++y)
            for (int x = 0; x < Ppu; ++x)
            {
                bool edge = x == 0 || y == 0 || x == Ppu - 1 || y == Ppu - 1;
                bool hatch = (x + y) % 8 == 0;
                pixels[y * Ppu + x] = new Color32(221, 55, 47, (byte)(edge ? 208 : hatch ? 136 : 82));
            }
            ink.SetPixels32(pixels);
            ink.Apply(false, false);
            context.AddObjectToAsset("blocked_ink", ink);
            textures.Add("blocked", ink);
            var tile = ScriptableObject.CreateInstance<Tile>();
            tile.name = "Blocked";
            tile.sprite = Slice("blocked", 0, 0, Ppu, Ppu);
            // 빗금 사이의 투명한 부분까지 한 칸 전체를 충돌 영역으로 쓴다.
            tile.colliderType = Tile.ColliderType.Grid;
            context.AddObjectToAsset("blocked_tile", tile);
            return tile;
        }

        void BuildPortals()
        {
            var portals = map.portals = Child(map.gameObject, "Portals");
            foreach (var row in Read(Data + "Portals.txt"))
            {
                if (Number(row[0]) != map.mapId) continue;
                if (map.mapId == VillageMap.NeutiVillage && Number(row[4]) != VillageMap.Forest &&
                    !VillageMap.IsNeutiInterior(Number(row[4]))) continue;
                var from = Cell(row, 1);
                Require(!map.IsBlocked(from), "Portal on blocked tile " + from);
                int target = Number(row[4]);
                var portal = Child(portals, $"To {target:D2} at {from}").AddComponent<VillagePortal>();
                portal.transform.localPosition = VillageMap.Center(from);
                // 진입 방향은 Unity 좌표로 바꾼다. 도착 칸은 반대편 출입구를 찾을 때까지 원본 좌표로 둔다.
                portal.direction = row[3] switch
                {
                    "U" => Vector2Int.up, "D" => Vector2Int.down,
                    "L" => Vector2Int.left, "R" => Vector2Int.right,
                    _ => throw new InvalidDataException("Invalid portal direction")
                };
                portal.area = map;
                portal.destinationMap = target;
                portal.destinationCell = Cell(row, 5);
                portal.gameObject.AddComponent<BoxCollider2D>().isTrigger = true;
            }
        }

        SpriteRenderer Panel(GameObject root, string name, float x, float y, float w, float h, int order)
        {
            var panel = Draw(root, name, Slice("ink", 0, 0, 1, 1), new Vector2(x + w / 2, -y - h / 2), order);
            panel.transform.localScale = new Vector3(w * Ppu, h * Ppu, 1);
            return panel;
        }

        void FrameRoom(VillageMap room, Vector2Int corner, Texture2D glass)
        {
            // 세로로 긴 화면에서도 창문 밖으로만 거리가 보이도록 창의 위아래와 양옆을 가린다.
            var frame = Child(room.gameObject, "Interior backing");
            float left = corner.x / (float)Ppu, top = corner.y / (float)Ppu;
            float right = left + glass.width / (float)Ppu, height = glass.height / (float)Ppu;
            const int margin = 64;
            Panel(frame, "Above", -margin, top - margin, margin * 2, margin, -2);
            Panel(frame, "Below", -margin, top + height, margin * 2, margin, -2);
            Panel(frame, "Left", left - margin, top, margin, height, -2);
            Panel(frame, "Right", right, top, margin, height, -2);
        }

        void Link(params VillageMap[] areas)
        {
            // 아직 씬에 없는 맵으로 향하는 출입구는 이동 대상에서 제외한다.
            // 양쪽 맵 번호와 출발·도착 칸이 서로 맞아야 왕복할 수 있는 한 쌍의 출입구로 연결한다.
            var portals = areas.SelectMany(a => a.portals.GetComponentsInChildren<VillagePortal>(true)).ToArray();
            foreach (var area in areas)
            {
                area.passages = portals.Where(p => p.area == area && areas.Any(a => a.mapId == p.destinationMap)).ToArray();
                foreach (var p in area.passages)
                {
                    var opposite = portals.SingleOrDefault(other => other.area.mapId == p.destinationMap &&
                        other.destinationMap == area.mapId &&
                        VillageMap.Cell(other.transform.localPosition) == p.destinationCell &&
                        other.destinationCell == VillageMap.Cell(p.transform.localPosition));
                    Require(opposite, "Missing return portal at " + p.name);
                    p.arrival = opposite;
                    if (p.destinationMap == VillageMap.RoofRoom || area.mapId == VillageMap.RoofRoom)
                        AddDoor(p, area.mapId == VillageMap.RoofRoom);
                }
            }
        }

        void AddDoor(VillagePortal portal, bool inside)
        {
            int width = inside ? 128 : 64, height = inside ? 64 : 96;
            portal.frames = new Sprite[7];
            for (int i = 0; i < portal.frames.Length; ++i)
                portal.frames[i] = Slice(inside ? "inner_door" : "roof_door",
                    i * width, 0, width, height, inside ? 16 : 96);
            // 바깥쪽 문은 그림 아래 끝이 문턱에 닿도록 칸 중심에서 반 칸 올린다.
            var threshold = portal.transform.localPosition;
            if (!inside) threshold.y += .5f;
            portal.door = Draw(portal.area.gameObject, inside ? "Inside door" : "Blue rooftop door",
                portal.frames[0], threshold, 0);
        }

        void Merchant(GameObject residents, Vector2Int cell)
        {
            var pos = VillageMap.Center(cell);
            var idle = new Sprite[12];
            for (int i = 0; i < idle.Length; i++) idle[i] = Slice("shop", i * 32, 64, 32, 64, 48);
            var shop = Draw(residents, "Shopkeeper", idle[0], pos, VillageMap.ActorOrder(pos.y) + 1);
            var actor = shop.gameObject.AddComponent<VillageResident>();
            actor.stops = new[] { new VillageResident.Stop { cell = cell } };
            actor.stepMs = 200;
            actor.frames = idle;
            if (map.mapId == 7) actor.counterDepth = 2;
        }

        VillageResident FixedResident(GameObject residents, int id, Vector2Int cell, Sprite pose)
        {
            var pos = VillageMap.Center(cell);
            var body = Draw(residents, "Resident " + id, pose, pos, VillageMap.ActorOrder(pos.y) + 1);
            var actor = body.gameObject.AddComponent<VillageResident>();
            actor.residentId = id;
            actor.stops = new[] { new VillageResident.Stop { cell = cell } };
            actor.frames = new[] { pose };
            actor.seated = true;
            return actor;
        }

        void IndoorResident(GameObject residents, string[] row)
        {
            bool school = map.mapId == 5 || map.mapId == 6;
            string sheet = school ? "school" : "neighbors";
            int first = VillageMap.IsCliffHome(map.mapId) ? 46 : school ? 7 : 19;
            int id = Number(row[1]), column = Number(row[2]) - first;
            var start = Cell(row, 3);
            var end = Cell(row, 5);
            if (start == end)
            {
                FixedResident(residents, id, start, Slice(sheet, column * 32, 0, 32, 64, 48));
                return;
            }
            int pause = Number(row[8]);
            AddPatrol(residents, id, sheet, column, Number(row[7]), new[]
            {
                new VillageResident.Stop { cell = start, pauseMs = pause },
                new VillageResident.Stop { cell = end, pauseMs = pause }
            });
        }

        void Patrol(GameObject residents, string[] row)
        {
            // 절벽마을의 별도 시트는 원본 통합 번호 30번부터 시작한다.
            int firstColumn = map.mapId == VillageMap.Street ? 30 : 0;
            int id = Number(row[1]), column = Number(row[2]) - firstColumn, step = Number(row[3]);
            Require(row.Length >= 10 && (row.Length - 4) % 3 == 0 && step > 0, "Invalid patrol " + id);
            // 앞의 네 항목 뒤에 경유지마다 가로 칸, 세로 칸, 대기 시간(밀리초)이 차례로 들어 있다.
            var route = new VillageResident.Stop[(row.Length - 4) / 3];
            for (int i = 0; i < route.Length; i++)
            {
                route[i].cell = Cell(row, 4 + 3 * i);
                route[i].pauseMs = Number(row[6 + 3 * i]);
            }
            AddPatrol(residents, id, "people", column, step, route);
        }

        void AddPatrol(GameObject residents, int id, string sheet, int column, int step, VillageResident.Stop[] route)
        {
            // 마지막 경유지에서 첫 경유지로 돌아오는 구간까지 포함해 주민이 지나갈 모든 칸의 충돌을 확인한다.
            var previous = route[route.Length - 1].cell;
            foreach (var stop in route)
            {
                var delta = stop.cell - previous;
                Require(stop.pauseMs >= 0 && (delta.x == 0 ^ delta.y == 0), "Invalid patrol leg " + id);
                var direction = new Vector2Int(Math.Sign(delta.x), Math.Sign(delta.y));
                while (previous != stop.cell)
                {
                    previous += direction;
                    Require(!map.IsBlocked(previous), $"Resident {id} blocked at {previous}");
                }
            }

            var frames = new Sprite[12];
            for (int i = 0; i < frames.Length; i++) frames[i] = Slice(sheet, column * 32, i * 64, 32, 64, 48);
            var home = VillageMap.Center(route[0].cell);
            int order = VillageMap.ActorOrder(home.y);
            var body = Draw(residents, "Resident " + id, frames[0], home, order + 1);
            var actor = body.gameObject.AddComponent<VillageResident>();
            actor.residentId = id;
            actor.stepMs = step;
            actor.frames = frames;
            actor.stops = route;
            actor.shadow = Draw(body.gameObject, "Shadow", Slice("shadow", 0, 0, 32, 32, 14), Vector2.zero, order);
        }
    }
}
