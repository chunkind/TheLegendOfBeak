using UnityEngine;
using FishAction = Beak.World.FriendSession.FishAction;
using FishPhase = Beak.World.FriendSession.FishPhase;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    // 상점과 물가가 같은 보유 수량과 어종 기록을 보여 준다.
    internal sealed class FishingWindow
    {
        enum Page { Shop, Creel, Cast, Landing, Result }
        static readonly Color Ink = VillageInventory.Ink, Paper = VillageInventory.Paper,
            Jade = VillageInventory.Jade, Gold = VillageInventory.Gold;
        readonly RectTransform root, card, live, exit, tab, cancel, reel, timeBar;
        readonly RectTransform food;
        readonly Text foodLabel;
        readonly RectTransform[] rows = new RectTransform[Fishing.Species.Length];
        readonly Text[] names = new Text[Fishing.Species.Length], details = new Text[Fishing.Species.Length], prices = new Text[Fishing.Species.Length];
        readonly RawImage[] icons = new RawImage[Fishing.Species.Length];
        readonly Text heading, cash, message, tabTitle, signal, reelText, exitText;
        readonly Font font;
        readonly Texture2D sheet;
        readonly FishingLine line;
        VillagePlayer player;
        PlayerInventory bag;
        Page page;
        Vector2 delta;
        Rect content;
        string catchMessage;
        const float LandingTime = 1.15f;
        bool shop, ice;
        int species, length, baitIndex;
        const int CardHeight = 414;
        float start, wait, rise;
        uint pending;
        bool spent, pulled;
        public bool Active => root.gameObject.activeSelf;
        public bool Casting => Active && (page == Page.Cast || page == Page.Landing);

        public FishingWindow(RectTransform parent, Font type, Texture2D fishSheet)
        {
            font = type;
            sheet = fishSheet;
            root = Box(parent, "Fishing", 0, 0, 0, 0);
            root.anchorMin = root.anchorMax = Vector2.zero;
            line = new FishingLine(root, sheet);
            card = Panel("Tackle", CardHeight);
            heading = Label(card, 16, 9, 210, 40, 20, Paper, TextAnchor.MiddleLeft);
            cash = Label(card, 220, 9, 142, 40, 16, Gold, TextAnchor.MiddleRight);
            for (int i = 0; i < rows.Length; i++)
            {
                var row = rows[i] = Box(card, "Item", 12, 62 + 65 * i, 356, 60, new Color32(239, 207, 160, 255));
                icons[i] = Box(row, "Fish", 6, 11, 62, 38).gameObject.AddComponent<RawImage>();
                icons[i].texture = sheet;
                names[i] = Label(row, 76, 4, 173, 27, 17, Ink, TextAnchor.MiddleLeft);
                details[i] = Label(row, 76, 30, 173, 24, 14, Jade, TextAnchor.MiddleLeft);
                Box(row, "Tag", 248, 7, 101, 46, Jade);
                prices[i] = Label(row, 248, 7, 101, 46, 16, Paper);
            }
            food = Button(card, 12, 272, 356, Jade);
            foodLabel = Label(food, 0, 0, 356, 46, 16, Paper);
            message = Label(card, 6, 320, 368, 32, 15, Ink);
            exit = Button(card, 12, 355, 138, Ink);
            exitText = Label(exit, 0, 0, 138, 46, 17, Paper);
            tab = Button(card, 158, 355, 210, Jade);
            tabTitle = Label(tab, 0, 0, 210, 46, 17, Paper);
            live = Panel("Float", 126);
            signal = Label(live, 4, 6, 372, 40, 18, Gold);
            timeBar = Box(live, "Time", 8, 47, 364, 4, Gold);
            cancel = Button(live, 12, 66, 112, Ink);
            Label(cancel, 0, 0, 112, 46, 16, Paper).text = "그만두기";
            reel = Button(live, 132, 66, 236, Jade);
            reelText = Label(reel, 0, 0, 236, 46, 18, Paper);
        }

        static RectTransform Box(RectTransform parent, string name, int x, int y, int w, int h, Color? color = null)
        {
            var rect = new GameObject(name, typeof(RectTransform)).GetComponent<RectTransform>();
            rect.SetParent(parent, false);
            rect.anchorMin = rect.anchorMax = rect.pivot = Vector2.up;
            rect.anchoredPosition = new Vector2(x, -y);
            rect.sizeDelta = new Vector2(w, h);
            if (color.HasValue) rect.gameObject.AddComponent<Image>().color = color.Value;
            return rect;
        }

        RectTransform Panel(string name, int height)
        {
            var rect = Box(root, name, 0, 0, 380, height, Ink);
            rect.pivot = Vector2.one * .5f;
            // 살림망에 어종이 늘면 바탕과 테두리도 같은 높이만큼 늘린다.
            var edge = Box(rect, "Edge", 2, 2, 376, -4, Gold);
            var paper = Box(rect, "Paper", 5, 5, 370, -10, Paper);
            edge.anchorMin = paper.anchorMin = Vector2.zero;
            Box(rect, "Header", 5, 5, 370, 49, Jade);
            return rect;
        }

        static RectTransform Button(RectTransform parent, int x, int y, int w, Color color)
        {
            var rect = Box(parent, "Button", x, y, w, 46, Ink);
            Box(rect, "Face", 2, 2, w - 4, 40, Color.Lerp(color, Paper, .08f));
            return rect;
        }

        Text Label(RectTransform parent, int x, int y, int w, int h, int size, Color color,
            TextAnchor align = TextAnchor.MiddleCenter)
        {
            var label = Box(parent, "Label", x, y, w, h).gameObject.AddComponent<Text>();
            label.font = font;
            label.fontSize = size;
            label.alignment = align;
            label.color = color;
            label.raycastTarget = false;
            return label;
        }

        public void Fit(Rect area)
        {
            content = area;
            card.anchoredPosition = area.center;
            card.localScale = Vector3.one * Mathf.Min(1, Mathf.Min(area.width / 380, area.height / card.sizeDelta.y));
            float scale = Mathf.Min(1, area.width / 380);
            live.localScale = Vector3.one * scale;
            // 찌를 가리지 않도록 낚싯줄이 뻗는 방향의 반대쪽에 조작부를 둔다.
            live.anchoredPosition = new Vector2(area.center.x,
                delta.y > 0 ? area.yMin + 63 * scale : area.yMax - 63 * scale);
        }

        public void Open(VillagePlayer owner, bool atShop, Vector2Int spot, Rect area)
        {
            player = owner;
            bag = owner.Inventory;
            shop = atShop;
            ice = !shop && owner.Frozen;
            delta = ((Vector2)owner.map.transform.position + VillageMap.Center(spot) -
                (Vector2)owner.transform.position) * VillageMap.PixelsPerCell;
            root.gameObject.SetActive(true);
            root.SetAsLastSibling();
            Fit(area);
            Home();
        }

        public void Close()
        {
            if (pending != 0) player.Friends.Fish(FishAction.Cancel, default, baitIndex);
            pending = 0;
            root.gameObject.SetActive(false);
        }

        void Home()
        {
            if (!shop) { Cast(); return; }
            page = Page.Shop;
            Refresh("미끼는 한 묶음에 5개예요.");
        }

        void Row(int i, string name, string detail, string action, int fish = -1)
        {
            rows[i].gameObject.SetActive(true);
            names[i].text = name;
            details[i].text = detail;
            prices[i].text = action;
            icons[i].enabled = fish >= 0;
            if (fish >= 0)
                icons[i].uvRect = FishJournal.Region(fish, bag.Longest(fish) > 0);
            foreach (var text in new[] { names[i], details[i] })
            {
                var rect = text.rectTransform;
                rect.anchoredPosition = new Vector2(fish < 0 ? 14 : 76, rect.anchoredPosition.y);
                rect.sizeDelta = new Vector2(fish < 0 ? 230 : 173, rect.sizeDelta.y);
            }
        }

        void Refresh(string note)
        {
            live.gameObject.SetActive(false);
            line.Show(false);
            card.gameObject.SetActive(true);
            cash.text = $"{bag.Money:N0}원";
            message.text = note;
            bool buying = page == Page.Shop;
            food.gameObject.SetActive(buying);
            if (buying) foodLabel.text = $"물고기 밥   {bag.Food}개 보유     +1개   {PlayerInventory.FoodCost}원";
            bool compact = buying || page == Page.Creel;
            int extra = page == Page.Result ? -190 : page == Page.Creel ? Mathf.Max(0, rows.Length - 5) * 52 : 0;
            card.sizeDelta = new Vector2(380, CardHeight + extra);
            message.rectTransform.anchoredPosition = new Vector2(6, -320 - extra);
            exit.anchoredPosition = new Vector2(12, -355 - extra);
            tab.anchoredPosition = new Vector2(158, -355 - extra);
            Fit(content);
            for (int i = 0; i < rows.Length; i++)
            {
                rows[i].gameObject.SetActive(page == Page.Result ? i == 0 : page == Page.Creel || i <= Fishing.Baits.Length);
                rows[i].anchoredPosition = new Vector2(12, -62 - i * (compact ? 52 : 65));
                rows[i].localScale = new Vector3(1, compact ? .8f : 1, 1);
            }
            exitText.text = Application.isMobilePlatform ? "닫기" : "Esc  닫기";
            tabTitle.text = page == Page.Creel ? "용품 구입" :
                page == Page.Result ? "다시 낚시" : "물고기 판매";
            if (page == Page.Creel)
            {
                heading.text = "물고기 판매";
                for (int i = 0; i < rows.Length; i++)
                {
                    var item = Fishing.Species[i];
                    string best = bag.Longest(i) == 0 ? "미발견" : $"최대 {bag.Longest(i)} cm";
                    if (bag.Mature(i) > 0) best = $"다 자람 {bag.Mature(i)}마리 · 2배";
                    Row(i, $"{item.name}  {bag.Fish(i)}마리", best, $"{bag.SalePrice(i)}원", i);
                }
                return;
            }
            if (page == Page.Result)
            {
                heading.text = "낚시 결과";
                if (length > 0)
                    Row(0, $"{Fishing.Species[species].name}  {length} cm", $"최대 {bag.Longest(species)} cm",
                        $"{bag.Fish(species)}마리", species);
                else Row(0, "대나무 낚싯대", "장비 → 낚시에서 설정", "미끼 확인");
                if (bag.SelectedBait >= 0)
                    cash.text = $"{Fishing.Baits[bag.SelectedBait].name} {bag.Bait(bag.SelectedBait)}개";
                return;
            }
            heading.text = "낚시용품";
            Row(0, "대나무 낚싯대", bag.HasRod ? "장비 → 낚시에서 장착" : "한 번 사면 계속 사용",
                bag.HasRod ? "보유 중" : $"{Fishing.RodPrice}원");
            for (int i = 0; i < Fishing.Baits.Length; i++)
            {
                var bait = Fishing.Baits[i];
                Row(i + 1, $"{bait.name}   {bag.Bait(i)}개", $"{bait.hint}   쏘가리 {bait.rare}%", $"5개  {bait.price}원");
            }
        }

        void Pick(int i)
        {
            if (page == Page.Creel)
            {
                var item = Fishing.Species[i];
                int sale = bag.SalePrice(i);
                Refresh(bag.Fish(i) == 0 ? "살림망에 없어요." : bag.SellFish(i) ?
                    $"{item.name} 한 마리를 {sale}원에 팔았어요." : "판매를 저장하지 못했어요.");
                return;
            }
            if (page == Page.Shop)
            {
                int cost = i == 0 ? Fishing.RodPrice : Fishing.Baits[i - 1].price;
                if (i == 0 && bag.HasRod) { message.text = "이미 낚싯대가 있어요."; return; }
                if (bag.Money < cost) { message.text = "소지금이 부족해요."; return; }
                bool ok = i == 0 ? bag.BuyRod() : bag.ChangeBait(i - 1, true);
                Refresh(!ok ? "구입을 저장하지 못했어요." : i == 0 ? "낚싯대를 샀어요. 미끼도 골라 보세요." :
                    $"{Fishing.Baits[i - 1].name} 5개를 샀어요.");
                return;
            }
        }

        void Cast()
        {
            if (bag.TackleHint != null) { EndCast(bag.TackleHint); return; }
            int used = bag.SelectedBait;
            line.Show(false);
            if (player.Friends.Online)
            {
                player.Face(delta);
                baitIndex = used;
                pending = player.Friends.Fish(FishAction.Cast, player.CurrentPose(), used);
                if (pending == 0) { EndCast("서버 연결이 끊겼어요."); return; }
                spent = pulled = false;
                start = Time.unscaledTime;
                page = Page.Cast;
                card.gameObject.SetActive(false);
                live.gameObject.SetActive(true);
                Tick(false);
                return;
            }
            if (!bag.ChangeBait(used, false)) { EndCast("미끼 사용을 저장하지 못했어요."); return; }
            player.Face(delta);
            baitIndex = used;
            species = Fishing.Roll(used, ice, player.Storming);
            var fish = Fishing.Species[species];
            length = Random.Range(fish.min, fish.max + 1);
            wait = Random.Range(2000, 5001) * .001f;
            rise = Random.Range(0, 1001) * .001f;
            start = Time.time;
            page = Page.Cast;
            card.gameObject.SetActive(false);
            live.gameObject.SetActive(true);
            line.Show(true);
            Tick(false);
        }

        void Tick(bool pull)
        {
            if (pending != 0)
            {
                TickServer(pull);
                return;
            }
            float age = Time.time - start;
            float bite = age - wait - rise;
            float left = Fishing.BiteSeconds - bite;
            timeBar.gameObject.SetActive(bite >= 0);
            timeBar.sizeDelta = new Vector2(364 * Mathf.Clamp01(left / Fishing.BiteSeconds), 4);
            signal.text = bite >= 0 ? "입질! 지금 당기세요!" : age >= wait ? "찌가 올라와요… 조금만 더!" : "찌가 올라오면 공격 또는 당기기";
            reelText.text = Application.isMobilePlatform ? "당기기" : "Space  당기기";
            if (!pull && left > 0) return;
            page = Page.Result;
            if (left <= 0 || bite < 0)
            {
                length = 0;
                Refresh(left <= 0 ? "물고기가 달아났어요." : "너무 빨리 당겼어요. 찌가 다 올라와야 해요.");
                return;
            }
            // 폭우가 그친 뒤에는 그림자 크기를 유지한 채 해당 미끼로 잡히는 일반 어종으로 바꾼다.
            if (species == Fishing.StormEel && !player.Storming)
            {
                species = baitIndex == 1 ? 2 : 1;
                length = Mathf.Min(length, Fishing.Species[species].max);
            }
            SaveCatch();
        }

        void SaveCatch()
        {
            bool record = bag.Online ? bag.NewLengthRecord : length > bag.Longest(species);
            if (!bag.Online && !bag.LandFish(species, length))
            {
                length = 0;
                Refresh("물고기를 저장하지 못했어요.");
                return;
            }
            // 보상 확정과 연출을 분리해 창을 닫거나 서버 결과를 다시 받아도 중복 지급하지 않는다.
            page = Page.Landing;
            start = Time.unscaledTime;
            live.gameObject.SetActive(false);
            catchMessage = species == Fishing.StormEel ? "희귀종 번개장어를 낚았어요! 눌러서 도감 보기" :
                bag.Catches(species) == 1 ? "도감 첫 등록! 물고기를 눌러 확인하세요." :
                record ? "최고 기록! 물고기를 누르면 도감이 열려요." : "잡았다! 물고기를 누르면 도감이 열려요.";
        }

        void EndCast(string note)
        {
            pending = 0;
            page = Page.Result;
            length = 0;
            Refresh(note);
        }

        void TickServer(bool pull)
        {
            var session = player.Friends;
            if (!session.Online) { EndCast("서버 연결이 끊겨 낚시를 마쳤어요."); return; }
            var state = session.Lines[session.Slot];
            if (state.number != pending || state.phase == FishPhase.Idle)
            {
                signal.text = "낚시 자리를 확인하고 있어요.";
                reelText.text = "준비 중";
                timeBar.gameObject.SetActive(false);
                if (Time.unscaledTime - start > 5)
                {
                    session.Fish(FishAction.Cancel, default, baitIndex);
                    EndCast("서버 응답이 늦어요. 다시 시도해 주세요.");
                }
                return;
            }
            // 서버가 수면을 확인한 뒤 한 번만 차감한다. 반복 수신한 결과도 한 번만 저장한다.
            if (!spent && (state.Active || state.phase == FishPhase.Missed))
            {
                if (!bag.Online && !bag.ChangeBait(baitIndex, false))
                {
                    session.Fish(FishAction.Cancel, default, baitIndex);
                    EndCast("미끼 사용을 저장하지 못했어요.");
                    return;
                }
                spent = true;
                line.Show(true);
            }
            if (!state.Active)
            {
                if (state.phase == FishPhase.Caught && spent && pulled)
                {
                    pending = 0;
                    page = Page.Result;
                    species = state.species;
                    length = state.cm;
                    SaveCatch();
                }
                else EndCast(state.phase switch
                {
                    FishPhase.Early => "너무 빨리 당겼어요. 찌가 다 올라와야 해요.",
                    FishPhase.Missed => "물고기가 달아났어요.",
                    FishPhase.NoWater => "이 자리에서는 낚시할 수 없어요.",
                    _ => "낚시를 마쳤어요."
                });
                return;
            }
            bool bite = state.phase == FishPhase.Bite;
            timeBar.gameObject.SetActive(bite);
            float elapsed = state.Age - state.wait - state.rise;
            timeBar.sizeDelta = new Vector2(364 * Mathf.Clamp01(1 - elapsed / Fishing.BiteSeconds), 4);
            signal.text = pulled ? "결과 확인 중…" : bite ? "입질! 지금 당기세요!" :
                state.Age >= state.wait ? "찌가 올라와요… 조금만 더!" :
                state.together ? "함께 낚시 중 · 쏘가리 확률 3배" : "찌가 올라오면 공격 또는 당기기";
            reelText.text = pulled ? "당기는 중" : "당기기";
            if (!pull || pulled) return;
            pulled = true;
            session.Fish(bite ? FishAction.Reel : FishAction.Early, default, baitIndex);
        }

        public void DrawLine(Vector2 feet)
        {
            if (page == Page.Landing)
                line.Land(feet, delta, (Time.unscaledTime - start) / LandingTime, species, length, ice);
            else if (pending == 0) line.Draw(feet, delta, Time.time - start, wait, rise, length, ice);
            else
            {
                var state = player.Friends.Lines[player.Friends.Slot];
                if (state.number == pending && state.Active)
                    line.Draw(feet, (VillageMap.Center(state.cell) - player.CurrentPose().point) * VillageMap.PixelsPerCell,
                        state.Age, state.wait, state.rise, state.cm, state.ice);
            }
        }

        public bool Poll(VillageQuickSlots slots, out int entry)
        {
            entry = -1;
            if (!shop && player.Frozen != ice) return true;
            if (page == Page.Landing)
            {
                if (Time.unscaledTime - start >= LandingTime)
                {
                    page = Page.Result;
                    Refresh(catchMessage);
                }
                return false;
            }
            var keys = Keyboard.current;
            bool Down(Key k) => keys != null && keys[k].wasPressedThisFrame;
            bool pressed = VillageDialogue.Pressed(out var point);
            bool Hit(RectTransform rect) => pressed && RectTransformUtility.RectangleContainsScreenPoint(rect, point);
            if (Down(Key.Escape) || Hit(Casting ? cancel : exit)) return true;
            if (Casting)
            {
                Tick(Down(Key.Space) || Down(Key.F) || Hit(reel) || (pressed && (line.Hit(point) || slots && slots.HitAttack(point))));
                return false;
            }
            if (page == Page.Shop && (Hit(food) || Down(Key.Digit5)))
            {
                Refresh(bag.Money < PlayerInventory.FoodCost ? "소지금이 부족해요." :
                    bag.BuyFood() ? "밥 1개로 어항 전체를 먹일 수 있어요." : "구입을 저장하지 못했어요.");
                return false;
            }
            if (Down(Key.B))
            {
                entry = page == Page.Result && length > 0 ? species : 0;
                return false;
            }
            if (Hit(tab) || Down(Key.Tab) || (page == Page.Result && Down(Key.Space)))
            {
                if (page == Page.Creel || page == Page.Result) Home();
                else
                {
                    page = Page.Creel;
                    Refresh("누르면 한 마리씩 판매해요.");
                }
                return false;
            }
            for (int i = 0; i < rows.Length; i++)
                if (rows[i].gameObject.activeSelf && (Hit(rows[i]) || Down((Key)((int)Key.Digit1 + i))))
                {
                    if (page == Page.Result && i == 0 && length > 0) entry = species;
                    else Pick(i);
                    break;
                }
            return false;
        }
    }
}
