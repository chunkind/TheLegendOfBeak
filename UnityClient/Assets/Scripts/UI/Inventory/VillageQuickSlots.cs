using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.InputSystem.Controls;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed class VillageQuickSlots : MonoBehaviour
    {
        [System.Serializable]
        public class Button
        {
            public RectTransform area;
            public RawImage icon;
            public GameObject empty, shortcut;
            public Image shade;
            public Text quantity, timer;
            [System.NonSerialized] public int seconds;
        }

        public GameObject controls;
        public RectTransform status, itemTray, skillTray;
        public Image hpFill, mpFill;
        public Text hpText, mpText, message, direction;
        public Button[] buttons;
        public QuickSlotPicker picker;
        public Texture2D itemSheet, skillSheet, attackSheet;
        public Texture2D mapFrame;
        internal VillageMiniMap MiniMap { get; private set; }

        const int Count = PlayerInventory.SlotCount;
        const int Basic = Count * 2;
        const float HoldDelay = .45f, AimDistance = 14f;
        static readonly Key[] Keys = { Key.Digit1, Key.Digit2, Key.Digit3, Key.Digit4,
                                       Key.J, Key.K, Key.L, Key.Semicolon, Key.Space };
        static readonly Color Dim = new Color(.6f, .6f, .65f, .7f);
        static readonly Color Cream = new Color32(255, 240, 191, 255);
        static readonly Color Gold = new Color32(255, 213, 123, 255);
        static readonly Color Blue = new Color32(134, 196, 198, 255);

        VillagePlayer player;
        VillageCamera view;
        Text clock;
        int lastMinute = -1;
        int lastForecast = -1;
        PlayerInventory bag;
        TouchControl touch;
        Mouse mouse;
        Vector2 origin, aim;
        int finger, held = -1, revision = -1, noticeRevision;
        bool dragged, restoreStick, chainedPress;
        double downAt, hideAt;
        HitLabel incomingHit;
        readonly HitLabel[] outgoingHits = new HitLabel[3];
        int hitIndex;
        public bool Editing => picker && picker.gameObject.activeSelf;

        // 두 묶음은 안전 영역 아래쪽, 상태창은 위쪽을 기준으로 배치한다.
        internal float ControlTop => Mathf.Max(Top(itemTray), Top(skillTray));
        internal float StatusHeight => -status.anchoredPosition.y + (50 - status.rect.yMin) * status.localScale.y;
        static float Top(RectTransform tray) => tray.anchoredPosition.y + tray.rect.yMax * tray.localScale.y;

        public void Initialize(VillagePlayer owner, VillageCamera cameraView)
        {
            player = owner;
            view = cameraView;
            bag = owner.Inventory;
            MiniMap = VillageMiniMap.Create(controls.transform, mapFrame, hpText.font);
            var stamp = new GameObject("Time", typeof(RectTransform)).AddComponent<Image>();
            var rect = stamp.rectTransform;
            rect.SetParent(status, false);
            rect.anchorMin = rect.anchorMax = rect.pivot = Vector2.zero;
            rect.sizeDelta = new Vector2(140, 44);
            rect.anchoredPosition = new Vector2(0, -47);
            stamp.color = new Color32(38, 31, 41, 222);
            stamp.raycastTarget = false;
            clock = new GameObject("Clock", typeof(RectTransform)).AddComponent<Text>();
            clock.rectTransform.SetParent(rect, false);
            clock.rectTransform.sizeDelta = rect.sizeDelta;
            clock.font = hpText.font;
            clock.fontSize = 16;
            clock.alignment = TextAnchor.MiddleCenter;
            clock.raycastTarget = false;
            foreach (var button in buttons)
                if (button.shortcut) button.shortcut.SetActive(!Application.isMobilePlatform);
            picker.gameObject.SetActive(false);
            controls.SetActive(true);
            Fit();
            Refresh();
        }

        void OnRectTransformDimensionsChange()
        {
            if (player) Fit();
        }

        void Fit()
        {
            // 조이스틱 쪽으로 버튼이 밀려오지 않도록 좁은 안전 영역에서만 두 묶음을 줄인다.
            float width = ((RectTransform)transform).rect.width;
            float fit = Mathf.Clamp(width / 374f, .65f, 1f);
            itemTray.localScale = skillTray.localScale = Vector3.one * fit;
        }

        void OnDisable()
        {
            if (MiniMap) MiniMap.Hide();
            CancelInput();
            incomingHit?.Hide();
            foreach (var hit in outgoingHits) hit?.Hide();
            if (Editing) ClosePicker();
        }

        internal void CancelInput()
        {
            Cancel();
            if (message) message.transform.parent.gameObject.SetActive(false);
        }

        void OnApplicationPause(bool paused) { if (paused) Cancel(); }
        void OnApplicationFocus(bool focused) { if (!focused) Cancel(); }

        void Cancel()
        {
            if (held >= 0)
            {
                buttons[held].icon.rectTransform.localScale = Vector3.one;
                held = -1;
            }
            touch = null;
            mouse = null;
            aim = Vector2.zero;
            chainedPress = false;
            dragged = false;
            if (direction) direction.enabled = false;
        }

        int Hit(Vector2 point)
        {
            for (int i = 0; i < buttons.Length; i++)
                if (RectTransformUtility.RectangleContainsScreenPoint(buttons[i].area, point)) return i;
            return -1;
        }

        internal static Key SkillKey(int slot) => Keys[Count + slot];

        internal int HitSkillSlot(Vector2 point)
        {
            int index = Hit(point);
            return index >= Count && index < Basic ? index - Count : -1;
        }

        internal bool HitAttack(Vector2 point) => isActiveAndEnabled && Hit(point) == Basic;

        public bool Contains(Vector2 point) => isActiveAndEnabled && Hit(point) >= 0;

        bool Begin(Vector2 point)
        {
            int index = Hit(point);
            if (index < 0) return false;
            held = index;
            origin = point;
            downAt = Time.unscaledTimeAsDouble;
            // 첫 입력은 조준을 마치고 손을 뗄 때, 후속타는 짧은 입력 시간을 위해 누른 순간에 받는다.
            chainedPress = index >= Count && player.attack.TryFollowUp(player, SkillAt(index));
            // 눌림 효과가 터치 판정 범위까지 줄이지 않도록 아이콘만 움직인다.
            buttons[index].icon.rectTransform.localScale = Vector3.one * .94f;
            return true;
        }

        bool CapturePress()
        {
            // 조이스틱에 닿은 첫 손가락을 건너뛰고 슬롯에서 시작한 접촉만 추적한다.
            if (Touchscreen.current != null)
            {
                foreach (var slot in Touchscreen.current.touches)
                {
                    if (!slot.press.wasPressedThisFrame || !Begin(slot.position.ReadValue())) continue;
                    touch = slot;
                    finger = slot.touchId.ReadValue();
                    return true;
                }
            }
            var cursor = Mouse.current;
            if (cursor == null || !cursor.leftButton.wasPressedThisFrame || !Begin(cursor.position.ReadValue()))
                return false;
            mouse = cursor;
            return true;
        }

        // 장갑의 스웨이만 타격 판정보다 먼저 읽는다. 재배치한 슬롯과 다른 손가락이 누른 공격 버튼도 고려한다.
        internal bool PollSway()
        {
            if (bag.Equipment.Weapon != PlayerWeapon.Gloves) return false;
            var keyboard = Keyboard.current;
            if (keyboard != null && !keyboard.shiftKey.isPressed)
            {
                for (int i = Count; i < Basic; i++)
                {
                    if (!keyboard[Keys[i]].wasPressedThisFrame || SkillAt(i) != Skill.Sway) continue;
                    Activate(i, Vector2.zero);
                    return true;
                }
            }
            if (Touchscreen.current != null)
            {
                foreach (var slot in Touchscreen.current.touches)
                    if (slot.press.wasPressedThisFrame && PressSway(slot.position.ReadValue())) return true;
            }
            var cursor = Mouse.current;
            return cursor != null && cursor.leftButton.wasPressedThisFrame && PressSway(cursor.position.ReadValue());
        }

        bool PressSway(Vector2 point)
        {
            int index = Hit(point);
            if (index < Count || index >= Basic || SkillAt(index) != Skill.Sway) return false;
            // 전투 동작이나 이동 중에는 누른 순간 시전하고, 가만히 있을 때는 길게 눌러 편집할 수 있다.
            if (held < 0 && !player.Attacking && !player.attack.WaitingForFollowUp && !player.HasSwayDirection)
                return false;
            Activate(index, Vector2.zero);
            return true;
        }

        public void Poll()
        {
            if (Editing)
            {
                if (picker.Dismissed()) ClosePicker();
                return;
            }
            if (held >= 0 || CapturePress())
            {
                ReadPress();
                return;
            }
            var keyboard = Keyboard.current;
            if (keyboard == null) return;
            for (int i = 0; i < Keys.Length; i++)
            {
                if (!keyboard[Keys[i]].wasPressedThisFrame) continue;
                if (i != Basic && keyboard.shiftKey.isPressed) OpenPicker(i);
                else Activate(i, Vector2.zero);
                return;
            }
        }

        void ReadPress()
        {
            Vector2 point;
            bool down;
            if (touch != null)
            {
                if (!touch.device.added || touch.touchId.ReadValue() != finger ||
                    touch.phase.ReadValue() == UnityEngine.InputSystem.TouchPhase.Canceled)
                {
                    Cancel();
                    return;
                }
                point = touch.position.ReadValue();
                down = touch.press.isPressed;
            }
            else
            {
                if (mouse == null || !mouse.added) { Cancel(); return; }
                point = mouse.position.ReadValue();
                down = mouse.leftButton.isPressed;
            }

            if (chainedPress)
            {
                if (!down) Cancel();
                return;
            }
            Vector2 delta = (point - origin) / view.DisplayScale;
            bool directional = held >= Count && SkillInfo.For(SkillAt(held), bag.Equipment.Weapon).Directional;
            if (delta.sqrMagnitude >= AimDistance * AimDistance)
            {
                dragged = true;
                if (directional)
                {
                    aim = Mathf.Abs(delta.x) > Mathf.Abs(delta.y)
                        ? new Vector2(Mathf.Sign(delta.x), 0) : new Vector2(0, Mathf.Sign(delta.y));
                    direction.text = aim.x < 0 ? "←" : aim.x > 0 ? "→" : aim.y < 0 ? "↓" : "↑";
                    direction.enabled = true;
                }
            }
            if (held != Basic && !dragged && Time.unscaledTimeAsDouble - downAt >= HoldDelay)
            {
                OpenPicker(held);
                return;
            }
            if (down) return;

            // 길게 누르기와 드래그를 구별한 뒤 손을 뗄 때 한 번만 소비한다.
            int index = held;
            Vector2 requested = aim;
            bool release = (directional && dragged) || Hit(point) == index;
            Cancel();
            if (release) Activate(index, requested);
        }

        Skill SkillAt(int index) => index == Basic ? Skill.Basic : bag.SkillAt(index - Count);

        void OpenPicker(int index)
        {
            Cancel();
            if (!bag.Available) { Feedback("소지품 기록을 확인해 주세요.", Gold); return; }
            restoreStick = player.joystick && player.joystick.gameObject.activeSelf;
            if (restoreStick) player.joystick.gameObject.SetActive(false);
            message.transform.parent.gameObject.SetActive(false);
            controls.SetActive(false);
            picker.Open(index, bag, bag.Equipment.Weapon);
        }

        internal void ClosePicker()
        {
            picker.gameObject.SetActive(false);
            controls.SetActive(true);
            if (restoreStick && player.joystick) player.joystick.gameObject.SetActive(true);
            restoreStick = false;
        }

        void Activate(int index, Vector2 facing)
        {
            if (index < Count)
            {
                var item = bag.ItemAt(index);
                if (item == Potion.None) { OpenPicker(index); return; }
                bool used = bag.TryUsePotion(item, out string result);
                Feedback(result, !used ? Gold : item == Potion.HP ? Cream : Blue);
                return;
            }

            Skill skill = SkillAt(index);
            if (skill == Skill.None) { OpenPicker(index); return; }
            if (player.Swaying) return;
            // 왼손 동작이 끝난 다음에도 같은 버튼은 새 시전이나 마나 검사보다 연계를 먼저 처리한다.
            if (skill != Skill.Sway && (player.attack.TryFollowUp(player, skill) || player.Attacking)) return;
            var info = SkillInfo.For(skill, bag.Equipment.Weapon);
            // 안전 지대에서는 피해를 줄 수 없으므로 공격 스킬의 마나와 재사용 시간도 소모하지 않는다.
            if (player.InSafeZone && info.Directional)
            {
                Notice("안전 지대예요. 숲 안쪽에서 공격하세요.");
                return;
            }
            bool cast = bag.TryCast(skill, out string note);
            if (cast && skill == Skill.Sway)
            {
                // 이미 누르고 있던 공격을 나중에 떼도 다시 시전되지 않게 한다.
                Cancel();
                player.StartSway();
            }
            else if (cast && info.Directional) player.StartAttack(skill, facing);
            else if (cast && player.attack.WaitingForFollowUp) player.attack.Stop();
            if (cast && (skill == Skill.Punch || skill == Skill.Shot || skill == Skill.Hook || skill == Skill.Uppercut))
                note = skill == Skill.Punch ? $"원투어퍼   3연타 · 총 {player.attack.Power}" : $"{note}   공격력 {player.attack.Power}";
            if (!cast || skill != Skill.Basic) Feedback(note, cast ? Cream : Gold);
        }

        internal void Notice(string text) => Feedback(text, Gold);

        // 피격과 타격이 같은 프레임에 일어나도 서로 덮지 않도록 세 타격의 숫자를 순환해 사용한다.
        internal void ShowHit(Vector2 feet, int amount, bool incoming)
        {
            if (incoming) (incomingHit ??= new HitLabel(message, controls.transform)).Show(feet, amount, true);
            else
            {
                (outgoingHits[hitIndex] ??= new HitLabel(message, controls.transform)).Show(feet, amount, false);
                hitIndex = (hitIndex + 1) % outgoingHits.Length;
            }
        }

        sealed class HitLabel
        {
            readonly Text label;
            Vector2 point;
            double started;

            public HitLabel(Text original, Transform parent)
            {
                label = Instantiate(original, parent, false);
                label.name = "Hit";
                label.raycastTarget = false;
                var rect = label.rectTransform;
                rect.anchorMin = rect.anchorMax = Vector2.one * .5f;
                rect.sizeDelta = new Vector2(68, 20);
                var outline = label.gameObject.AddComponent<Outline>();
                outline.effectColor = new Color32(49, 29, 34, 255);
                outline.effectDistance = new Vector2(1, -1);
            }

            public void Show(Vector2 feet, int amount, bool incoming)
            {
                point = feet;
                started = Time.timeAsDouble;
                label.text = amount == 0 ? "회피" : $"-{amount}";
                label.color = amount == 0 ? Blue : incoming ? new Color32(255, 152, 132, 255) : Cream;
                label.enabled = true;
            }

            public void Hide() => label.enabled = false;

            public void Follow(VillageCamera camera)
            {
                if (!label.enabled) return;
                float t = (float)(Time.timeAsDouble - started) / .52f;
                if (t >= 1) { Hide(); return; }
                // 피격 순간의 월드 위치에서 위로 떠오른다. 카메라가 움직여도 발밑 좌표와 어긋나지 않는다.
                Vector2 pixel = (point - (Vector2)camera.transform.position) * VillageMap.PixelsPerCell;
                pixel.y += 67 + 15 * t;
                label.rectTransform.position = camera.Viewport.center +
                    (Vector2)Vector2Int.RoundToInt(pixel) * camera.DisplayScale;
            }
        }

        void Feedback(string text, Color color)
        {
            noticeRevision = bag.Revision;
            message.text = text;
            message.color = color;
            RectTransform box = (RectTransform)message.transform.parent;
            box.gameObject.SetActive(true);
            box.sizeDelta = new Vector2(Mathf.Max(100, Mathf.Ceil(message.preferredWidth) + 28), box.sizeDelta.y);
            hideAt = Time.unscaledTimeAsDouble + 1.25;
        }

        // 원본 시트가 자동 분할되면서 잘려 나간 투명 여백까지 32픽셀 단위로 사용한다.
        static void Icon(RawImage icon, Texture2D sheet, int col, int row)
        {
            icon.texture = sheet;
            icon.uvRect = new Rect(col * 32f / sheet.width, 1f - (row + 1) * 32f / sheet.height,
                32f / sheet.width, 32f / sheet.height);
        }

        public void ShowIcon(RawImage icon, Potion item) => Icon(icon, itemSheet, (int)item - 1, 1);

        public void ShowIcon(RawImage icon, Skill skill, PlayerWeapon hand)
        {
            if (skill == Skill.Basic) Icon(icon, attackSheet, (int)hand, 0);
            else if (skill == Skill.Uppercut) Icon(icon, attackSheet, (int)PlayerWeapon.Unarmed, 0);
            else Icon(icon, skillSheet, (int)SkillInfo.RankSource(skill) - (int)Skill.Heal, 0);
        }

        void Refresh()
        {
            revision = bag.Revision;
            var weapon = bag.Equipment.Weapon;
            hpFill.rectTransform.sizeDelta = new Vector2(Mathf.Round(100f * bag.HP / bag.MaxHP), 11);
            mpFill.rectTransform.sizeDelta = new Vector2(Mathf.Round(100f * bag.MP / bag.MaxMP), 11);
            hpText.text = bag.Available ? $"{bag.HP} / {bag.MaxHP}" : "—";
            mpText.text = bag.Available ? $"{bag.MP} / {bag.MaxMP}" : "—";
            for (int i = 0; i < buttons.Length; i++)
            {
                var button = buttons[i];
                button.icon.rectTransform.localScale = Vector3.one;
                bool active;
                if (i < Count)
                {
                    var item = bag.ItemAt(i);
                    active = item != Potion.None;
                    button.quantity.transform.parent.gameObject.SetActive(active);
                    if (active)
                    {
                        int count = bag.Count(item);
                        ShowIcon(button.icon, item);
                        button.quantity.text = bag.UnlimitedPotions ? "무한" : count > 999 ? "999+" : count.ToString();
                        var tag = (RectTransform)button.quantity.transform.parent;
                        float width = bag.UnlimitedPotions ? 26 : count >= 1000 ? 34 : count >= 100 ? 26 : 18;
                        tag.sizeDelta = new Vector2(width, 14);
                        tag.anchoredPosition = new Vector2(22 - width * .5f, -14);
                        button.icon.color = bag.HasPotion(item) ? Color.white : Dim;
                    }
                }
                else
                {
                    var skill = SkillAt(i);
                    active = skill != Skill.None;
                    if (active)
                    {
                        ShowIcon(button.icon, skill, weapon);
                        bool enabled = bag.Available && bag.MP >= SkillInfo.For(skill, weapon).Mana &&
                            SkillInfo.Compatible(skill, weapon) && (skill != Skill.Heal || bag.HP < bag.MaxHP);
                        button.icon.color = enabled ? Color.white : Dim;
                    }
                }
                button.icon.enabled = active;
                if (button.empty) button.empty.SetActive(!active);
            }
        }

        void LateUpdate()
        {
            if (!player || Editing) return;
            int minute = Mathf.FloorToInt(view.Hour * 60);
            var climate = view.Climate;
            int forecast = ((int)climate.season * 10 + climate.day) * 16 + (int)climate.weather * 2 + (climate.clouds > .1f ? 1 : 0);
            if (lastMinute != minute || lastForecast != forecast)
            {
                lastForecast = forecast;
                lastMinute = minute;
                int hour = minute / 60;
                clock.text = $"{VillageClock.Period(hour)}  {hour:D2}:{minute % 60:D2}\n{climate.SeasonName} {climate.day}일  ·  {climate.WeatherName}";
                clock.color = hour >= 20 || hour < 5 ? new Color32(177, 217, 242, 255) : Gold;
            }
            incomingHit?.Follow(view);
            foreach (var hit in outgoingHits) hit?.Follow(view);
            if (revision != bag.Revision) Refresh();
            if (message.transform.parent.gameObject.activeSelf &&
                (Time.unscaledTimeAsDouble >= hideAt || noticeRevision != bag.Revision))
                message.transform.parent.gameObject.SetActive(false);
            if (direction.enabled)
            {
                Vector2 feet = view.Viewport.center + (Vector2)(player.transform.position - view.transform.position) *
                    (view.DisplayScale * VillageMap.PixelsPerCell);
                direction.rectTransform.position = feet + (Vector2.up * 16 + aim * 48) * view.DisplayScale;
            }

            for (int i = 0; i < buttons.Length; i++)
            {
                var button = buttons[i];
                Skill skill = i < Count ? Skill.None : SkillAt(i);
                // 2타 입력은 마나와 재사용 시간을 다시 검사하지 않는다. 마지막 동작이 끝나면 대기를 표시한다.
                float remaining = i < Count ? bag.Remaining(bag.ItemAt(i)) :
                    player.attack.IsBoxing(skill) ? 0 : bag.Remaining(skill);
                if (remaining <= 0 && !button.shade.enabled) continue;
                button.shade.enabled = remaining > 0;
                if (remaining > 0)
                {
                    float duration = i < Count ? PlayerInventory.PotionCooldown : SkillInfo.For(skill, bag.Equipment.Weapon).Cooldown;
                    button.shade.fillAmount = remaining / duration;
                }
                // 1초 이내의 물약과 기본 공격은 숫자로 아이콘을 가리지 않는다.
                int seconds = i < Count || i == Basic ? 0 : Mathf.CeilToInt(remaining);
                if (seconds == button.seconds) continue;
                button.seconds = seconds;
                button.timer.text = seconds > 0 ? seconds.ToString() : "";
            }
        }
    }
}
