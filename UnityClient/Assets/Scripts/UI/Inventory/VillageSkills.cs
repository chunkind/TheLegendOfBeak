using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.InputSystem.Controls;
using UnityEngine.UI;
using static Beak.World.VillageInventory;

namespace Beak.World
{
    public sealed class VillageSkills : MonoBehaviour
    {
        [System.Serializable]
        public class Row
        {
            public QuickSlotFrame frame;
            public RawImage icon;
            public Text title, rank;
        }

        public Text[] filters;
        public RectTransform filterMark;
        public Row[] rows;
        public Text points, title, subtitle, cost, cooldown, description, effect, next, status;
        public RawImage icon, upgrade, ghost;
        public Text upgradeLabel, price, hint;
        public Cell[] bindings;

        static readonly string[] Shortcuts = { "J", "K", "L", ";" };
        readonly Skill[] visible = new Skill[1 + PlayerInventory.SlotCount];
        int group;
        int count, cursor;
        Skill Selected => visible[cursor];
        PlayerInventory bag;
        VillageQuickSlots slots;
        int lastSeconds;
        double noticeUntil;

        TouchControl touch;
        Mouse mouse;
        int finger, hoverSlot = -1;
        Vector2 origin;

        internal void Initialize(PlayerInventory inventory, VillageQuickSlots quickSlots)
        {
            bag = inventory;
            slots = quickSlots;
            filters[0].text = "장착";
            filters[1].text = "맨손";
            filters[2].text = "장갑";
            filters[3].text = "활";
            Filter(0);
        }

        PlayerWeapon hand;
        void Filter(int category)
        {
            group = category;
            hand = category == 0 ? bag.Equipment.Weapon : (PlayerWeapon)(category - 1);
            count = 0;
            visible[count++] = Skill.Basic;
            if (hand == PlayerWeapon.Gloves)
            {
                visible[count++] = Skill.Hook;
                visible[count++] = Skill.Uppercut;
            }
            else visible[count++] = hand == PlayerWeapon.Bow ? Skill.Shot : Skill.Punch;
            visible[count++] = Skill.Heal;
            visible[count++] = hand == PlayerWeapon.Gloves ? Skill.Sway : Skill.Dodge;
            cursor = 0;
        }

        string Label(Skill skill) => skill == Skill.Basic ?
            (hand == PlayerWeapon.Bow ? "일반 사격" : "잽") : SkillInfo.For(skill, hand).Name;

        internal void Refresh()
        {
            if (group == 0 && hand != bag.Equipment.Weapon) Filter(0);
            for (int i = 0; i < filters.Length; i++)
                filters[i].color = i == group ? Jade : Umber;
            var mark = filterMark.anchoredPosition;
            mark.x = filters[group].rectTransform.anchoredPosition.x;
            filterMark.anchoredPosition = mark;
            points.text = bag.Available ? $"스킬 포인트  {bag.SkillPoints}점" : "스킬 포인트  —";

            for (int i = 0; i < rows.Length; i++)
            {
                var row = rows[i];
                row.frame.gameObject.SetActive(i < count);
                if (i >= count) continue;
                var skill = visible[i];
                bool active = i == cursor;
                Paint(row.frame, active);
                slots.ShowIcon(row.icon, skill, hand);
                row.title.text = Label(skill);
                row.title.color = active ? Paper : Ink;
                row.rank.text = !bag.Available ? "—" : skill == Skill.Basic ? "고정" : $"Lv.{bag.SkillRank(skill)}";
                row.rank.color = active ? Gold : Umber;
            }

            for (int i = 0; i < bindings.Length; i++)
            {
                var cell = bindings[i];
                var bound = bag.SkillAt(i, hand);
                bool active = Selected == bound;
                Paint(cell.frame, active);
                cell.label.text = Shortcuts[i];
                cell.label.color = active ? Gold : Umber;
                cell.icon.enabled = bound != Skill.None;
                cell.mark.SetActive(!cell.icon.enabled);
                if (cell.icon.enabled) slots.ShowIcon(cell.icon, bound, hand);
            }
            RefreshDetail(hand);
            if (noticeUntil == 0) RefreshHint();
        }

        static string Effect(Skill skill, int power) => skill switch
        {
            Skill.Heal => $"체력 {power} 회복",
            Skill.Dodge => $"{power / 1000f:F1}초간 피해 회피",
            Skill.Sway => $"{power / 1000f:0.##}초간 피해 회피",
            Skill.Hook or Skill.Uppercut => $"한 타당 공격력 +{power}",
            _ => $"추가 공격력 +{power}"
        };

        void RefreshDetail(PlayerWeapon hand)
        {
            var skill = Selected;
            var info = SkillInfo.For(skill, hand);
            int rank = bag.SkillRank(skill);
            bool basic = skill == Skill.Basic;
            bool maxed = rank >= SkillInfo.MaxRank;
            slots.ShowIcon(icon, skill, hand);
            title.text = Label(skill);
            subtitle.text = (info.Group == SkillGroup.Common && !basic ? "공통" : filters[1 + (int)hand].text) + (!bag.Available ? "" : basic ? "   ·   기본" : $"   ·   Lv.{rank}");
            cost.text = $"MP {info.Mana}";
            cooldown.text = $"대기 {info.Cooldown:0.##}초";
            description.text = skill switch
            {
                Skill.Basic when hand == PlayerWeapon.Gloves => "왼손 잽 → 오른손 스트레이트",
                Skill.Hook => "왼손 훅 → 오른손 훅",
                Skill.Uppercut => "왼손 어퍼컷 → 오른손 어퍼컷",
                Skill.Sway => "방향키 쪽으로 이동 · 없으면 후퇴",
                Skill.Heal => "붕대로 상처를 치료해요.",
                Skill.Punch => "3연타 · 마지막 어퍼컷으로 밀치기",
                Skill.Shot => $"활 전용  ·  사거리 {SkillInfo.ShotRange}칸",
                Skill.Dodge => "재빨리 몸을 피해요.",
                _ => hand == PlayerWeapon.Bow ? "일반 사격 → 집중 사격" : "잽으로 한 번 공격해요."
            };
            effect.text = !bag.Available ? "—" : hand != bag.Equipment.Weapon && basic ? "장착 시 공격력 적용" :
                SkillInfo.IsBoxingAttack(skill, hand) && hand == bag.Equipment.Weapon ? $"한 타당 공격력 {bag.SkillAttack(skill)}" :
                basic ? $"공격력 {bag.Attack}" :
                (skill == Skill.Punch || skill == Skill.Shot) && hand == bag.Equipment.Weapon
                    ? $"공격력 {bag.SkillAttack(skill)}  (+{info.Power(rank)})" :
                Effect(skill, info.Power(rank));
            next.text = !bag.Available ? "—" : basic ? hand switch
            {
                PlayerWeapon.Bow => "무기   활",
                PlayerWeapon.Gloves => "무기   권투 장갑",
                _ => "무기   맨손"
            } : maxed ? "최고 단계에 도달했어요." : "다음   " + Effect(skill, info.Power(rank + 1));

            upgrade.uvRect = new Rect(bag.CanUpgrade(skill) ? 0 : 2f / 3, 28f / 144, 1f / 3, 44f / 144);
            upgradeLabel.text = basic ? "기본" : "강화";
            price.text = basic ? "고정" : maxed ? "완료" : "1점";
            ShowStatus();
        }

        void ShowStatus()
        {
            lastSeconds = Mathf.CeilToInt(bag.Remaining(Selected));
            string reason = !bag.Available ? "저장 기록을 확인해 주세요." :
                hand != bag.Equipment.Weapon ? "다른 무기의 배치 편집 중" :
                !SkillInfo.Compatible(Selected, bag.Equipment.Weapon) ?
                    (Selected == Skill.Shot ? "활을 장착해야 해요." : "활을 해제해야 해요.") :
                lastSeconds > 0 ? $"{lastSeconds}초 후 사용 가능" :
                bag.MP < SkillInfo.For(Selected, hand).Mana ? "마나가 부족해요." :
                Selected == Skill.Heal && bag.HP == bag.MaxHP ? "체력이 가득 찼어요." : null;
            status.color = reason == null ? Green : Red;
            status.text = reason ?? "사용 가능";
        }

        // 열린 동안에는 남은 초가 바뀔 때만 대기 문구를 다시 만든다.
        void LateUpdate()
        {
            if (lastSeconds != Mathf.CeilToInt(bag.Remaining(Selected))) ShowStatus();
            if (noticeUntil > 0 && Time.unscaledTimeAsDouble >= noticeUntil && !ghost.enabled) RefreshHint();
        }

        void RefreshHint()
        {
            noticeUntil = 0;
            hint.color = Umber;
            hint.text = Selected switch
            {
                Skill.Basic when hand == PlayerWeapon.Gloves => $"잽 타격 후 {SkillInfo.FollowupWindow:0.##}초 안에 공격을 다시 누르세요.",
                Skill.Hook or Skill.Uppercut => $"첫 타격 후 {SkillInfo.FollowupWindow:0.##}초 내 재입력 · 원투어퍼와 강화 공유",
                Skill.Sway => "공격 중에도 즉시 회피 · 회피와 강화 단계 공유",
                Skill.Basic => "기본 공격은 전용 공격 버튼을 사용해요.",
                _ => "칸을 눌러 등록하고 같은 칸을 눌러 해제하세요."
            };
        }

        void Notice(string message, bool success)
        {
            hint.text = message;
            hint.color = success ? Green : Red;
            noticeUntil = Time.unscaledTimeAsDouble + 1.8;
        }

        void Upgrade()
        {
            if (Selected == Skill.Basic) { Notice("기본 공격은 무기에 따라 바뀌어요.", false); return; }
            if (bag.SkillRank(Selected) == SkillInfo.MaxRank) { Notice("이미 최고 단계예요.", false); return; }
            if (bag.Available && bag.SkillPoints == 0) { Notice("레벨이 오르면 스킬 포인트를 1점 받아요.", false); return; }
            bool ok = bag.TryUpgradeSkill(Selected);
            Notice(ok ? $"{title.text}   Lv.{bag.SkillRank(Selected)} 강화 완료" : "강화 단계를 저장하지 못했어요.", ok);
        }

        int SlotAt(Vector2 point)
        {
            for (int i = 0; i < bindings.Length; i++)
                if (RectTransformUtility.RectangleContainsScreenPoint(bindings[i].frame.rectTransform, point)) return i;
            return slots.HitSkillSlot(point);
        }

        void Assign(int slot, bool clear = false)
        {
            if (!clear && Selected == Skill.Basic) { Notice("기본 공격은 전용 버튼에 고정돼 있어요.", false); return; }
            bool remove = clear || bag.SkillAt(slot, hand) == Selected;
            if (clear && bag.SkillAt(slot, hand) == Skill.None) return;
            bool ok = bag.BindSkill(slot, remove ? Skill.None : Selected, hand);
            Notice(!ok ? "퀵슬롯을 저장하지 못했어요." : remove ? $"{Shortcuts[slot]} 칸을 비웠어요." :
                $"{Shortcuts[slot]} 칸에 {title.text} 등록 완료", ok);
        }

        internal void Poll(bool pressed, Vector2 point)
        {
            var keys = Keyboard.current;
            bool Down(Key key) => keys != null && keys[key].wasPressedThisFrame;
            if (touch != null || mouse != null)
            {
                FollowDrag();
                return;
            }
            if (pressed)
            {
                bool Hit(RectTransform area) => RectTransformUtility.RectangleContainsScreenPoint(area, point);
                for (int i = 0; i < filters.Length; i++)
                {
                    if (!Hit(filters[i].rectTransform)) continue;
                    Filter(i);
                    SelectRow(0);
                    return;
                }
                for (int i = 0; i < count; i++)
                {
                    if (!Hit(rows[i].frame.rectTransform)) continue;
                    SelectRow(i);
                    if (Selected != Skill.Basic) BeginDrag(point);
                    return;
                }
                if (Hit(upgrade.rectTransform)) { Upgrade(); return; }
                int target = SlotAt(point);
                if (target >= 0) Assign(target);
                return;
            }
            if (Mouse.current?.rightButton.wasPressedThisFrame == true)
            {
                int target = SlotAt(Mouse.current.position.ReadValue());
                if (target >= 0) Assign(target, true);
                return;
            }
            int dx = Down(Key.LeftArrow) || Down(Key.A) ? -1 : Down(Key.RightArrow) || Down(Key.D) ? 1 : 0;
            int dy = Down(Key.UpArrow) || Down(Key.W) ? -1 : Down(Key.DownArrow) || Down(Key.S) ? 1 : 0;
            if (dx != 0)
            {
                Filter((group + dx + filters.Length) % filters.Length);
                SelectRow(0);
            }
            else if (dy != 0) SelectRow((cursor + dy + count) % count);
            else if (Down(Key.U)) Upgrade();
            else
                for (int i = 0; i < bindings.Length; i++)
                    if (Down(VillageQuickSlots.SkillKey(i))) { Assign(i); return; }
        }

        void SelectRow(int index)
        {
            cursor = index;
            noticeUntil = 0;
            Refresh();
        }

        // 여러 손가락이 닿아도 목록에서 누르기 시작한 손가락만 등록을 끝낼 수 있다.
        void BeginDrag(Vector2 point)
        {
            origin = point;
            var screen = Touchscreen.current;
            if (screen != null)
                foreach (var contact in screen.touches)
                {
                    if (!contact.press.wasPressedThisFrame) continue;
                    touch = contact;
                    finger = contact.touchId.ReadValue();
                    return;
                }
            mouse = Mouse.current;
        }

        void FollowDrag()
        {
            Vector2 point;
            bool held;
            if (touch != null)
            {
                if (!touch.device.added || touch.touchId.ReadValue() != finger ||
                    touch.phase.ReadValue() == UnityEngine.InputSystem.TouchPhase.Canceled)
                {
                    CancelDrag();
                    return;
                }
                point = touch.position.ReadValue();
                held = touch.press.isPressed;
            }
            else
            {
                if (!mouse.added) { CancelDrag(); return; }
                point = mouse.position.ReadValue();
                held = mouse.leftButton.isPressed;
            }

            if (!ghost.enabled && (point - origin).magnitude > 10 * transform.lossyScale.x)
            {
                slots.ShowIcon(ghost, Selected, hand);
                ghost.enabled = true;
                Notice("등록할 칸에 놓아 주세요.", true);
            }
            if (ghost.enabled)
            {
                ghost.rectTransform.position = point + Vector2.up * (24 * transform.lossyScale.y);
                HighlightTarget(SlotAt(point));
            }
            if (held) return;

            int target = ghost.enabled ? SlotAt(point) : -1;
            CancelDrag();
            if (target >= 0 && bag.SkillAt(target, hand) != Selected) Assign(target);
        }

        void HighlightTarget(int target)
        {
            if (target >= 0 && bag.SkillAt(target, hand) == Selected) target = -1;
            if (target == hoverSlot) return;
            if (hoverSlot >= 0) Paint(bindings[hoverSlot].frame, false);
            hoverSlot = target;
            if (target < 0) return;
            var frame = bindings[target].frame;
            frame.face = Gold;
            frame.edge = Jade;
            frame.SetVerticesDirty();
        }

        void CancelDrag()
        {
            touch = null;
            mouse = null;
            HighlightTarget(-1);
            if (ghost.enabled) RefreshHint();
            ghost.enabled = false;
        }

        void OnDisable()
        {
            if (bag != null) Filter(0);
            CancelDrag();
            noticeUntil = 0;
        }

        void OnApplicationPause(bool paused) { if (paused) CancelDrag(); }
        void OnApplicationFocus(bool focused) { if (!focused) CancelDrag(); }
    }
}
