using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.InputSystem.Controls;

namespace Beak.World
{
    // 플레이어는 칸 사이를 부드럽게 이동하고, 발이 닿는 타일을 기준으로 통행 여부를 판단한다.
    [RequireComponent(typeof(SpriteRenderer))]
    public sealed partial class VillagePlayer : MonoBehaviour
    {
        public VillageMap map;
        public VirtualJoystick joystick;
        public VillageDialogue dialoguePrefab;
        public VillageQuickSlots quickSlotsPrefab;
        public VillageInventory inventoryPrefab;
        public PlayerOutfit outfit = new();
        [UnityEngine.Serialization.FormerlySerializedAs("weapon")]
        [SerializeField] PlayerWeapon startingWeapon;
        public PlayerAttack attack = new();
        public bool Attacking => attack.Playing;
        internal bool Swaying => swayElapsed < PlayerOutfit.SwayDuration;
        internal bool HasSwayDirection => InputDirection(true) != Vector2.zero;
        [HideInInspector] public WoodiAppearance friendWoodi;
        public string characterName = "하리";
        [SerializeField] string inventoryId = "Hari";
        public PlayerInventory Inventory { get; private set; }
        public SpriteRenderer shadow;
        public Sprite[] idle;
        public Sprite[] walk;
        [Min(0)] public float speed = 200f;
        public bool InTransit => crossing != null || reviving || sleeping;
        internal bool InSafeZone => forest && forest.Safe(position);
        bool InCombatArea(Vector2 feet) => forest && !forest.Safe(feet);
        internal Vector2 Feet => position;
        public Vector2Int CurrentCell => VillageMap.Cell(position);
        internal Vector2Int LookCell => facing switch
        {
            Facing.Left => Vector2Int.left, Facing.Right => Vector2Int.right,
            Facing.Up => Vector2Int.down, _ => Vector2Int.up
        };

        const float Ppu = VillageMap.PixelsPerCell;
        const float Stride = 3f;
        const float SwayDistance = 1.5f, SwayInputWindow = .04f;
        Vector2 swayDirection;
        float swayElapsed = PlayerOutfit.SwayDuration, swayLaunch;
        int swayFrame = -1;
        bool swayBlocked;
        enum Facing { Up, Down, Left, Right }
        Facing facing = Facing.Down;
        int friendPose;
        SwayMotion friendSway;
        PlayerEquipment friendGear;
        SpriteRenderer body;
        VillageResident[] residents;
        Vector2 position;
        float walked, idleTime;
        VillageCamera view;
        VillageDialogue dialogue;
        VillageQuickSlots quickSlots;
        VillageInventory inventoryWindow;
        VillagePortal crossing;
        bool holdingStairs;
        int nearbyBuilding;
        ForestCombat forest;
        VillageBed bed;
        bool reviving, nearExit;
        int lostExperience;
        Vector2 approach;
        float elapsed;

        void Awake()
        {
            if (!map) { enabled = false; return; }
            if (Inventory == null && WoodiAppearance.Pending != null)
            {
                WoodiAppearance.Pending.Apply(this);
                WoodiAppearance.Pending = null;
                inventoryId = "Woodi";
            }
            if (Inventory == null)
            {
                Inventory = new PlayerInventory(inventoryId, startingWeapon);
                Friends.LoadSettings();
            }
            Friends.Bag = Inventory;
            Inventory.Session = Friends;
            Friends.GetPose = CurrentPose;
            Friends.CombatEvent = OnServerCombat;
            Friends.BoxingHit = (targetId, code) =>
            {
                if (forest) forest.QueueBoxingHit(targetId, code);
            };
            VillageClock.Offset = Inventory.SleepOffset;
            bed = map.GetComponentInChildren<VillageBed>(true);
            forest = map.GetComponent<ForestCombat>();
            body = GetComponent<SpriteRenderer>();
            outfit.Initialize(body, shadow);
            attack.InitializeAudio(gameObject);
            residents = map.GetComponentsInChildren<VillageResident>(true);
            // 맵마다 월드 좌표상의 위치가 달라 이동과 충돌은 현재 맵의 원점을 기준으로 계산한다.
            position = transform.position - map.transform.position;
            view = joystick ? joystick.GetComponentInParent<VillageCamera>() : Camera.main?.GetComponent<VillageCamera>();
            if (view) view.SetCalendar(Inventory.SummerStart, inventoryId);
            if (view && dialoguePrefab)
            {
                // 층을 바꿀 때 하리의 부모가 바뀌어도 대화창은 화면 좌표를 유지한다.
                dialogue = Instantiate(dialoguePrefab);
                dialogue.Initialize(view, joystick);
                if (quickSlotsPrefab)
                {
                    quickSlots = Instantiate(quickSlotsPrefab, dialogue.safeArea, false);
                    quickSlots.Initialize(this, view);
                    if (inventoryPrefab)
                    {
                        inventoryWindow = Instantiate(inventoryPrefab, dialogue.safeArea, false);
                        inventoryWindow.Initialize(this, dialogue, quickSlots);
                    }
                }
            }
        }

        void OnEnable()
        {
            if (map) map.LocalPlayer = this;
        }

        void OnDisable()
        {
            SavePosition(true);
            if (sleeping && bed && map) LeaveBed();
            if (map && map.LocalPlayer == this) map.LocalPlayer = null;
            StopActions();
            if (body) body.color = Color.white;
            if (inventoryWindow)
            {
                inventoryWindow.Close();
                inventoryWindow.ShowButtons(false);
            }
            if (dialogue) dialogue.Clear();
            if (quickSlots) quickSlots.gameObject.SetActive(false);
        }

        void OnDestroy()
        {
            DisposeFriends();
            if (outfit.woodiIcons) WoodiAppearance.Release(this);
            attack.Dispose();
            outfit.Dispose();
            if (dialogue) Destroy(dialogue.gameObject);
        }

        Vector2 InputDirection(bool sway = false)
        {
            // 스웨이 때는 조이스틱 중앙을 누르고 있어도 방향키를 읽고, 한 프레임 안에 뗀 짧은 입력도 받는다.
            bool held = joystick && joystick.Held;
            var stick = held ? joystick.Value : Vector2.zero;
            if (!sway && held) return stick;
            var keys = Keyboard.current;
            if (keys == null) return stick;
            bool Pressed(KeyControl key) => key.isPressed || (sway && key.wasPressedThisFrame);
            Vector2 direction = Vector2.zero;
            if (Pressed(keys.wKey) || Pressed(keys.upArrowKey)) direction.y++;
            if (Pressed(keys.sKey) || Pressed(keys.downArrowKey)) direction.y--;
            if (Pressed(keys.aKey) || Pressed(keys.leftArrowKey)) direction.x--;
            if (Pressed(keys.dKey) || Pressed(keys.rightArrowKey)) direction.x++;
            return direction == Vector2.zero ? stick : direction.normalized;
        }

        internal bool Storming => view && view.Climate.weather == Weather.Storm;
        internal bool Frozen { get; private set; }

        // 해빙과 디버그 이동 모두 주민과 몬스터가 없는 가까운 땅을 찾는다.
        bool FindLanding(Vector2Int requested)
        {
            int best = int.MaxValue;
            for (int y = 0; y < map.size.y; y++)
            for (int x = 0; x < map.size.x; x++)
            {
                var cell = new Vector2Int(x, y);
                int distance = (cell - requested).sqrMagnitude;
                if (distance < best && CanStand(VillageMap.Center(cell)))
                {
                    position = VillageMap.Center(cell);
                    best = distance;
                }
            }
            return best != int.MaxValue;
        }

        void Update()
        {
            if (!Swaying) swayFrame = -1;
            bool wasFrozen = Frozen;
            Frozen = view && view.Climate.season == Season.Winter;
            // 카메라가 오늘의 계절을 계산한 뒤 복원해야 겨울 호수를 통행 가능한 땅으로 판정한다.
            if (!positionReady) RestorePosition();
            TickFriends();
            if (forest) forest.Sync(Friends, Mathf.Min(.1f, Time.deltaTime));
            if (wasFrozen && !Frozen && !InTransit && !ClearFootprint(position))
            {
                if (dialogue) dialogue.Clear();
                FindLanding(CurrentCell);
                if (quickSlots) quickSlots.Notice("얼음이 녹아 물가로 이동했어요.");
            }

            if (sleeping)
            {
                StopActions();
                UpdateSleep();
                return;
            }
            if (reviving || (Inventory.Available && Inventory.HP == 0))
            {
                UpdateRevival();
                return;
            }
            // 대화를 끝낸 입력이 같은 프레임에 이동이나 출입까지 일으키지 않게 한다.
            if (dialogue) dialogue.Layout(quickSlots);
            bool editing = quickSlots && quickSlots.Editing;
            // 소지품과 대화 중 한 창만 입력을 받는다. 닫는 프레임도 해당 창에서 끝낸다.
            bool interacting = false;
            var mini = quickSlots ? quickSlots.MiniMap : null;
            bool alreadyReading = mini && mini.Expanded;
            bool reading = mini && !crossing && !editing && dialogue && mini.Poll();
            if (reading)
            {
                if (!alreadyReading)
                {
                    dialogue.Clear();
                    quickSlots.CancelInput();
                }
                interacting = true;
            }
            else if (!crossing && !editing && dialogue)
            {
                bool usingInventory = !dialogue.Busy && inventoryWindow && inventoryWindow.Poll();
                interacting = usingInventory || dialogue.Interact(this, residents, quickSlots);
                if (sleeping) return;
            }
            // 같은 프레임에 명중 시점과 스웨이가 겹치면 성공한 스웨이가 먼저 공격 예약을 지운다.
            bool swayPressed = quickSlots && !crossing && !interacting && !editing && quickSlots.PollSway();
            attack.Tick(this, forest);
            if (quickSlots)
            {
                // 대화·거래 중에는 표시와 입력을 분리한다. 대화를 닫은 입력도 슬롯에 전달하지 않는다.
                bool show = !crossing;
                if (quickSlots.gameObject.activeSelf != show) quickSlots.gameObject.SetActive(show);
                if (show && !interacting)
                {
                    if (!swayPressed) quickSlots.Poll();
                    if (!editing && quickSlots.Editing) dialogue.Clear();
                    interacting = editing || quickSlots.Editing;
                }
            }
            // 포션은 이동 중에도 쓸 수 있다. 공격은 마지막 프레임까지 선택한 방향을 유지한다.
            if (interacting) StopActions();
            Vector2 input = interacting || Attacking || Swaying ? Vector2.zero : InputDirection();
            if (!crossing && input.y <= 0) holdingStairs = false;
            Vector2 start = position;
            if (crossing) UpdateCrossing();
            else if (Swaying) TickSway();
            else if (input.sqrMagnitude > 0)
            {
                Face(input);
                float distanceScale = speed / Ppu * Mathf.Min(.1f, Time.deltaTime);
#if UNITY_EDITOR
                distanceScale *= DebugSpeed;
#endif
                Move(input * distanceScale);
                VillagePortal nearby = null;
                // 진입을 시작한 위치를 저장해 현재 위치에서 문턱까지 부드럽게 이동한다.
                foreach (var portal in map.passages)
                {
                    float distanceSq = ((Vector2)portal.transform.localPosition - position).sqrMagnitude;
                    if (portal.direction.x != 0 && distanceSq <= (VillageMap.IsCliffHome(portal.destinationMap) ? 4 : 36))
                        nearby = portal;
                    if (portal.direction.y != 0 && portal.arrival && distanceSq <= 4) nearby = portal;
                    // 학교 양쪽 층의 계단은 같은 위치에서 위로 진입하므로 누른 채로 왕복하지 않게 한다.
                    if (holdingStairs && portal.direction.y > 0) continue;
                    if (!portal.Accepts(position, input) || OccupiedByFriend(portal.transform.localPosition)) continue;
                    if (dialogue) dialogue.Clear();
                    if (quickSlots) quickSlots.gameObject.SetActive(false);
                    StopActions();
                    crossing = portal;
                    approach = position;
                    elapsed = 0;
                    Face(portal.direction);
                    break;
                }
                // 길목에 처음 들어올 때만 기존 알림 칸을 써서 진행 방향을 알려 준다.
                if (quickSlots && !crossing)
                {
                    if (nearby && VillageMap.IsCliffHome(nearby.destinationMap))
                    {
                        if (nearby.destinationMap != nearbyBuilding)
                            quickSlots.Notice((nearby.direction.x < 0 ? "← " : "↑ ") + nearby.arrival.area.displayName);
                    }
                    else if (nearby && nearby.direction.y != 0 && nearby.destinationMap != nearbyBuilding)
                    {
                        string place = nearby.arrival.area.displayName;
                        if (!string.IsNullOrEmpty(place))
                            quickSlots.Notice(nearby.direction.y > 0 ? "↑ " + place : "↓ " + place);
                    }
                    else if (nearby && !nearExit && nearby.direction.x != 0)
                    {
                        string place = nearby.destinationMap switch
                        {
                            VillageMap.NeutiVillage => "느티나무 마을",
                            VillageMap.Street => "절벽마을",
                            _ => "숲으로 가는 길"
                        };
                        quickSlots.Notice(nearby.direction.x < 0 ? "← " + place : place + " →");
                    }
                    else if (forest && forest.Safe(start) != forest.Safe(position))
                        quickSlots.Notice(forest.Safe(position) ? "안전 지대" : "전투 지역");
                }
                nearExit = nearby != null;
                nearbyBuilding = nearby ? nearby.destinationMap : 0;
            }
            if (inventoryWindow) inventoryWindow.ShowButtons(!crossing && !interacting);
            if (mini)
            {
                if (!crossing && (!interacting || mini.Expanded)) mini.Show(this, residents, forest, dialogue.Content);
                else mini.Hide();
            }
            Friends.Fighting = forest && !crossing && !interacting && Inventory.HP > 0;
            // 수첩과 슬롯 편집 중에는 화면 뒤에서 닭이 공격하지 않게 한다.
            if (forest && !crossing && !interacting)
                forest.Tick(this, position, Mathf.Min(Time.deltaTime, .1f));
            float distance = crossing ? 0 : Vector2.Distance(start, position);
            Draw(distance);
        }

        SwayMotion SwayPose()
        {
            // 대각선은 이동 벡터를 그대로 두고 그림만 시선에 대한 좌우 피하기로 고른다.
            Vector2 look = PlayerAttack.Direction((int)facing);
            float forward = Vector2.Dot(look, swayDirection);
            float left = look.x * swayDirection.y - look.y * swayDirection.x;
            if (Mathf.Abs(left) > 0 && Mathf.Abs(left) >= Mathf.Abs(forward))
                return left > 0 ? SwayMotion.Left : SwayMotion.Right;
            return forward > 0 ? SwayMotion.Forward : SwayMotion.Back;
        }

        void Draw(float distance, bool resting = false)
        {
            var gear = Inventory.Equipment;
            if (resting || (dialogue && dialogue.FishingNow)) gear.weapon = Gear.None;
            Sprite guard = null;
            friendSway = SwayMotion.None;
            int column;
            if (resting)
            {
                column = 3;
                body.sprite = idle[(int)Facing.Down * 5 + column];
            }
            else if (Attacking)
            {
                walked = idleTime = 0;
                body.sprite = attack.Pose(outfit, out column);
            }
            else
            {
                bool walking = distance > 0;
                if (swayFrame >= 0 && !InTransit && gear.weapon == Gear.Gloves)
                {
                    walked = idleTime = 0;
                    walking = false;
                    friendSway = SwayPose();
                    column = swayFrame;
                }
                else if (walking)
                {
                    // 세 칸을 걸을 때마다 8프레임을 한 번 재생해 이동 속도가 달라져도 보폭을 일정하게 유지한다.
                    walked = (walked + distance) % Stride;
                    idleTime = 0;
                    column = PlayerOutfit.Walk + Mathf.Min(7, (int)(walked * 8 / Stride));
                }
                else
                {
                    walked = 0;
                    idleTime = (idleTime + Time.deltaTime) % .8f;
                    column = Mathf.Min(4, (int)(idleTime / .16f));
                }
                bool inCombat = !InTransit && Inventory.HP > 0 && InCombatArea(position);
                guard = outfit.GuardBody(inCombat, gear.weapon, (int)facing, ref column, friendSway);
                body.sprite = guard ?? (walking ? walk[(int)facing * 8 + column - PlayerOutfit.Walk]
                                                : idle[(int)facing * 5 + column]);
            }
            // 화면에 그릴 위치만 픽셀 단위로 반올림해 한 픽셀보다 작은 이동량도 누적한다.
            Vector2 visual = Attacking && !resting ? position + attack.Offset : position;
            Vector2 pixel = (Vector2)Vector2Int.RoundToInt(visual * Ppu) / Ppu;
            transform.position = map.transform.position + (Vector3)pixel + (resting ? Vector3.up * (2 / Ppu) : Vector3.zero);
            int order = VillageMap.ActorOrder(pixel.y);
            body.color = Inventory.Dodging ? new Color(.72f, 1, 1, .65f) : Color.white;
            friendPose = friendSway == SwayMotion.None ? column : swayFrame;
            friendGear = gear;
            outfit.Draw(gear, (int)facing, column, order, body.color, guard);
        }

        internal void StartAttack(Skill skill, Vector2 direction)
        {
            if (direction == Vector2.zero) direction = InputDirection();
            if (direction != Vector2.zero) Face(direction);
            attack.Start(this, skill, (int)facing);
        }

        void StopActions()
        {
            attack.Stop();
            outfit.ClearSwayTrail();
            swayElapsed = PlayerOutfit.SwayDuration;
            swayFrame = -1;
        }

        internal void StartSway()
        {
            // MP와 재사용 시간을 확인한 뒤에만 현재 공격과 예약한 오른손을 함께 끊는다.
            attack.Stop();
            Vector2 input = InputDirection(true);
            swayDirection = input == Vector2.zero ? -PlayerAttack.Direction((int)facing) : input.normalized;
            swayLaunch = input == Vector2.zero ? SwayInputWindow : 0;
            swayElapsed = 0;
            swayFrame = 0;
            swayBlocked = false;
            outfit.BeginSwayTrail();
        }

        void TickSway()
        {
            const float duration = PlayerOutfit.SwayDuration;
            const int frames = PlayerOutfit.SwayFrames;
            float before = swayElapsed;
            swayElapsed = Mathf.Min(duration, before + Time.deltaTime);
            swayFrame = before == 0 ? 0 : swayElapsed >= duration ? frames - 1 : (int)(before * frames / duration);
            if (swayBlocked) return;

            // 무입력 시작일 때만 준비 동작 중에 살짝 늦게 들어온 방향을 받는다. 움직인 뒤에는 반전하지 않는다.
            if (before < swayLaunch)
            {
                Vector2 input = InputDirection(true);
                if (input != Vector2.zero)
                {
                    swayDirection = input.normalized;
                    swayLaunch = before;
                }
                else if (swayElapsed <= swayLaunch) return;
            }

            // 처음에 빠르게 빠지고 끝에서 감속한다. 누적 거리 차를 써서 프레임 간격과 무관하게 이동 거리를 유지한다.
            float from = Mathf.Min(1, (duration - before) / (duration - swayLaunch));
            float to = (duration - swayElapsed) / (duration - swayLaunch);
            float travel = SwayDistance * (from * from - to * to);
            int steps = Mathf.CeilToInt(travel * Ppu);
            for (int i = 0; i < steps; i++)
            {
                Vector2 next = position + swayDirection * (travel / steps);
                if (!CanStand(next, moving: true))
                {
                    // 벽을 따라 미끄러지지 않고 그 자리에서 회피 자세만 마무리한다.
                    swayBlocked = true;
                    return;
                }
                position = next;
            }
        }

        internal void RewardKill()
        {
            int level = Inventory.Level, gold = Inventory.Money;
            if (!Inventory.TryDefeatMonster())
            {
                if (quickSlots) quickSlots.Notice("처치 보상을 저장하지 못했어요.");
                return;
            }
            if (!quickSlots) return;
            string gain = $"경험치 +{PlayerInventory.KillExperience}   +{Inventory.Money - gold}원";
            quickSlots.Notice(level < Inventory.Level ? $"레벨 {Inventory.Level} 달성!   {gain}" : gain);
        }

        internal void ShowHit(Vector2 feet, int damage, bool incoming)
        {
            if (damage > 0) attack.PlayHit(incoming);
            if (quickSlots) quickSlots.ShowHit((Vector2)map.transform.position + feet, damage, incoming);
        }

        void UpdateRevival()
        {
            if (!reviving)
            {
                if (!bed)
                {
                    Debug.LogError("옥탑방의 부활 침대를 확인하세요.", this);
                    enabled = false;
                    return;
                }
                reviving = true;
                elapsed = 0;
                crossing = null;
                StopActions();
                if (inventoryWindow) { inventoryWindow.Close(); inventoryWindow.ShowButtons(false); }
                if (dialogue) dialogue.Clear();
                if (quickSlots) quickSlots.gameObject.SetActive(false);
                if (joystick) joystick.BlockInput(true);
            }
            elapsed += Mathf.Min(.05f, Time.deltaTime);
            if (Inventory.HP == 0 && elapsed >= .35f)
            {
                if (!Inventory.TryRevive(out lostExperience, visitingWorld))
                {
                    Debug.LogError("부활 기록을 저장할 수 없습니다.", this);
                    enabled = false;
                    return;
                }
                Enter(bed.Room, bed.Cell, Vector2.down);
                shadow.enabled = false;
                bed.Cover(true);
            }
            Fade(1 - Mathf.Clamp01(Mathf.Abs(elapsed - .35f) / .32f));
            if (elapsed >= 1.8f)
            {
                bed.Cover(false);
                position = VillageMap.Center(bed.Bedside());
                if (OccupiedByFriend(position)) FindLanding(CurrentCell);
                shadow.enabled = true;
                reviving = false;
                if (joystick) joystick.BlockInput(false);
                if (quickSlots)
                {
                    quickSlots.gameObject.SetActive(true);
                    quickSlots.Notice(lostExperience > 0 ? $"옥탑방에서 부활   경험치 -{lostExperience}" : "옥탑방에서 부활했어요.");
                }
            }
            Draw(0, reviving && Inventory.HP > 0);
        }

#if UNITY_EDITOR
        // 전투 연습장에서는 본편 저장을 읽기 전에 별도 가방을 준비하고 온라인 메뉴를 열지 않는다.
        internal void PreparePractice()
        {
            inventoryId = "CombatTest";
            Inventory = new PlayerInventory(inventoryId, PlayerWeapon.Gloves, temporary: true);
            inventoryPrefab = null;
        }

        internal void PracticeNotice(string text)
        {
            if (quickSlots) quickSlots.Notice(text);
        }

        // 마을에서도 재생 모드로 전투 후 수치 변화를 시험할 수 있다.
        [ContextMenu("플레이 중 테스트/경험치 10 획득")]
        void TestExperience()
        {
            if (Application.isPlaying && Inventory != null) Inventory.TryGainExperience(10);
        }

        [ContextMenu("플레이 중 테스트/체력 35 피해")]
        void TestHit()
        {
            if (Application.isPlaying && Inventory != null) Inventory.TryTakeDamage(35);
        }
#endif

        void UpdateCrossing()
        {
            // 옥탑방 문은 0.33초에 다 열리고 0.42초에 맵이 바뀐다.
            // 도착한 쪽 문은 0.6초부터 0.9초까지 닫힌다. 계단에서는 화면만 잠시 어두워진다.
            float swap = crossing.door ? .42f : .16f;
            float end = crossing.door ? .9f : .34f;
            elapsed += Mathf.Min(.05f, Time.deltaTime);
            if (map == crossing.area)
            {
                position = Vector2.Lerp(approach, crossing.transform.localPosition, elapsed / .12f);
                crossing.ShowDoor(elapsed / .33f);
                if (elapsed >= swap)
                {
                    crossing.ShowDoor(0);
                    Enter(crossing.arrival.area, crossing.destinationCell, -crossing.arrival.direction);
                    // 서버는 도착 칸을 직접 배정한다. 직접 연결은 단말에서 빈 칸을 찾는다.
                    if (!Friends.Online && OccupiedByFriend(position)) FindLanding(CurrentCell);
                    elapsed = swap;
                }
            }
            if (map != crossing.area)
                crossing.arrival.ShowDoor((end - elapsed) / .30f);

            // 맵이 바뀌는 순간 화면을 가장 어둡게 해 위치와 카메라가 바뀌는 장면을 가린다.
            Fade(1 - Mathf.Clamp01(Mathf.Abs(elapsed - swap) / .14f));
            if (elapsed >= end)
            {
                holdingStairs = crossing.direction.y > 0 && crossing.arrival.direction.y > 0;
                crossing = null;
                if (quickSlots && (forest || !string.IsNullOrEmpty(map.displayName)))
                {
                    quickSlots.gameObject.SetActive(true);
                    quickSlots.Notice(forest ? "숲   ·   입구는 안전해요" : map.displayName);
                }
            }
        }

        void Fade(float strength)
        {
            var tint = map.fade.color;
            tint.a = strength;
            map.fade.color = tint;
            map.fade.enabled = strength > 0;
        }

        void Enter(VillageMap next, Vector2Int cell, Vector2 direction)
        {
            StopActions();
            var previous = map;
            previous.LocalPlayer = null;
            nearbyBuilding = previous.mapId;
            previous.fade.enabled = false;
            map = next;
            nearExit = previous.mapId == VillageMap.Forest || next.mapId == VillageMap.Forest;
            forest = map.GetComponent<ForestCombat>();
            map.SetCurrent(true);
            // 옥상과 옥탑방은 거리 위에 그리는 별도 그룹이므로 플레이어도 도착한 층의 그룹에 넣는다.
            transform.SetParent(map.mapId == VillageMap.Street ? null : map.transform, false);
            if (previous != map) previous.SetCurrent(false);
            position = VillageMap.Center(cell);
            Face(direction);
            walked = idleTime = 0;
            map.LocalPlayer = this;
            residents = map.GetComponentsInChildren<VillageResident>();
            if (view) view.Follow(map);
        }

        internal void Face(Vector2 direction)
        {
            // 대각선 근처에서는 기존 방향을 우선해 작은 손 떨림에도 캐릭터가 좌우와 상하를 번갈아 보지 않게 한다.
            float threshold = facing == Facing.Up || facing == Facing.Down ? 1.12f : .89f;
            if (Mathf.Abs(direction.x) > Mathf.Abs(direction.y) * threshold)
                facing = direction.x < 0 ? Facing.Left : Facing.Right;
            else facing = direction.y > 0 ? Facing.Up : Facing.Down;
        }

        void Move(Vector2 delta)
        {
            // 한 프레임에 멀리 움직여도 모서리를 뚫지 않도록 각 축에서 최대 한 픽셀씩 나눠 검사한다.
            int count = Mathf.Max(1, Mathf.CeilToInt(Mathf.Max(Mathf.Abs(delta.x), Mathf.Abs(delta.y)) * Ppu));
            Vector2 step = delta / count;
            for (int i = 0; i < count; ++i)
            {
                Vector2 origin = position;
                Vector2 next = position;
                // 가로와 세로를 따로 검사해 한쪽이 막혀도 벽을 따라 움직일 수 있게 한다.
                next.x += step.x;
                if (step.x != 0 && CanStand(next, moving: true)) position.x = next.x;
                next = position;
                next.y += step.y;
                if (step.y != 0 && CanStand(next, moving: true)) position.y = next.y;
                if (position == origin && (step.x == 0 || step.y == 0)) GuideIntoGap(step);
#if UNITY_EDITOR
                // 고배속에서 한 프레임에 문턱을 통째로 건너뛰지 않게 진입 가능한 첫 위치에서 멈춘다.
                if (DebugSpeed > 1 && position != origin && DebugAtDoor(delta)) break;
#endif
            }
        }

        void GuideIntoGap(Vector2 step)
        {
            // 한 칸짜리 통로를 향해 직진하다 한쪽 발이 모서리에 걸리면 통로 중앙 쪽으로 비켜선다.
            // 이때도 한 번에 움직일 수 있는 거리 안에서만 위치를 보정한다.
            bool vertical = step.x == 0;
            var side = vertical ? Vector2Int.right : Vector2Int.up;
            var front = position + step + step.normalized * ((vertical ? 8 : 10) / Ppu);
            var cell = VillageMap.Cell(front);
            if (map.BlocksFoot(cell, Frozen) || !map.BlocksFoot(cell + side, Frozen) || !map.BlocksFoot(cell - side, Frozen)) return;
            Vector2 gap = VillageMap.Center(cell) - position;
            float offset = vertical ? gap.x : gap.y;
            Vector2 next = position + (Vector2)side * Mathf.Clamp(offset, -step.magnitude, step.magnitude);
            if (CanStand(next, moving: true)) position = next;
        }

        bool ClearFootprint(Vector2 point)
        {
            // 발 주변 20×16픽셀만 검사해 상체는 나무나 담장 뒤로 지나갈 수 있게 한다.
            // 경계에 닿기만 한 이웃 타일은 제외하도록 네 모서리를 조금씩 안쪽으로 잡는다.
            const float x = 10 / Ppu - .0001f, y = 8 / Ppu - .0001f;
            if (map.BlocksFoot(VillageMap.Cell(point + new Vector2(-x, -y)), Frozen) ||
                map.BlocksFoot(VillageMap.Cell(point + new Vector2( x, -y)), Frozen) ||
                map.BlocksFoot(VillageMap.Cell(point + new Vector2(-x,  y)), Frozen) ||
                map.BlocksFoot(VillageMap.Cell(point + new Vector2( x,  y)), Frozen)) return false;
            return true;
        }

        bool CanStand(Vector2 point, bool moving = false)
        {
#if UNITY_EDITOR
            if (DebugNoClip) return point.x >= .3125f && point.x <= map.size.x - .3125f &&
                point.y <= -.25f && point.y >= -map.size.y + .25f;
#endif
            if (!ClearFootprint(point) || OccupiedByFriend(point, moving)) return false;
            foreach (var npc in residents)
                if (npc && npc.Present && (Overlap(point, npc.transform.localPosition) ||
                    npc.Sleeping && Overlap(point, (Vector2)npc.transform.localPosition + Vector2.up))) return false;
            return !forest || !forest.Blocks(point);
        }

        // 주민과 플레이어가 서로 같은 거리에서 멈추도록 양쪽에서 이 판정을 공유한다.
        static bool Overlap(Vector2 a, Vector2 b) =>
            Mathf.Abs(a.x - b.x) < 30 / Ppu && Mathf.Abs(a.y - b.y) < 1f;

        public bool Occupies(Vector2 point) => Overlap(position, point);

#if UNITY_EDITOR
        public int DebugSpeed { get; set; } = 1;
        public bool DebugNoClip { get; private set; }
        public bool DebugReady => !InTransit && Inventory != null && Inventory.HP > 0;
        public VillageCamera DebugCamera => view;

        bool DebugAtDoor(Vector2 input)
        {
            foreach (var door in map.passages)
                if ((!holdingStairs || door.direction.y <= 0) && door.Accepts(position, input)) return true;
            return false;
        }

        public void DebugCollision(bool ignore)
        {
            if (!DebugReady || DebugNoClip == ignore) return;
            DebugNoClip = ignore;
            if (!ignore && !CanStand(position)) DebugTeleport(map, CurrentCell);
        }

        public bool DebugTeleport(VillageMap destination, Vector2Int requested)
        {
            if (!DebugReady || !destination || (uint)requested.x >= destination.size.x ||
                (uint)requested.y >= destination.size.y) return false;
            if (!destination.gameObject.scene.IsValid()) destination = ResolveMap(destination.mapId);
            if (!destination) return false;
            PrepareResidents(destination);
            StopActions();
            if (inventoryWindow) inventoryWindow.Close();
            if (dialogue) dialogue.Clear();
            if (quickSlots) quickSlots.gameObject.SetActive(false);
            holdingStairs = false;
            Enter(destination, requested, Vector2.down);
            // 벽, 가구, 잠자는 주민이나 몬스터와 겹치면 가까운 빈 칸으로 보정한다.
            if (!CanStand(position)) FindLanding(requested);
            if (quickSlots) quickSlots.gameObject.SetActive(true);
            Draw(0);
            return true;
        }
#endif
    }
}
