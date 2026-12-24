using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed class QuickSlotPicker : MonoBehaviour
    {
        [System.Serializable]
        public class Choice
        {
            public Image background;
            public RawImage icon;
            public Text title, detail, mark;
        }

        public RectTransform sheet, close, clear;
        public Text heading, hint;
        public Image clearButton;
        public Choice[] choices;

        int slot, cursor, count;
        bool items;
        static readonly Skill[] BindableSkills =
            { Skill.Heal, Skill.Punch, Skill.Shot, Skill.Dodge, Skill.Hook, Skill.Uppercut, Skill.Sway };
        readonly Skill[] options = new Skill[PlayerInventory.SlotCount];
        PlayerInventory bag;
        static readonly Color Selected = new Color32(255, 213, 123, 235);
        static readonly Color Normal = new Color32(228, 191, 146, 110);

        public void Open(int index, PlayerInventory inventory, PlayerWeapon weapon)
        {
            bag = inventory;
            var slots = GetComponentInParent<VillageQuickSlots>(true);
            slot = index % PlayerInventory.SlotCount;
            items = index < PlayerInventory.SlotCount;
            count = items ? 2 : 0;
            if (!items)
                foreach (var skill in BindableSkills)
                    if (SkillInfo.Compatible(skill, weapon)) options[count++] = skill;
            sheet.sizeDelta = new Vector2(sheet.sizeDelta.x, 144 + count * 52);
            var bounds = ((RectTransform)transform.parent).rect.size - Vector2.one * 12;
            sheet.localScale = Vector3.one * Mathf.Min(1, Mathf.Min(bounds.x / sheet.sizeDelta.x, bounds.y / sheet.sizeDelta.y));
            heading.text = $"{(items ? "아이템" : "스킬")}  {slot + 1}번 칸";
            hint.text = "이미 등록된 항목은 자리를 맞바꿔요.";
            cursor = 0;
            for (int i = 0; i < choices.Length; i++)
            {
                var row = choices[i];
                row.background.gameObject.SetActive(i < count);
                if (i >= count) continue;
                int assigned = -1;
                if (items)
                {
                    var item = (Potion)(i + 1);
                    slots.ShowIcon(row.icon, item);
                    row.title.text = item == Potion.HP ? "HP 포션" : "MP 포션";
                    string supply = bag.UnlimitedPotions ? "무한" : $"보유 {bag.Count(item):N0}개";
                    row.detail.text = $"{PlayerInventory.PotionAmount} 회복   ·   {supply}";
                    for (int n = 0; n < PlayerInventory.SlotCount; n++)
                        if (bag.ItemAt(n) == item) assigned = n;
                }
                else
                {
                    var skill = options[i];
                    var info = SkillInfo.For(skill, weapon);
                    slots.ShowIcon(row.icon, skill, weapon);
                    row.title.text = info.Name;
                    row.detail.text = $"Lv.{bag.SkillRank(skill)}   MP {info.Mana}   {info.Cooldown}초";
                    for (int n = 0; n < PlayerInventory.SlotCount; n++)
                        if (bag.SkillAt(n) == skill) assigned = n;
                }

                row.mark.text = assigned < 0 ? "" : $"{assigned + 1}번";
                if (assigned == slot) cursor = i;
            }
            Highlight();
            gameObject.SetActive(true);
        }

        void Highlight()
        {
            for (int i = 0; i < count; i++)
                choices[i].background.color = i == cursor ? Selected : Normal;
            clearButton.color = cursor == count ? Selected : Normal;
        }

        public bool Dismissed()
        {
            bool pressed = VillageDialogue.Pressed(out var point);
            bool Hit(RectTransform r) => pressed && RectTransformUtility.RectangleContainsScreenPoint(r, point);
            var keys = Keyboard.current;
            if (Hit(close) || (pressed && !Hit(sheet)) || keys?.escapeKey.wasPressedThisFrame == true)
                return true;

            if (keys != null)
            {
                int previous = cursor;
                if (keys.upArrowKey.wasPressedThisFrame || keys.wKey.wasPressedThisFrame)
                    cursor = (cursor + count) % (count + 1);
                else if (keys.downArrowKey.wasPressedThisFrame || keys.sKey.wasPressedThisFrame)
                    cursor = (cursor + 1) % (count + 1);
                if (cursor != previous) Highlight();
            }

            int selected = -1;
            if (keys != null && (keys.enterKey.wasPressedThisFrame || keys.spaceKey.wasPressedThisFrame))
                selected = cursor;
            else if (Hit(clear)) selected = count;
            else if (pressed)
                for (int i = 0; i < count; i++)
                    if (Hit(choices[i].background.rectTransform)) { selected = i; break; }
            if (selected < 0) return false;

            bool saved = items
                ? bag.BindItem(slot, selected == count ? Potion.None : (Potion)(selected + 1))
                : bag.BindSkill(slot, selected == count ? Skill.None : options[selected]);
            if (!saved) hint.text = "저장하지 못했어요. 다시 시도해 주세요.";
            return saved;
        }
    }
}
