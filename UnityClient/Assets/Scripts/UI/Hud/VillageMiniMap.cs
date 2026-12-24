using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    // 지형은 맵과 결빙 상태가 바뀔 때만 다시 만들고 움직이는 표식은 한 메시로 그린다.
    [RequireComponent(typeof(CanvasRenderer))]
    public sealed class VillageMiniMap : MaskableGraphic
    {
        static readonly Color32 Ink = new(38, 31, 41, 255);
        static readonly Color32 Gold = new(255, 220, 65, 255);
        static readonly Color32 Mint = new(97, 233, 190, 255);
        static readonly Color32 Blue = new(103, 181, 255, 255);
        static readonly Color32 Red = new(255, 103, 83, 255);
        RectTransform frame;
        RawImage terrain;
        Text title, legend;
        Texture2D tiles;
        VillageMap area;
        VillagePlayer hero;
        VillageResident[] people;
        ForestCombat forest;
        bool frozen;
        double nextRefresh;
        Vector2Int lastCell;
        public bool Expanded { get; private set; }
        internal bool Visible { get; set; } = true;

        internal static VillageMiniMap Create(Transform parent, Texture2D border, Font font)
        {
            var panel = new GameObject("MiniMap", typeof(RectTransform)).AddComponent<RawImage>();
            panel.transform.SetParent(parent, false);
            panel.texture = border;
            panel.raycastTarget = false;
            var floor = new GameObject("Terrain", typeof(RectTransform)).AddComponent<RawImage>();
            floor.transform.SetParent(panel.transform, false);
            floor.raycastTarget = false;
            var map = new GameObject("Markers", typeof(RectTransform)).AddComponent<VillageMiniMap>();
            map.transform.SetParent(floor.transform, false);
            map.rectTransform.anchorMin = Vector2.zero;
            map.rectTransform.anchorMax = Vector2.one;
            map.rectTransform.sizeDelta = Vector2.zero;
            map.raycastTarget = false;
            map.frame = panel.rectTransform;
            map.terrain = floor;
            map.title = Caption("Area", true);
            map.legend = Caption("Legend", false);
            map.Hide();
            return map;

            Text Caption(string label, bool top)
            {
                var strip = new GameObject(label, typeof(RectTransform)).AddComponent<Image>();
                strip.transform.SetParent(panel.transform, false);
                strip.raycastTarget = false;
                strip.color = Ink;
                var rect = strip.rectTransform;
                rect.anchorMin = new Vector2(0, top ? 1 : 0);
                rect.anchorMax = new Vector2(1, top ? 1 : 0);
                rect.pivot = new Vector2(.5f, top ? 0 : 1);
                rect.sizeDelta = new Vector2(0, 30);
                var text = new GameObject("Text", typeof(RectTransform)).AddComponent<Text>();
                text.transform.SetParent(rect, false);
                text.rectTransform.anchorMin = Vector2.zero;
                text.rectTransform.anchorMax = Vector2.one;
                text.rectTransform.sizeDelta = Vector2.zero;
                text.raycastTarget = false;
                text.font = font;
                text.fontSize = top ? 16 : 14;
                text.resizeTextForBestFit = true;
                text.resizeTextMinSize = 9;
                text.resizeTextMaxSize = text.fontSize;
                text.alignment = TextAnchor.MiddleCenter;
                return text;
            }
        }

        internal void Hide()
        {
            Expanded = false;
            if (frame.gameObject.activeSelf) frame.gameObject.SetActive(false);
        }

        internal bool Poll()
        {
            if (!frame.gameObject.activeInHierarchy) return false;
            var keys = Keyboard.current;
            bool key = keys != null && (keys.mKey.wasPressedThisFrame || Expanded && keys.escapeKey.wasPressedThisFrame);
            bool hit = VillageDialogue.Pressed(out var point) && (Expanded ||
                RectTransformUtility.RectangleContainsScreenPoint(frame, point));
            if (!key && !hit) return Expanded;
            Expanded = !Expanded;
            return true;
        }

        internal void Show(VillagePlayer player, VillageResident[] residents, ForestCombat combat, Rect content)
        {
            if (!Visible) { Hide(); return; }
            hero = player;
            people = residents;
            forest = combat;
            bool changed = area != player.map || frozen != player.Frozen;
            if (changed)
            {
                area = player.map;
                frozen = player.Frozen;
                Bake();
            }
            bool opened = !frame.gameObject.activeSelf || title.transform.parent.gameObject.activeSelf != Expanded;
            if (opened)
            {
                frame.gameObject.SetActive(true);
                title.transform.parent.gameObject.SetActive(Expanded);
                legend.transform.parent.gameObject.SetActive(Expanded);
            }
            // 오른쪽 단축 버튼과 알림 사이에 두고, 펼친 지도는 조이스틱 위의 안전 영역에 맞춘다.
            float side = Expanded ? Mathf.Clamp(Mathf.Min(content.width, content.height - 60), 1, 332) : 92;
            if (changed || opened || frame.rect.width != side)
            {
                frame.anchorMin = frame.anchorMax = Expanded ? Vector2.zero : Vector2.one;
                frame.sizeDelta = Vector2.one * side;
                terrain.rectTransform.sizeDelta = (Vector2)area.size * (side * .82f / Mathf.Max(area.size.x, area.size.y));
                legend.text = "<color=#FFDC41>나</color>   <color=#61E9BE>출입구</color>   " +
                    (forest ? "<color=#FF6753>몬스터</color>" : "<color=#67B5FF>주민</color>") +
                    (area.mapId == VillageMap.NeutiVillage ? "   <color=#FF6753>낚시용품</color>" : "");
            }
            frame.anchoredPosition = Expanded ? content.center : new Vector2(-56, -118);
            var cell = hero.CurrentCell;
            if (!changed && !opened && lastCell == cell && Time.unscaledTimeAsDouble < nextRefresh) return;
            if (Expanded && (opened || changed || lastCell != cell))
                title.text = $"{AreaName()}   ({cell.x}, {cell.y})";
            lastCell = cell;
            nextRefresh = Time.unscaledTimeAsDouble + .1;
            SetVerticesDirty();
        }

        string AreaName() => area.mapId switch
        {
            VillageMap.Street => "절벽마을", VillageMap.Forest => "숲",
            VillageMap.NeutiVillage => "느티나무 마을", VillageMap.Rooftop => "라디오집 옥상",
            VillageMap.RoofRoom => "옥탑방", _ => area.displayName
        };

        void Bake()
        {
            int w = area.size.x, h = area.size.y;
            if (tiles) Destroy(tiles);
            tiles = new Texture2D(w, h, TextureFormat.RGBA32, false)
            {
                name = "MiniMap Terrain", filterMode = FilterMode.Point, wrapMode = TextureWrapMode.Clamp
            };
            var pixels = new Color32[w * h];
            for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
            {
                var cell = new Vector2Int(x, y);
                // 타일 좌표의 첫 줄은 위쪽, 텍스처의 첫 줄은 아래쪽이다.
                pixels[(h - y - 1) * w + x] = area.IsWater(cell)
                    ? frozen ? new Color32(175, 220, 232, 255) : new Color32(62, 122, 151, 255)
                    : area.IsBlocked(cell) ? new Color32(69, 68, 60, 255) : new Color32(202, 179, 135, 255);
            }
            tiles.SetPixels32(pixels);
            tiles.Apply(false, true);
            terrain.texture = tiles;
        }

        protected override void OnDestroy()
        {
            if (tiles) Destroy(tiles);
            base.OnDestroy();
        }

        protected override void OnPopulateMesh(VertexHelper mesh)
        {
            mesh.Clear();
            if (!area || !hero) return;
            float unit = rectTransform.rect.width / area.size.x;
            Vector2 origin = new(rectTransform.rect.xMin, rectTransform.rect.yMax);
            float dot = Expanded ? 3 : 1.5f;
            foreach (var door in area.passages)
                if (door && door.arrival) Mark(door.transform.localPosition, Mint, dot);
            foreach (var npc in people)
                if (npc && npc.Present) Mark(npc.VisualFeet - area.transform.position, Blue, dot);
            if (forest)
                foreach (var bird in forest.Chickens)
                    if (bird.Alive) Mark(bird.Position, Red, dot);
            if (area.mapId == VillageMap.NeutiVillage)
            {
                Vector2 pin = origin + VillageMap.Center(Fishing.Counter) * unit + Vector2.up * dot * 2;
                Quad(pin, dot * 1.5f + 1, dot * 2 + 1, Ink);
                Quad(pin, dot * 1.5f, dot * 2, Red);
                Quad(pin, dot * 1.5f, dot * .6f, Color.white);
            }
            var friends = hero.Friends;
            for (int i = 0; i < FriendSession.Capacity; i++)
                if (i != friends.Slot && friends.Poses[i].map == area.mapId)
                    Mark(friends.Poses[i].point, new Color32(255, 145, 213, 255), dot + 1);
            Mark(hero.transform.position - area.transform.position, Gold, dot + 1.5f);

            void Mark(Vector2 position, Color32 color, float radius)
            {
                Vector2 center = origin + position * unit;
                Quad(center, radius + 1, radius + 1, Ink);
                Quad(center, radius, radius, color);
            }

            void Quad(Vector2 center, float x, float y, Color32 color)
            {
                int i = mesh.currentVertCount;
                mesh.AddVert(center + new Vector2(-x, -y), color, Vector2.zero);
                mesh.AddVert(center + new Vector2(-x, y), color, Vector2.zero);
                mesh.AddVert(center + new Vector2(x, y), color, Vector2.zero);
                mesh.AddVert(center + new Vector2(x, -y), color, Vector2.zero);
                mesh.AddTriangle(i, i + 1, i + 2);
                mesh.AddTriangle(i, i + 2, i + 3);
            }
        }
    }
}
