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
        PlayerInventory bag;
        TouchControl touch;
        Mouse mouse;
        Vector2 origin, aim;
        int finger, held = -1, revision = -1, noticeRevision;
        bool dragged, restoreStick;
        double downAt, hideAt;
        public bool Editing => picker && picker.gameObject.activeSelf;

        // 두 묶음은 안전 영역 아래쪽, 상태창은 위쪽을 기준으로 배치한다.
        internal float ControlTop => Mathf.Max(Top(itemTray), Top(skillTray));
        internal float StatusHeight => -status.anchoredPosition.y - status.rect.yMin * status.localScale.y;
        static float Top(RectTransform tray) => tray.anchoredPosition.y + tray.rect.yMax * tray.localScale.y;

        public void Initialize(VillagePlayer owner, VillageCamera cameraView)
        {
            player = owner;
            view = cameraView;
            bag = owner.Inventory;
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
            CancelInput();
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

        public bool Contains(Vector2 point) => isActiveAndEnabled && Hit(point) >= 0;

        bool Begin(Vector2 point)
        {
            int index = Hit(point);
            if (index < 0) return false;
            held = index;
            origin = point;
            downAt = Time.unscaledTimeAsDouble;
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

            Vector2 delta = (point - origin) / view.DisplayScale;
            bool directional = held >= Count && SkillInfo.For(SkillAt(held)).Directional;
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

        void ClosePicker()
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
            if (player.Attacking) return;
            bool cast = bag.TryCast(skill, out string note);
            if (cast && SkillInfo.For(skill).Directional) player.StartAttack(skill, facing);
            if (cast && (skill == Skill.Punch || skill == Skill.Shot))
                note = $"{note}   공격력 {player.attack.Power}";
            if (!cast || skill != Skill.Basic) Feedback(note, cast ? Cream : Gold);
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
            else Icon(icon, skillSheet, (int)skill - (int)Skill.Heal, 0);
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
                        button.quantity.text = count > 999 ? "999+" : count.ToString();
                        var tag = (RectTransform)button.quantity.transform.parent;
                        float width = count >= 1000 ? 34 : count >= 100 ? 26 : 18;
                        tag.sizeDelta = new Vector2(width, 14);
                        tag.anchoredPosition = new Vector2(22 - width * .5f, -14);
                        button.icon.color = count > 0 ? Color.white : Dim;
                    }
                }
                else
                {
                    var skill = SkillAt(i);
                    active = skill != Skill.None;
                    if (active)
                    {
                        ShowIcon(button.icon, skill, weapon);
                        bool enabled = bag.Available && bag.MP >= SkillInfo.For(skill).Mana &&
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
                float remaining = i < Count ? bag.Remaining(bag.ItemAt(i)) : bag.Remaining(SkillAt(i));
                if (remaining <= 0 && !button.shade.enabled) continue;
                button.shade.enabled = remaining > 0;
                if (remaining > 0)
                {
                    float duration = i < Count ? PlayerInventory.PotionCooldown : SkillInfo.For(SkillAt(i)).Cooldown;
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
