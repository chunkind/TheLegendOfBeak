using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    internal sealed class AquariumWindow
    {
        static readonly Color32 Ink = VillageInventory.Ink, Jade = VillageInventory.Jade,
            Paper = VillageInventory.Paper, Gold = VillageInventory.Gold, Tan = new(247, 216, 165, 255);
        readonly RectTransform root, close, feed;
        readonly RectTransform[] slots = new RectTransform[PlayerInventory.TankSize];
        readonly RectTransform[] choices = new RectTransform[Fishing.Species.Length];
        readonly Text[] labels = new Text[PlayerInventory.TankSize], counts = new Text[Fishing.Species.Length];
        readonly Image[] bodies = new Image[PlayerInventory.TankSize];
        readonly RectTransform[] flakes = new RectTransform[9], bubbles = new RectTransform[8];
        readonly Text creel, title, food, message, timer;
        readonly RawImage water;
        readonly Font font;
        VillageAquarium cabinet;
        PlayerInventory bag;
        long lastSeconds;
        bool visitor;
        int lastTank;
        public bool Active => root.gameObject.activeSelf;

        public AquariumWindow(RectTransform parent, Font type, Texture2D fishSheet)
        {
            font = type;
            root = new GameObject("Aquarium", typeof(RectTransform)).GetComponent<RectTransform>();
            root.SetParent(parent, false);
            root.anchorMin = root.anchorMax = Vector2.zero;
            root.sizeDelta = new Vector2(448, 486);
            Frame(root, Paper);
            title = Label(18, 10, 288, 40, 21, Ink, TextAnchor.MiddleLeft);
            close = Box("Close", 385, 8, 48, 42);
            Frame(close, Tan);
            Label(385, 8, 48, 40, 22, Ink).text = "×";
            water = Box("Water", 14, 56, 420, 112).gameObject.AddComponent<RawImage>();
            for (int i = 0; i < bubbles.Length; i++)
            {
                bubbles[i] = Box("Bubble", 0, 0, i % 2 + 2, i % 2 + 2);
                bubbles[i].gameObject.AddComponent<Image>().color = new Color32(210, 246, 229, 200);
            }
            for (int i = 0; i < slots.Length; i++)
            {
                bodies[i] = Box("Fish", 0, 0, 64, 32).gameObject.AddComponent<Image>();
                int x = 14 + i * 142;
                slots[i] = Box("Tank slot", x, 176, 136, 63);
                Frame(slots[i], Tan);
                labels[i] = Label(x + 2, 178, 132, 56, 16, Ink);
            }
            for (int i = 0; i < flakes.Length; i++)
            {
                flakes[i] = Box("Food", 0, 0, 4, 4);
                flakes[i].gameObject.AddComponent<Image>().color = Gold;
            }
            creel = Label(17, 243, 414, 32, 16, Jade, TextAnchor.MiddleLeft);
            creel.text = "살림망    ·    눌러서 어항에 넣기";
            for (int i = 0; i < choices.Length; i++)
            {
                int x = 16 + i * 70;
                choices[i] = Box("Creel", x, 277, 66, 86);
                Frame(choices[i], Tan);
                var icon = Box("Species", x + 4, 281, 58, 35).gameObject.AddComponent<RawImage>();
                icon.texture = fishSheet;
                counts[i] = Label(x + 1, 317, 64, 44, 13, Ink);
                icons[i] = icon;
            }
            message = Label(10, 365, 428, 37, 16, Ink);
            timer = Label(16, 403, 198, 66, 16, Jade);
            feed = Box("Feed", 220, 408, 213, 55);
            Frame(feed, Jade);
            food = Label(220, 408, 213, 52, 18, Paper);
        }

        readonly RawImage[] icons = new RawImage[Fishing.Species.Length];

        RectTransform Box(string name, int x, int y, int w, int h)
        {
            var rect = new GameObject(name, typeof(RectTransform)).GetComponent<RectTransform>();
            rect.SetParent(root, false);
            rect.anchorMin = rect.anchorMax = Vector2.up;
            rect.sizeDelta = new Vector2(w, h);
            rect.anchoredPosition = new Vector2(x + w * .5f, -y - h * .5f);
            return rect;
        }

        static void Frame(RectTransform rect, Color32 face)
        {
            var frame = rect.gameObject.AddComponent<QuickSlotFrame>();
            frame.edge = Ink;
            frame.face = face;
            frame.shadow = VillageInventory.Umber;
            frame.highlight = Gold;
        }

        Text Label(int x, int y, int w, int h, int size, Color32 color, TextAnchor align = TextAnchor.MiddleCenter)
        {
            var label = Box("Label", x, y, w, h).gameObject.AddComponent<Text>();
            label.font = font;
            label.fontSize = size;
            label.color = color;
            label.alignment = align;
            label.resizeTextForBestFit = true;
            label.resizeTextMinSize = 11;
            label.resizeTextMaxSize = size;
            return label;
        }

        public void Fit(Rect area)
        {
            root.localScale = Vector3.one * Mathf.Min(1, Mathf.Min(area.width / 448, area.height / 486));
            root.anchoredPosition = area.center;
        }

        public void Open(VillageAquarium tank, PlayerInventory inventory, Rect area)
        {
            cabinet = tank;
            visitor = tank.Visitor;
            root.sizeDelta = new Vector2(448, visitor ? 252 : 486);
            foreach (var row in choices) row.gameObject.SetActive(!visitor);
            foreach (var icon in icons) icon.enabled = !visitor;
            foreach (var count in counts) count.enabled = !visitor;
            feed.gameObject.SetActive(!visitor);
            food.enabled = timer.enabled = message.enabled = creel.enabled = !visitor;
            bag = inventory;
            root.SetAsLastSibling();
            root.gameObject.SetActive(true);
            Fit(area);
            var sheet = cabinet.sheet;
            water.texture = sheet;
            water.uvRect = new Rect(0, 1 - 112f / sheet.height, 420f / sheet.width, 112f / sheet.height);
            Refresh("밥을 세 번 먹으면 다 자라서 두 배 값에 팔려요.");
        }

        public void Close() => root.gameObject.SetActive(false);

        void Refresh(string text)
        {
            lastTank = TankCode();
            int occupied = 0;
            for (int i = 0; i < slots.Length; i++)
            {
                var fish = cabinet.InTank(i);
                if (!fish.Empty) occupied++;
                string stage = fish.growth == PlayerInventory.FullGrowth ? "다 자람" : $"성장 {fish.growth}/3";
                labels[i].text = fish.Empty ? "빈자리" : $"{Fishing.Species[fish.Species].name}  {stage}{(visitor ? "" : "\n꺼내기")}";
            }
            title.text = $"{(visitor ? "친구 집" : "우리 집")} 어항    {occupied} / {slots.Length}";
            for (int i = 0; i < choices.Length; i++)
            {
                icons[i].uvRect = FishJournal.Region(i, bag.Catches(i) > 0);
                icons[i].color = bag.Fish(i) > 0 ? Color.white : new Color(1, 1, 1, .46f);
                counts[i].text = $"{Fishing.Species[i].name}\n{bag.Fish(i)}마리";
            }
            food.text = $"밥 주기   ·   {bag.Food}개 보유";
            message.text = text;
            lastSeconds = -1;
            Animate();
        }

        void Animate()
        {
            long seconds = bag.NextMealSeconds;
            if (lastSeconds != seconds)
            {
                timer.text = seconds == 0 ? "하루 한 번\n한 개로 모두 먹여요" :
                    $"오늘은 먹었어요\n다음 밥 {seconds / 60:D2}분 {seconds % 60:D2}초";
                lastSeconds = seconds;
            }
            for (int i = 0; i < bubbles.Length; i++)
            {
                float t = Mathf.Repeat((Time.time + i * .991f) / 3.1f, 1);
                bubbles[i].anchoredPosition = new Vector2(73 + i % 4 * 3 + Mathf.Round(Mathf.Sin(t * 15 + i) * 3),
                    -68 - Mathf.Round(76 * (1 - t)));
            }
            for (int i = 0; i < slots.Length; i++)
            {
                var fish = cabinet.InTank(i);
                bodies[i].enabled = !fish.Empty;
                if (!fish.Empty)
                {
                    bodies[i].sprite = cabinet.Pose(i, fish, true, out var p);
                    bodies[i].rectTransform.anchoredPosition = new Vector2(14 + p.x, -56 - p.y);
                }
                for (int j = 0; j < 3; j++)
                {
                    float t = (cabinet.FeedAge - j * .54f) / 1.24f;
                    var flake = flakes[i * 3 + j];
                    flake.gameObject.SetActive(!fish.Empty && t >= 0 && t < 1);
                    flake.anchoredPosition = new Vector2(224 + (i - 1) * 111 + (j - 1) * 7, -68 - Mathf.Round(13 * t));
                }
            }
        }

        void Add(int species)
        {
            if (bag.Fish(species) == 0) { message.text = "살림망에 이 물고기가 없어요."; return; }
            for (int i = 0; i < slots.Length; i++)
            {
                if (!cabinet.InTank(i).Empty) continue;
                Refresh(bag.MoveToTank(i, species) ? "어항에 넣었어요. 위쪽 이름을 누르면 꺼낼 수 있어요." :
                    "어항에 저장하지 못했어요.");
                return;
            }
            message.text = "어항이 꽉 찼어요. 한 마리를 먼저 꺼내세요.";
        }

        void Feed()
        {
            bool any = false, hungry = false;
            for (int i = 0; i < slots.Length; i++)
            {
                var fish = cabinet.InTank(i);
                if (fish.Empty) continue;
                any = true;
                hungry |= fish.growth < PlayerInventory.FullGrowth;
            }
            if (!any) message.text = "먼저 물고기를 넣어 주세요.";
            else if (!hungry) message.text = "모두 다 자랐어요. 꺼내서 두 배 값에 팔 수 있어요.";
            else if (bag.NextMealSeconds > 0) message.text = "오늘은 이미 밥을 줬어요.";
            else if (bag.Food == 0) message.text = "느티나무 마을 낚시용품점 (38, 62)에서 밥을 구입하세요.";
            else if (bag.FeedTank())
            {
                cabinet.ScatterFood();
                Refresh("물고기가 밥을 먹고 자랐어요!");
            }
            else message.text = "저장하지 못했어요. 다시 시도해 주세요.";
        }

        int TankCode()
        {
            int code = 0;
            for (int i = 0; i < slots.Length; i++)
            {
                var fish = cabinet.InTank(i);
                code = code*32 + fish.id*4 + fish.growth;
            }
            return code;
        }

        public bool Poll()
        {
            if (visitor != cabinet.Visitor) return true;
            if (lastTank != TankCode()) Refresh("");
            Animate();
            var keys = Keyboard.current;
            bool Down(Key key) => keys != null && keys[key].wasPressedThisFrame;
            bool tap = VillageDialogue.Pressed(out var point);
            bool Hit(RectTransform area) => tap && RectTransformUtility.RectangleContainsScreenPoint(area, point);
            if (Down(Key.Escape) || Hit(close) || tap && !Hit(root)) return true;
            if (visitor) return false;
            if (Down(Key.Space) || Hit(feed)) Feed();
            else
            {
                for (int i = 0; i < choices.Length; i++)
                    if (Hit(choices[i]) || Down((Key)((int)Key.Digit1 + i))) { Add(i); return false; }
                for (int i = 0; i < slots.Length; i++)
                    if (Hit(slots[i]) && !cabinet.InTank(i).Empty)
                    {
                        Refresh(bag.TakeFromTank(i) ? "성장한 상태로 살림망에 옮겼어요." : "꺼내지 못했어요.");
                        break;
                    }
            }
            return false;
        }
    }
}