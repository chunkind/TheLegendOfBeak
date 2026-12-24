using System.Collections.Generic;
using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    // 하리의 이동 처리보다 먼저 입력을 받아 대화와 이동이 동시에 시작되는 것을 막는다.
    [RequireComponent(typeof(Canvas))]
    public sealed class VillageDialogue : MonoBehaviour
    {
        [System.Serializable]
        class Conversation
        {
            public int id;
            public int map;
            public string name;
            public string[] pages;
            public string[] stormPages;
            public bool shop;
        }

        [System.Serializable]
        class Catalogue
        {
            public Conversation[] residents;
        }

        public TextAsset dialogueData, neutiData;
        public Texture2D arcadeSheet;
        public Texture2D fishSheet;
        FishingWindow fishing;
        FishJournal journal;
        AquariumWindow tank;
        bool atTank;
        bool atBed;
        bool atWater;
        internal bool FishingNow => fishing?.Casting == true;
        public AudioClip[] arcadeSounds;
        ArcadeRps arcade;
        bool atMachine;
        public VillageShop shopPrefab;
        [Tooltip("하리와 주민의 발 위치를 기준으로 측정한 최대 거리(칸)")]
        [Min(.5f)] public float reach = 2f;
        public RectTransform safeArea, prompt, bubble, panel, dismiss;
        public Text nearbyName, action, speakerName, line, closeLabel, pageLabel, nextLabel;
        public Image portrait;

        // 준호와 절벽마을 상인의 주민 번호가 같으므로 마을도 함께 구분한다.
        readonly Dictionary<(int map, int id), Conversation> entries = new();
        VillageCamera view;
        Canvas canvas;
        VirtualJoystick joystick;
        VillageResident target;
        VillageShop shop;
        Conversation current;
        string[] activePages;
        int page;
        Rect visible, content;
        float scale;

        FriendSession talkSession;
        float requestedAt;
        internal bool Busy => talkSession != null || current != null || arcade?.Active == true || fishing?.Active == true ||
            journal?.Active == true || tank?.Active == true;
        internal Rect Content => content;

        public void Initialize(VillageCamera cameraView, VirtualJoystick stick)
        {
            view = cameraView;
            canvas = GetComponent<Canvas>();
            joystick = stick;
            UsePixelFont(line.font);
            Load(VillageMap.Street, dialogueData);
            Load(VillageMap.NeutiVillage, neutiData);
            closeLabel.text = Application.isMobilePlatform ? "닫기" : "Esc  닫기";
            Clear();
        }

        void Load(int map, TextAsset data)
        {
            foreach (var entry in JsonUtility.FromJson<Catalogue>(data.text).residents)
            {
                int area = entry.map == 0 ? map : entry.map;
                if (entry.pages == null || entry.pages.Length == 0 || !entries.TryAdd((area, entry.id), entry))
                    Debug.LogError($"대화 데이터의 주민 번호와 대사를 확인하세요. ({entry.id})", data);
                if (entry.shop && area == VillageMap.Street) entries.Add((7, entry.id), entry);
                int home = VillageResident.Home(area, entry.id);
                if (area == VillageMap.NeutiVillage && home > 0)
                    entries.Add((home, entry.id), entry);
            }
        }

        void OnEnable() => Font.textureRebuilt += UsePixelFont;
        void OnDisable() => Font.textureRebuilt -= UsePixelFont;

        // 한글 글리프를 추가하며 글꼴 텍스처가 다시 만들어져도 글자 경계가 흐려지지 않게 한다.
        void UsePixelFont(Font font)
        {
            if (font == line.font && font.material.mainTexture)
                font.material.mainTexture.filterMode = FilterMode.Point;
        }

        // 카메라가 남긴 여백과 휴대폰의 안전 영역을 모두 제외한 자리에 UI를 배치한다.
        internal void Layout(VillageQuickSlots slots)
        {
            Rect screen = Screen.safeArea;
            var min = Vector2.Max(screen.min, view.Viewport.min);
            var max = Vector2.Min(screen.max, view.Viewport.max);
            var rect = Rect.MinMaxRect(min.x, min.y, max.x, max.y);
            if (rect == visible && scale == view.DisplayScale) return;

            visible = rect;
            scale = view.DisplayScale;
            canvas.scaleFactor = scale;
            safeArea.offsetMin = min / scale;
            safeArea.offsetMax = (max - new Vector2(Screen.width, Screen.height)) / scale;

            // 안전 영역의 왼쪽 아래를 원점으로 삼아 상태창과 실제 버튼 사이의 공간만 쓴다.
            Vector2 size = rect.size / scale;
            float bottom = joystick ? VirtualJoystick.ControlTop : 0;
            if (slots) bottom = Mathf.Max(bottom, slots.ControlTop);
            float top = size.y - (slots ? slots.StatusHeight : 0);
            content = Rect.MinMaxRect(6, Mathf.Ceil(bottom) + 10, size.x - 6, top - 8);
            float fit = Mathf.Min(1f, Mathf.Min(content.width / panel.sizeDelta.x, content.height / panel.sizeDelta.y));
            panel.localScale = Vector3.one * fit;
            if (shop) shop.Fit(safeArea, content);
            arcade?.Fit(content);
            fishing?.Fit(content);
            journal?.Fit(content);
            tank?.Fit(content);
        }

        internal void OpenJournal(VillagePlayer player, VillageQuickSlots slots, int species = -1)
        {
            // 낚시 결과에서 열었다면 도감만 덮어 두고 닫을 때 같은 결과로 돌아온다.
            if (fishing?.Active != true) Clear();
            if (joystick) joystick.BlockInput(true);
            if (slots) slots.CancelInput();
            journal ??= new FishJournal(safeArea, line.font, fishSheet);
            journal.Open(player, content, species);
        }

        internal bool RestControl(VillageBed bed, bool night)
        {
            prompt.gameObject.SetActive(true);
            nearbyName.text = night ? "06시 자동 기상" : "휴식 중";
            action.text = Application.isMobilePlatform ? "일어나기" : "Space  일어나기";
            var keys = Keyboard.current;
            if (keys != null && (keys.spaceKey.wasPressedThisFrame || keys.escapeKey.wasPressedThisFrame)) return true;
            if (!Pressed(out var point)) return false;
            var delta = (point - ToScreen(bed.transform.position)) / scale;
            return Hit(prompt, point) || (Mathf.Abs(delta.x) <= 32 && Mathf.Abs(delta.y) <= 48);
        }

        public bool Interact(VillagePlayer player, VillageResident[] residents, VillageQuickSlots slots)
        {
            if (talkSession != null)
            {
                if (!talkSession.Online || !target || !target.CanTalkOn(player.map) ||
                    talkSession.TalkStatus == 0 || talkSession.TalkStatus == 2 ||
                    (talkSession.TalkStatus < 0 && Time.unscaledTime - requestedAt > 4))
                {
                    if (slots) slots.Notice(talkSession.TalkStatus == 2 ? "친구와 대화 중이에요." : "대화를 마쳤어요.");
                    Clear();
                    return true;
                }
                if (talkSession.TalkStatus < 0) return true;
                if (current == null) return OpenConversation(player, slots);
            }
            if (tank?.Active == true)
            {
                if (!player.map.aquarium || tank.Poll()) Clear();
                return true;
            }
            if (journal?.Active == true)
            {
                if (journal.Poll())
                {
                    journal.Close();
                    if (fishing?.Active != true) Clear();
                }
                return true;
            }
            if (fishing?.Active == true)
            {
                if (fishing.Poll(slots, out int entry)) Clear();
                else if (entry >= 0) OpenJournal(player, slots, entry);
                return true;
            }
            if (arcade?.Active == true)
            {
                if (!ArcadeRps.CanPlay(player.map, player.CurrentCell) || arcade.Poll()) Clear();
                return true;
            }
            if (current != null)
            {
                if (!target || !target.CanTalkOn(player.map) ||
                    (target.TalkPoint - player.transform.position).sqrMagnitude > reach * reach)
                    Clear();
                else UpdatePage();
                return true;
            }

            if (player.SleepBed is VillageBed bed)
            {
                if (!atBed)
                {
                    atBed = true;
                    atTank = false;
                    target = null;
                    bubble.gameObject.SetActive(false);
                    prompt.gameObject.SetActive(true);
                }
                bool night = VillageClock.IsNight(player.map.Hour);
                nearbyName.text = night ? "아침까지 자기" : "HP·MP 회복";
                action.text = night ? (Application.isMobilePlatform ? "잠자기" : "Space  잠자기")
                    : (Application.isMobilePlatform ? "휴식하기" : "Space  휴식하기");
                bool sleep = Keyboard.current?.spaceKey.wasPressedThisFrame == true;
                if (!sleep && Pressed(out var tapBed) && (!slots || !slots.Contains(tapBed)))
                {
                    var delta = (tapBed - ToScreen(bed.transform.position)) / scale;
                    sleep = Hit(prompt, tapBed) || Mathf.Abs(delta.x) <= 32 && Mathf.Abs(delta.y) <= 48;
                }
                if (!sleep || player.Attacking) return false;
                player.StartSleep();
                return true;
            }
            if (atBed)
            {
                atBed = false;
                prompt.gameObject.SetActive(false);
            }
            // 친구의 시각으로 내 어항의 먹이 기록이 바뀌지 않게 한다.
            var cabinet = player.Friends.Visiting && !player.Friends.Online && !player.Friends.SharedHome ? null : player.map.aquarium;
            if (cabinet && cabinet.Near(player.CurrentCell, out var towardTank))
            {
                if (!atTank)
                {
                    atTank = true;
                    prompt.gameObject.SetActive(true);
                    nearbyName.text = cabinet.Visitor ? "친구 집 어항" : "우리 집 어항";
                    action.text = (Application.isMobilePlatform ? "" : "Space  ") + (cabinet.Visitor ? "구경하기" : "돌보기");
                }
                bool open = Keyboard.current?.spaceKey.wasPressedThisFrame == true;
                if (!open && Pressed(out var touch) && (!slots || !slots.Contains(touch)))
                {
                    Vector2 offset = (touch - ToScreen(cabinet.transform.position)) / scale;
                    open = Hit(prompt, touch) || Mathf.Abs(offset.x) <= 48 && Mathf.Abs(offset.y) <= 32;
                }
                if (!open) return false;
                player.Face(towardTank);
                if (joystick) joystick.BlockInput(true);
                if (slots) slots.CancelInput();
                prompt.gameObject.SetActive(false);
                tank ??= new AquariumWindow(safeArea, line.font, fishSheet);
                tank.Open(cabinet, player.Inventory, content);
                return true;
            }
            if (atTank)
            {
                atTank = false;
                prompt.gameObject.SetActive(false);
            }
            // 옆자리 기철이의 대화 범위와 겹쳐도 빈 의자에서는 오락기를 먼저 선택한다.
            if (ArcadeRps.CanPlay(player.map, player.CurrentCell))
            {
                if (!atMachine)
                {
                    target = null;
                    atMachine = true;
                    bubble.gameObject.SetActive(false);
                    prompt.gameObject.SetActive(true);
                    nearbyName.text = "가위바위보";
                    action.text = (Application.isMobilePlatform ? "시작  " : "Space  ") + PlayerInventory.ArcadeCost + "원";
                }
                bool play = Keyboard.current?.spaceKey.wasPressedThisFrame == true;
                if (!play && Pressed(out var tap) && (!slots || !slots.Contains(tap)))
                {
                    Vector2 offset = (tap - ToScreen(player.transform.position)) / scale;
                    play = Hit(prompt, tap) || (Mathf.Abs(offset.x) <= 28 && offset.y >= 16 && offset.y <= 106);
                }
                if (!play) return false;
                player.Face(Vector2.up);
                if (joystick) joystick.BlockInput(true);
                if (slots) slots.CancelInput();
                prompt.gameObject.SetActive(false);
                arcade ??= new ArcadeRps(safeArea, line.font, arcadeSheet, arcadeSounds, player.characterName);
                arcade.Open(player.Inventory, content);
                return true;
            }
            if (atMachine)
            {
                atMachine = false;
                prompt.gameObject.SetActive(false);
            }
            var nearest = FindTarget(player, residents);
            if (nearest && !view.Viewport.Contains(ToScreen(nearest.transform.position))) nearest = null;
            var cell = player.CurrentCell;
            bool tackle = player.map.mapId == VillageMap.NeutiVillage && cell.y == Fishing.Counter.y + 1 && Mathf.Abs(cell.x - Fishing.Counter.x) <= 2;
            Vector2Int spot = cell;
            if (tackle || (!nearest && player.map.FishingSpot(cell, player.LookCell, player.Frozen, out spot)))
            {
                target = null;
                atWater = true;
                prompt.gameObject.SetActive(true);
                bubble.gameObject.SetActive(false);
                nearbyName.text = tackle ? "낚시용품" : player.Frozen ? "얼음낚시" : "낚시하기";
                var bag = player.Inventory;
                bool combat = player.map.mapId == VillageMap.Forest && !player.InSafeZone;
                bool castWithAttack = !tackle && (!combat || bag.RodEquipped);
                action.text = tackle ? (Application.isMobilePlatform ? "상점 열기" : "Space  상점") :
                    bag.TackleHint != null ? "낚시 장비 확인" : Application.isMobilePlatform ? "공격 · 낚시" : "Space  낚시";
                var keys = Keyboard.current;
                bool open = keys?.fKey.wasPressedThisFrame == true ||
                    ((castWithAttack || tackle) && keys?.spaceKey.wasPressedThisFrame == true);
                if (!open && Pressed(out var tap))
                    open = slots && slots.Contains(tap) ? castWithAttack && slots.HitAttack(tap) : Hit(prompt, tap);
                if (!open || player.Attacking) return false;
                if (!tackle && bag.TackleHint != null)
                {
                    if (slots) slots.Notice(bag.TackleHint);
                    return true;
                }
                if (joystick) joystick.BlockInput(true);
                if (slots) slots.CancelInput();
                prompt.gameObject.SetActive(false);
                fishing ??= new FishingWindow(safeArea, line.font, fishSheet);
                fishing.Open(player, tackle, spot, content);
                return true;
            }
            if (atWater)
            {
                atWater = false;
                prompt.gameObject.SetActive(false);
            }
            if (!ReferenceEquals(nearest, target))
            {
                target = nearest;
                prompt.gameObject.SetActive(target);
                bubble.gameObject.SetActive(target);
                if (target)
                {
                    var entry = entries[(player.map.mapId, target.residentId)];
                    nearbyName.text = entry.name;
                    action.text = entry.shop && shopPrefab
                        ? (Application.isMobilePlatform ? "상점 열기" : "Space  상점")
                        : (Application.isMobilePlatform ? "대화하기" : "Space  대화");
                }
            }
            if (!target) return false;

            bool start = Keyboard.current?.spaceKey.wasPressedThisFrame == true;
            // 화면 가장자리의 주민과 버튼이 겹칠 때는 플레이어가 누른 버튼을 우선한다.
            if (!start && Pressed(out var point) && (!slots || !slots.Contains(point)))
            {
                Vector2 feet = ToScreen(target.VisualFeet);
                Vector2 offset = (point - feet) / scale;
                start = Hit(prompt, point) || Hit(bubble, point) ||
                    (Mathf.Abs(offset.x) <= 18 && offset.y >= -16 && offset.y <= 48) ||
                    (target.HasUmbrella && Mathf.Abs(offset.x) <= 24 && offset.y >= 36 && offset.y <= 68);
            }
            if (!start) return false;

            // 서버에 등록된 주민은 응답을 받은 한 사람만 대화창을 연다.
            if (player.Friends.Online && player.Friends.TryResident(player.map.mapId, target.residentId, out _))
            {
                talkSession = player.Friends;
                requestedAt = Time.unscaledTime;
                if (joystick) joystick.BlockInput(true);
                if (slots) slots.CancelInput();
                talkSession.Talk(player.CurrentPose(), target.residentId, false);
                return true;
            }
            return OpenConversation(player, slots);
        }

        bool OpenConversation(VillagePlayer player, VillageQuickSlots slots)
        {
            Vector2 toward = target.transform.position - player.transform.position;
            player.Face(toward);
            target.BeginTalk(-toward);
            // 조작부는 제자리에 두고 대화 전에 누르던 이동·조준·포션 입력만 끊는다.
            if (joystick) joystick.BlockInput(true);
            if (slots) slots.CancelInput();

            current = entries[(player.map.mapId, target.residentId)];
            // 대화를 시작할 때 한 번만 선택해 폭우가 그쳐도 다음 쪽에서 이야기가 바뀌지 않게 한다.
            activePages = target.Sheltering && current.stormPages is { Length: > 0 }
                ? current.stormPages : current.pages;
            speakerName.text = current.name;
            portrait.sprite = target.Portrait;
            prompt.gameObject.SetActive(false);
            bubble.gameObject.SetActive(false);
            if (current.shop && shopPrefab)
            {
                // 상점도 대화와 같은 입력 잠금을 사용한다. 처음 방문할 때만 장부를 만든다.
                if (!shop) shop = Instantiate(shopPrefab, transform, false);
                shop.Open(player.Inventory, safeArea, content);
            }
            else
            {
                panel.gameObject.SetActive(true);
                ShowPage(0);
            }
            return true;
        }

        VillageResident FindTarget(VillagePlayer player, VillageResident[] residents)
        {
            VillageResident nearest = null;
            float best = reach * reach;
            Vector2 origin = player.transform.position - player.map.transform.position;
            foreach (var npc in residents)
            {
                // 옥상이나 창밖에 보이는 거리의 주민은 현재 층의 대화 상대가 아니다.
                if (!npc || !npc.CanTalkOn(player.map)) continue;
                Vector2 delta = npc.TalkPoint - player.transform.position;
                float distance = delta.sqrMagnitude;
                if (distance > best || !entries.ContainsKey((player.map.mapId, npc.residentId))) continue;
                if (!VisibleAcrossTiles(player.map, origin, delta, npc.seated || npc.counterDepth > 0)) continue;
                best = distance;
                nearest = npc;
            }
            return nearest;
        }

        // 두 사람의 발을 잇는 선이 담장이나 막힌 대각선 모서리를 통과하면 말을 걸 수 없다.
        static bool VisibleAcrossTiles(VillageMap map, Vector2 start, Vector2 delta, bool seated)
        {
            var last = VillageMap.Cell(start);
            int steps = Mathf.CeilToInt(Mathf.Max(Mathf.Abs(delta.x), Mathf.Abs(delta.y)) * 4);
            for (int i = 1; i <= steps; i++)
            {
                var cell = VillageMap.Cell(start + delta * ((float)i / steps));
                if (cell == last) continue;
                // 평상 자체는 막힌 칸이다. 앉은 사람의 마지막 칸만 예외로 허용한다.
                if (map.IsBlocked(cell) && !(seated && cell == VillageMap.Cell(start + delta))) return false;
                if (last.x != cell.x && last.y != cell.y &&
                    map.IsBlocked(new Vector2Int(last.x, cell.y)) &&
                    map.IsBlocked(new Vector2Int(cell.x, last.y))) return false;
                last = cell;
            }
            return true;
        }

        // 픽셀 카메라가 렌더링 직전에 투영 행렬을 바꾸므로 터치와 말풍선에는
        // 조이스틱과 같은 게임 화면 영역과 배율을 사용한다.
        Vector2 ToScreen(Vector3 point) =>
            view.Viewport.center + (Vector2)(point - view.transform.position) * (view.DisplayScale * VillageMap.PixelsPerCell);

        readonly FishingLine[] guestLines = new FishingLine[FriendSession.Capacity];
        readonly Text[] catches = new Text[FriendSession.Capacity];
        readonly int[] displayedCatch = new int[FriendSession.Capacity];

        readonly FriendBadge[] friendBadges = new FriendBadge[FriendSession.Capacity];

        void ShowFriends(VillagePlayer owner)
        {
            var session = owner ? owner.Friends : null;
            for (int i = 0; i < guestLines.Length; ++i)
            {
                var guest = owner ? owner.Guest(i) : null;
                if (guest != null && guest.Visible)
                {
                    friendBadges[i] ??= new FriendBadge(safeArea, line.font);
                    friendBadges[i].Draw(ToScreen(guest.Feet), guest, session.Poses[i]);
                }
                else friendBadges[i]?.Hide();
                var state = session?.Lines[i] ?? default;
                bool sameMap = session != null && session.Online && i != session.Slot &&
                    session.Poses[i].map == owner.map.mapId;
                bool casting = sameMap && state.Active;
                bool landed = sameMap && state.phase == FriendSession.FishPhase.Caught;
                if (!casting) guestLines[i]?.Show(false);
                if (!landed && catches[i]) catches[i].gameObject.SetActive(false);
                if (!casting && !landed) continue;
                var point = session.Poses[i].point;
                var feet = ToScreen(owner.map.transform.position + (Vector3)point);
                if (casting)
                {
                    guestLines[i] ??= new FishingLine(safeArea, fishSheet, true);
                    guestLines[i].Show(true);
                    // 같은 수면을 노릴 때 내 찌와 터치 위치는 고정하고 친구의 찌만 옆으로 펼친다.
                    var delta = (VillageMap.Center(state.cell) - point) * VillageMap.PixelsPerCell;
                    int overlap = 0;
                    for (int j = 0; j < session.Lines.Length; ++j)
                    {
                        if (j >= i && j != session.Slot) continue;
                        var other = session.Lines[j];
                        if (session.Poses[j].map == owner.map.mapId && other.Active && other.cell == state.cell) overlap++;
                    }
                    if (overlap > 0) delta.x += (overlap % 2 == 1 ? 1 : -1) * ((overlap + 1) / 2) * 12;
                    guestLines[i].Draw(feet, delta, state.Age, state.wait, state.rise, state.cm, state.ice);
                    continue;
                }
                if (!catches[i])
                {
                    var label = new GameObject("Friend catch", typeof(RectTransform), typeof(Text), typeof(Outline)).GetComponent<Text>();
                    label.rectTransform.SetParent(safeArea, false);
                    label.rectTransform.SetAsFirstSibling();
                    label.rectTransform.sizeDelta = new Vector2(150, 25);
                    label.alignment = TextAnchor.MiddleCenter;
                    label.font = line.font;
                    label.fontSize = 15;
                    label.color = VillageInventory.Gold;
                    label.raycastTarget = false;
                    label.GetComponent<Outline>().effectColor = VillageInventory.Ink;
                    catches[i] = label;
                }
                var result = catches[i];
                int key = (state.species + 1) * 256 + state.cm;
                if (displayedCatch[i] != key)
                {
                    result.text = $"{Fishing.Species[state.species].name}  {state.cm} cm";
                    displayedCatch[i] = key;
                }
                result.gameObject.SetActive(true);
                result.rectTransform.position = feet + Vector2.up * (86 * scale);
            }
        }

        void LateUpdate()
        {
            ShowFriends(view && view.map ? view.map.LocalPlayer : null);
            if (FishingNow && view && view.map.LocalPlayer)
                fishing.DrawLine(ToScreen(view.map.LocalPlayer.transform.position));
            if (!target || !view || !view.map.LocalPlayer) return;
            if (shop && shop.gameObject.activeSelf) return;
            if (current != null && portrait.sprite != target.Portrait) portrait.sprite = target.Portrait;
            Vector2 feet = ToScreen(target.VisualFeet);
            if (current == null)
            {
                // 상대가 하리 바로 아래에 있으면 말풍선을 옆으로 옮겨 하리의 얼굴을 가리지 않는다.
                Vector2 delta = target.transform.position - view.map.LocalPlayer.transform.position;
                bool rain = target.HasUmbrella;
                bool beside = delta.y < 0 && Mathf.Abs(delta.x) < (rain ? 1.25f : 1);
                float side = rain ? 40 : 30;
                Vector2 offset = beside ? new Vector2(delta.x < 0 ? -side : side, 33) : new Vector2(0, rain ? 82 : 62);
                bubble.position = (Vector2)Vector2Int.RoundToInt(feet + offset * scale);
                return;
            }

            // 기본 위치는 키패드 바로 위다. 맵 경계에서 대화창에 얼굴이 가릴 때만 두 사람 위로 올린다.
            float playerY = ToScreen(view.map.LocalPlayer.transform.position).y;
            float lower = (Mathf.Min(feet.y, playerY) - visible.yMin) / scale;
            float height = panel.rect.height * panel.localScale.y;
            float y = content.yMin;
            if (lower + 20 < y + height)
            {
                float upper = (Mathf.Max(feet.y + (target.HasUmbrella ? 20 * scale : 0), playerY) - visible.yMin) / scale;
                y = Mathf.Clamp(upper + 56, content.yMin, content.yMax - height);
            }
            panel.anchoredPosition = Vector2.up * Mathf.Round(y);
        }

        void UpdatePage()
        {
            var keyboard = Keyboard.current;
            bool pressed = Pressed(out var point);
            if (shop && shop.gameObject.activeSelf)
            {
                switch (shop.HandleInput(keyboard, pressed, point))
                {
                    case VillageShop.Action.Talk:
                        shop.gameObject.SetActive(false);
                        panel.gameObject.SetActive(true);
                        ShowPage(0);
                        break;
                    case VillageShop.Action.Close:
                        Clear();
                        break;
                }
                return;
            }

            bool cancel = keyboard?.escapeKey.wasPressedThisFrame == true || (pressed && Hit(dismiss, point));
            bool next = keyboard?.spaceKey.wasPressedThisFrame == true || (pressed && Hit(panel, point));
            if (!cancel && !next) return;
            if (!cancel && page + 1 < activePages.Length) ShowPage(page + 1);
            else if (current.shop && shop)
            {
                // 상인의 일상 대화를 마치면 고른 상품과 수량이 그대로 남아 있는 장부로 돌아간다.
                panel.gameObject.SetActive(false);
                shop.gameObject.SetActive(true);
            }
            else Clear();
        }

        void ShowPage(int index)
        {
            page = index;
            line.text = activePages[page].Replace("{player}", view.map.LocalPlayer.characterName);
            pageLabel.text = $"{page + 1} / {activePages.Length}";
            string last = current.shop && shop ? "상점" : "마치기";
            string caption = page + 1 < activePages.Length ? "다음" : last;
            nextLabel.text = Application.isMobilePlatform ? caption : "Space  " + caption;
        }

        public void Clear()
        {
            talkSession?.Talk(default, 0, true);
            talkSession = null;
            tank?.Close();
            atBed = false;
            atTank = false;
            journal?.Close();
            fishing?.Close();
            atWater = false;
            arcade?.Close();
            atMachine = false;
            if (shop) shop.gameObject.SetActive(false);
            if (current != null && target) target.EndTalk();
            if (joystick) joystick.BlockInput(false);
            target = null;
            current = null;
            activePages = null;
            panel.gameObject.SetActive(false);
            prompt.gameObject.SetActive(false);
            bubble.gameObject.SetActive(false);
        }

        static bool Hit(RectTransform area, Vector2 point) =>
            RectTransformUtility.RectangleContainsScreenPoint(area, point);

        // 조이스틱을 누른 손가락과 별개로 새로 닿은 손가락만 한 번 처리한다.
        internal static bool Pressed(out Vector2 point)
        {
            var screen = Touchscreen.current;
            if (screen != null)
            {
                foreach (var touch in screen.touches)
                {
                    if (!touch.press.wasPressedThisFrame) continue;
                    point = touch.position.ReadValue();
                    return true;
                }
            }
            var mouse = Mouse.current;
            point = mouse != null ? mouse.position.ReadValue() : Vector2.zero;
            return mouse != null && mouse.leftButton.wasPressedThisFrame;
        }
    }
}
