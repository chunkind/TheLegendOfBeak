using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    // 세로 화면에서는 어종 선택과 상세 기록을 한 장에 배치한다.
    internal sealed class FishJournal
    {
        static readonly Color32 Ink = VillageInventory.Ink, Jade = VillageInventory.Jade,
            Paper = VillageInventory.Paper, Gold = VillageInventory.Gold, Umber = VillageInventory.Umber;
        static readonly Color32 Rule = new(210, 161, 103, 255), Tan = new(248, 222, 171, 255);
        static readonly string[] Notes =
        {
            "떡밥을 달아 보세요. 지렁이에도 곧잘 입질해요.",
            "떡밥이나 민물새우를 좋아해요.",
            "지렁이를 달아 보세요. 민물새우에도 물어요.",
            "세 가지 미끼 중 민물새우를 가장 좋아해요.",
            "겨울에 얼음 위에서 지렁이나 민물새우로 낚아요.",
            "폭우가 쏟아질 때만 나타나요. 비가 잦아들기 전에 낚아 보세요."
        };
        readonly RectTransform root, close;
        readonly Font font;
        readonly Texture2D atlas;
        readonly Text title, total, progress, number, name, note, hint;
        readonly Text[] values = new Text[4];
        readonly RawImage picture;
        readonly QuickSlotFrame[] tabs = new QuickSlotFrame[Fishing.Species.Length];
        readonly RawImage[] icons = new RawImage[Fishing.Species.Length];
        readonly Text[] captions = new Text[Fishing.Species.Length];
        readonly Image[] marks = new Image[Fishing.Species.Length];
        PlayerInventory bag;
        int selected;
        public bool Active => root.gameObject.activeSelf;

        public static Rect Region(int i, bool found) =>
            new Rect(found ? 0 : .5f, 1 - (Fishing.Species[i].row + 1) / 6f, .5f, 1f / 6);

        public FishJournal(RectTransform parent, Font type, Texture2D fish)
        {
            font = type;
            atlas = fish;
            root = new GameObject("Fishing journal", typeof(RectTransform)).GetComponent<RectTransform>();
            root.SetParent(parent, false);
            root.anchorMin = root.anchorMax = Vector2.zero;
            root.sizeDelta = new Vector2(400, 504);
            Frame(root, Paper);
            title = Label(22, 13, 300, 36, 21, Ink, TextAnchor.MiddleLeft);
            close = Box("Close", 340, 9, 46, 42);
            Frame(close, Tan);
            Label(340, 9, 46, 40, 22, Ink).text = "×";
            total = Label(22, 53, 218, 26, 15, Umber, TextAnchor.MiddleLeft);
            progress = Label(227, 53, 150, 26, 16, Jade, TextAnchor.MiddleRight);
            for (int i = 0; i < tabs.Length; i++)
            {
                int x = 16 + i * 62;
                marks[i] = Fill(x + 2, 84, 54, 6, Rule);
                tabs[i] = Frame(Box("Species " + i, x, 101, 58, 82), Tan);
                icons[i] = Fish(x + 2, 113, 54, 33);
                captions[i] = Label(x, 151, 58, 24, 13, Ink);
            }

            Fill(18, 198, 364, 1, Rule);
            Fill(20, 212, 48, 27, Jade);
            number = Label(20, 212, 48, 27, 15, Paper);
            name = Label(80, 209, 290, 32, 20, Ink, TextAnchor.MiddleLeft);
            picture = Fish(17, 251, 172, 104);
            // 눈금은 그림의 장식이다. 실제 길이는 개별 어종의 기록으로 표시한다.
            for (int i = 0; i <= 20; ++i)
            {
                int height = i % 5 == 0 ? 10 : 5;
                Fill(24 + 8 * i, 371 - height, 1, height, Umber);
            }
            Fill(24, 371, 161, 1, Umber);
            string[] fields = { "최장 길이", "길이 범위", "살림망", "판매가" };
            for (int i = 0; i < fields.Length; i++)
            {
                int y = 244 + i * 34;
                Label(201, y, 72, 30, 14, Umber, TextAnchor.MiddleLeft).text = fields[i];
                values[i] = Label(272, y, 106, 30, 15, i == 0 ? VillageInventory.Red : Ink, TextAnchor.MiddleRight);
                Fill(200, y + 30, 179, 1, Rule);
            }
            Fill(17, 391, 366, 95, Tan);
            Fill(17, 391, 4, 95, Jade);
            hint = Label(32, 399, 338, 24, 16, Jade, TextAnchor.MiddleLeft);
            note = Label(32, 424, 336, 54, 15, Ink, TextAnchor.MiddleLeft);
        }

        RectTransform Box(string id, int x, int y, int w, int h)
        {
            var r = new GameObject(id, typeof(RectTransform)).GetComponent<RectTransform>();
            r.SetParent(root, false);
            r.anchorMin = r.anchorMax = Vector2.up;
            r.sizeDelta = new Vector2(w, h);
            r.anchoredPosition = new Vector2(x + .5f * w, -y - .5f * h);
            return r;
        }

        static QuickSlotFrame Frame(RectTransform rect, Color32 color)
        {
            var f = rect.gameObject.AddComponent<QuickSlotFrame>();
            f.edge = Ink;
            f.highlight = Gold;
            f.shadow = Umber;
            f.face = color;
            return f;
        }

        Image Fill(int x, int y, int w, int h, Color32 c)
        {
            var bar = Box("Rule", x, y, w, h).gameObject.AddComponent<Image>();
            bar.color = c;
            return bar;
        }

        RawImage Fish(int x, int y, int w, int h)
        {
            var image = Box("Fish", x, y, w, h).gameObject.AddComponent<RawImage>();
            image.texture = atlas;
            return image;
        }

        Text Label(int x, int y, int w, int h, int size, Color32 c, TextAnchor alignment = TextAnchor.MiddleCenter)
        {
            var text = Box("Label", x, y, w, h).gameObject.AddComponent<Text>();
            text.font = font;
            text.fontSize = size;
            text.alignment = alignment;
            text.color = c;
            text.resizeTextForBestFit = true;
            text.resizeTextMinSize = 10;
            text.resizeTextMaxSize = size;
            return text;
        }

        public void Fit(Rect area)
        {
            root.anchoredPosition = area.center;
            root.localScale = Vector3.one * Mathf.Min(1, Mathf.Min(area.width / 400, area.height / 504));
        }

        public void Open(VillagePlayer player, Rect area, int species)
        {
            bag = player.Inventory;
            root.SetAsLastSibling();
            root.gameObject.SetActive(true);
            Fit(area);
            title.text = $"{player.characterName}의 낚시 도감";
            int found = 0;
            long caught = 0;
            bool imported = false;
            for (int i = 0; i < tabs.Length; i++)
            {
                bool known = bag.Catches(i) > 0;
                if (known) found++;
                caught += bag.Catches(i);
                imported |= bag.Imported(i);
                captions[i].text = known ? Fishing.Species[i].name : "미발견";
                icons[i].uvRect = Region(i, known);
            }
            total.text = $"총 어획량  {Count(caught, imported)}";
            progress.text = $"{(found == tabs.Length ? "완성" : "발견")}  {found} / {tabs.Length}종";
            for (int i = 0; i < tabs.Length; i++) marks[i].color = i < found ? Jade : Rule;
            Select(species < 0 ? selected : species);
        }

        static string Count(long value, bool imported) => (imported ? "최소 " : "") + $"{value:N0}마리";

        void Select(int index)
        {
            selected = index;
            for (int i = 0; i < tabs.Length; i++)
            {
                // 짙은 실루엣은 선택한 칸에서도 밝은 바탕 위에 둔다.
                bool hidden = bag.Catches(i) == 0;
                tabs[i].face = i != index ? Tan : hidden ? new Color32(143, 199, 189, 255) : Jade;
                tabs[i].SetVerticesDirty();
                captions[i].color = i == index && !hidden ? Paper : Ink;
            }
            var fish = Fishing.Species[index];
            bool known = bag.Catches(index) > 0;
            picture.uvRect = Region(index, known);
            number.text = $"{index + 1:D2}";
            name.text = known ? $"{fish.name}   {Count(bag.Catches(index), bag.Imported(index))}" : "미발견";
            values[0].text = known ? $"{bag.Longest(index)} cm" : "—";
            values[1].text = $"{fish.min}~{fish.max} cm";
            values[2].text = $"{bag.Fish(index):N0}마리";
            values[3].text = $"{fish.price}원";
            hint.text = index == Fishing.StormEel ? $"희귀종  ·  폭우 중 모든 미끼 {Fishing.StormEelPercent}%" :
                index == 3 ? $"낚시 메모  ·  민물새우 {Fishing.Baits[2].rare}%" : "낚시 메모";
            note.text = Notes[index] + (bag.Imported(index) ? "\n이전 판매량은 기록에 포함되지 않아요." : "");
        }

        public void Close() => root.gameObject.SetActive(false);

        public bool Poll()
        {
            var keys = Keyboard.current;
            bool Down(Key key) => keys != null && keys[key].wasPressedThisFrame;
            bool tap = VillageDialogue.Pressed(out var point);
            bool Hit(RectTransform rect) => RectTransformUtility.RectangleContainsScreenPoint(rect, point);
            if (Down(Key.B) || Down(Key.Escape) || tap && (Hit(close) || !Hit(root))) return true;
            if (Down(Key.LeftArrow) || Down(Key.UpArrow)) Select((selected + tabs.Length - 1) % tabs.Length);
            else if (Down(Key.RightArrow) || Down(Key.DownArrow)) Select((selected + 1) % tabs.Length);
            else if (tap)
                for (int i = 0; i < tabs.Length; i++)
                    if (Hit(tabs[i].rectTransform)) { Select(i); break; }
            return false;
        }
    }
}
