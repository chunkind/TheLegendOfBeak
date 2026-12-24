using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed partial class VillageInventory : MonoBehaviour
    {
        [System.Serializable]
        public class Cell
        {
            public QuickSlotFrame frame;
            public RawImage icon;
            public Text label;
            public GameObject mark;
        }

        public GameObject shortcuts, modal, supplies, dressingRoom, previewTag, inventoryDetails;
        public VillageCharacterInfo profile;
        public VillageSkills skillBook;
        public RectTransform infoButton, skillButton;
        public RectTransform bagButton, gearButton, paper, close, portrait, coin;
        public QuickSlotFrame[] tabs;
        public Text[] captions;
        public Text title, money, attack, defence, itemName, detail, note, equippedCount;
        public Text[] amounts, effects;
        public Cell[] potions, bindings, catalogue, worn;
        public Image body, bottom, top, weapon, shadow;
        public Texture2D equipmentIcons, clothingIcons;
        public RawImage action;
        public Text actionLabel, actionHint;

        internal static readonly Color32 Ink = new(80, 51, 56, 255);
        internal static readonly Color32 Umber = new(130, 80, 62, 255);
        internal static readonly Color32 Jade = new(31, 69, 63, 255);
        internal static readonly Color32 Paper = new(255, 240, 191, 255);
        static readonly Color32 Tan = new(239, 203, 150, 255);
        internal static readonly Color32 Gold = new(255, 213, 123, 255);
        internal static readonly Color32 Green = new(44, 106, 65, 255);
        internal static readonly Color32 Red = new(166, 49, 33, 255);
        static readonly Key[] Numbers = { Key.Digit1, Key.Digit2, Key.Digit3, Key.Digit4 };
        // 미리보기는 앞 → 왼쪽 → 뒤 → 오른쪽 순서다. 실제 하리의 방향은 바꾸지 않는다.
        static readonly int[] Directions = { 1, 2, 0, 3 };
        const int Columns = 5;
        VillagePlayer player;
        VillageDialogue dialogue;
        VillageQuickSlots slots;
        PlayerInventory bag;
        Rect lastBounds;
        int selected = -1, revision, lastFrame, rotation;
        enum Page { Character, Supplies, Equipment, Skills }
        Page page;
        Potion potion = Potion.HP;
        PlayerEquipment preview;
        bool waiting;
        RectTransform journalButton;

        bool Woodi => player.outfit.woodiIcons;

        public void Initialize(VillagePlayer owner, VillageDialogue talk, VillageQuickSlots quickSlots)
        {
            player = owner;
            if (Woodi) clothingIcons = player.outfit.woodiIcons;
            dialogue = talk;
            slots = quickSlots;
            bag = owner.Inventory;
            // 기존 단축 버튼과 같은 테두리와 글꼴로 도감 버튼을 만든다.
            var row = (RectTransform)shortcuts.transform;
            journalButton = Instantiate(skillButton, row, false);
            journalButton.name = "Open fishing journal";
            journalButton.GetComponentInChildren<Text>().text = "도감";
            var fish = journalButton.GetComponentInChildren<RawImage>();
            fish.texture = talk.fishSheet;
            fish.uvRect = FishJournal.Region(0, true);
            fish.rectTransform.sizeDelta = new Vector2(44, 27);
            row.sizeDelta = new Vector2(330, row.sizeDelta.y);
            var buttons = new[] { infoButton, bagButton, gearButton, skillButton, journalButton };
            for (int i = 0; i < buttons.Length; i++)
                buttons[i].anchoredPosition = new Vector2((i - 2) * 66, 0);
            OnRectTransformDimensionsChange();
            modal.SetActive(false);
            BuildMenu();
            BuildTackle();
            skillBook.Initialize(bag, slots);
            shadow.sprite = owner.shadow.sprite;
            for (int i = 0; i < catalogue.Length; i++)
                ShowGear(catalogue[i].icon, GearInfo.At(i, Woodi).Item);
            for (int i = 0; i < potions.Length; i++)
                slots.ShowIcon(potions[i].icon, (Potion)(i + 1));
        }

        public void ShowButtons(bool visible)
        {
            if (menuButton && menuButton.gameObject.activeSelf != visible) menuButton.gameObject.SetActive(visible);
            if (shortcuts.activeSelf != visible) shortcuts.SetActive(visible);
        }

        void Fit()
        {
            // 긴 화면에서는 상단 상태창도 남긴다. 짧은 화면에서는 수첩만 키패드 위에 맞춘다.
            var area = lastBounds = dialogue.Content;
            var size = dialogue.safeArea.rect.size;
            bool showStatus = area.height >= paper.sizeDelta.y;
            slots.status.gameObject.SetActive(showStatus);
            if (!showStatus) area.yMax = size.y - 8;
            paper.anchoredPosition = area.center - size * .5f;
            float fit = Mathf.Min(area.width / paper.sizeDelta.x, area.height / paper.sizeDelta.y);
            paper.localScale = Vector3.one * Mathf.Clamp(fit, .1f, 1f);
        }

        void OnRectTransformDimensionsChange()
        {
            if (!shortcuts) return;
            // 안전 영역이 좁을 때도 왼쪽 체력·마나 막대와 오른쪽 단축 버튼이 겹치지 않게 한다.
            var row = (RectTransform)shortcuts.transform;
            float available = ((RectTransform)transform).rect.width - 170;
            row.localScale = Vector3.one * Mathf.Clamp(available / row.rect.width, .1f, 1f);
        }

        void Open(Page target)
        {
            dialogue.Clear();
            slots.CancelInput();
            if (player.joystick) player.joystick.BlockInput(true);
            modal.SetActive(true);
            Fit();
            selected = -1;
            rotation = 0;
            if (bag.Count(potion) == 0)
                potion = bag.Count(Potion.HP) == 0 && bag.Count(Potion.MP) > 0 ? Potion.MP : Potion.HP;
            Switch(target);
        }

        public void Close()
        {
            if (menuPanel && menuPanel.gameObject.activeSelf) CloseMenu();
            if (!modal.activeSelf) return;
            modal.SetActive(false);
            slots.status.gameObject.SetActive(true);
            if (player.joystick) player.joystick.BlockInput(false);
        }

        void Switch(Page target)
        {
            page = target;
            tacklePanel.gameObject.SetActive(false);
            tackleButton.gameObject.SetActive(page == Page.Equipment);
            title.text = page switch
            {
                Page.Character => "캐릭터 정보",
                Page.Supplies => $"{player.characterName}의 가방",
                Page.Equipment => "장비와 의상",
                _ => "스킬 수첩"
            };
            for (int i = 0; i < tabs.Length; i++)
            {
                bool active = i == (int)page;
                Paint(tabs[i], active);
                captions[i].color = active ? Paper : Ink;
            }
            profile.gameObject.SetActive(page == Page.Character);
            supplies.SetActive(page == Page.Supplies);
            dressingRoom.SetActive(page == Page.Equipment);
            skillBook.gameObject.SetActive(page == Page.Skills);
            portrait.gameObject.SetActive(page == Page.Character || page == Page.Equipment);
            inventoryDetails.SetActive(page == Page.Supplies || page == Page.Equipment);
            Refresh();
        }

        // 열기·닫기도 한 프레임을 소비한다. 뒤에 있는 주민이나 퀵슬롯으로 같은 터치가 전달되지 않는다.
        public bool Poll()
        {
            var keys = Keyboard.current;
            bool KeyDown(Key key) => keys != null && keys[key].wasPressedThisFrame;
            bool pressed = VillageDialogue.Pressed(out var point);
            bool Hit(RectTransform area) => pressed && RectTransformUtility.RectangleContainsScreenPoint(area, point);
            Page? target = KeyDown(Key.C) ? Page.Character : KeyDown(Key.I) ? Page.Supplies :
                KeyDown(Key.E) ? Page.Equipment : null;
            if (!modal.activeSelf)
            {
                if (PollMenu(KeyDown(Key.Escape), pressed, point)) return true;
                if (KeyDown(Key.B) || Hit(journalButton))
                {
                    dialogue.OpenJournal(player, slots);
                    return true;
                }
                if (Hit(infoButton) || Hit(slots.status)) target = Page.Character;
                else if (Hit(bagButton)) target = Page.Supplies;
                else if (Hit(gearButton)) target = Page.Equipment;
                else if (Hit(skillButton) || KeyDown(Key.Tab)) target = Page.Skills;
                if (!target.HasValue) return false;
                Open(target.Value);
                return true;
            }

            if (lastBounds != dialogue.Content) Fit();
            if (page == Page.Equipment)
            {
                if (tacklePanel.gameObject.activeSelf)
                {
                    if (KeyDown(Key.Escape) || Hit(tackleDone) || (pressed && !Hit(tacklePanel)))
                        tacklePanel.gameObject.SetActive(false);
                    else for (int i = 0; i < tackleRows.Length; i++)
                        if (Hit(tackleRows[i]) || KeyDown(Numbers[i])) { SelectTackle(i); break; }
                    return true;
                }
                if (Hit(tackleButton) || KeyDown(Key.F))
                {
                    tacklePanel.gameObject.SetActive(true);
                    ShowTackle();
                    return true;
                }
            }
            // 스킬 탭에서는 수첩 아래의 실제 퀵슬롯도 등록 대상으로만 쓴다.
            bool outside = pressed && !Hit(paper) && (page != Page.Skills || slots.HitSkillSlot(point) < 0);
            if (KeyDown(Key.Escape) || Hit(close) || outside || target == page)
            {
                Close();
                return true;
            }
            if (KeyDown(Key.Tab)) target = (Page)(((int)page + 1) % tabs.Length);
            for (int i = 0; i < tabs.Length; i++)
                if (Hit(tabs[i].rectTransform)) target = (Page)i;
            if (target.HasValue)
            {
                Switch(target.Value);
                return true;
            }
            if (page == Page.Skills)
            {
                skillBook.Poll(pressed, point);
                return true;
            }
            if (page != Page.Supplies)
            {
                if (KeyDown(Key.R) || Hit(portrait))
                {
                    int turn = pressed && point.x < portrait.position.x ? -1 : 1;
                    rotation = (rotation + turn + Directions.Length) % Directions.Length;
                    lastFrame = -1;
                    return true;
                }
                var rows = page == Page.Character ? profile.worn : worn;
                for (int i = 0; i < rows.Length; i++)
                {
                    if (!Hit(rows[i].frame.rectTransform)) continue;
                    SelectSlot((GearSlot)i);
                    return true;
                }
                // 정보 탭 아래에 숨은 장비 보관함과 포션 사용 버튼은 입력을 받지 않는다.
                if (page == Page.Character) return true;
            }
            if (action.gameObject.activeSelf && (Hit(action.rectTransform) || KeyDown(Key.Enter) || KeyDown(Key.Space)))
            {
                Apply();
                return true;
            }
            for (int i = 0; i < catalogue.Length; i++)
            {
                if (!Hit(catalogue[i].frame.rectTransform)) continue;
                selected = i;
                Switch(Page.Equipment);
                return true;
            }

            int dx = KeyDown(Key.LeftArrow) ? -1 : KeyDown(Key.RightArrow) ? 1 : 0;
            int dy = KeyDown(Key.UpArrow) ? -1 : KeyDown(Key.DownArrow) ? 1 : 0;
            if (page == Page.Equipment)
            {
                if (dx != 0 || dy != 0)
                {
                    selected = selected < 0 ? 0 :
                        (selected + dx + dy * Columns + catalogue.Length) % catalogue.Length;
                    Refresh();
                }
            }
            else
            {
                if (dx != 0 || dy != 0)
                {
                    potion = potion == Potion.HP ? Potion.MP : Potion.HP;
                    Refresh();
                }
                for (int i = 0; i < potions.Length; i++)
                    if (Hit(potions[i].frame.rectTransform)) { potion = (Potion)(i + 1); Refresh(); return true; }
                for (int i = 0; i < bindings.Length; i++)
                    if (Hit(bindings[i].frame.rectTransform) || KeyDown(Numbers[i])) { Bind(i); return true; }
            }
            return true;
        }

        void SelectSlot(GearSlot slot)
        {
            selected = GearInfo.IndexOf(bag.Equipment.Worn(slot), Woodi);
            if (selected < 0)
                for (int i = 0; i < catalogue.Length; i++)
                    if (GearInfo.At(i, Woodi).Slot == slot) { selected = i; break; }
            Switch(Page.Equipment);
        }

        void Bind(int slot)
        {
            bool clear = bag.ItemAt(slot) == potion;
            bool ok = bag.BindItem(slot, clear ? Potion.None : potion);
            Refresh();
            Notify(!ok ? "퀵슬롯을 저장하지 못했어요." :
                clear ? $"{slot + 1}번 칸을 비웠어요." : $"{slot + 1}번 칸에 {itemName.text}을 등록했어요.", ok);
        }

        void Apply()
        {
            if (!bag.Available) return;
            if (page == Page.Supplies)
            {
                bool used = bag.TryUsePotion(potion, out string result);
                Refresh();
                Notify(result, used);
                return;
            }
            if (selected < 0) return;
            var choice = GearInfo.At(selected, Woodi);
            bool remove = bag.Equipment.Worn(choice.Slot) == choice.Item;
            bool ok = bag.TryToggleGear(choice.Item);
            if (ok && remove) selected = -1;
            Refresh();
            Notify(!ok ? "장비를 저장하지 못했어요." : choice.Name + (remove ? " 해제 완료" : " 장착 완료"), ok);
        }

        void Notify(string text, bool success)
        {
            note.text = text;
            note.color = success ? Green : Red;
        }

        internal static void Paint(QuickSlotFrame frame, bool active, bool equipped = false)
        {
            frame.Equipped = equipped;
            frame.edge = active ? Ink : equipped ? Jade : Umber;
            frame.shadow = active ? Umber : new Color32(175, 115, 70, 255);
            frame.highlight = active ? Gold : Paper;
            frame.face = active ? Jade : equipped ? new Color32(213, 227, 179, 255) : Tan;
            frame.SetVerticesDirty();
        }

        void ShowGear(RawImage icon, Gear item)
        {
            int i = GearInfo.IndexOf(item, Woodi);
            icon.enabled = i >= 0;
            if (i < 0) return;
            bool clothes = i >= GearInfo.ClothesStart;
            icon.texture = clothes ? clothingIcons : equipmentIcons;
            if (clothes) i -= GearInfo.ClothesStart;
            float w = 32f / icon.texture.width;
            icon.uvRect = new Rect(i * w, 0, w, 1);
        }

        void Refresh()
        {
            revision = bag.Revision;
            if (page == Page.Skills)
            {
                skillBook.Refresh();
                return;
            }
            if (page == Page.Character)
            {
                // 정보창에는 아직 확정하지 않은 시착 결과를 가져오지 않는다.
                selected = -1;
                preview = bag.Equipment;
                lastFrame = -1;
                profile.Refresh(player);
                RefreshWorn(profile.worn);
                return;
            }
            bool gearPage = page == Page.Equipment;
            for (int i = 0; i < catalogue.Length; i++)
            {
                var card = GearInfo.At(i, Woodi);
                var slot = catalogue[i];
                bool equipped = bag.Equipment.Worn(card.Slot) == card.Item;
                Paint(slot.frame, gearPage && i == selected, equipped);
            }
            note.color = Umber;
            action.gameObject.SetActive(!gearPage || selected >= 0);
            equippedCount.gameObject.SetActive(gearPage && selected < 0);
            if (gearPage) RefreshEquipment();
            else RefreshPotions();
            if (!bag.Available) Notify("저장한 소지품 기록을 확인해 주세요.", false);
        }

        void RefreshPotions()
        {
            money.text = bag.Available ? $"{bag.Money:N0}원" : "—";
            // 소지금 자릿수가 달라져도 동전은 금액 바로 앞에 놓는다.
            coin.anchoredPosition = new Vector2(356 - Mathf.Ceil(money.preferredWidth), coin.anchoredPosition.y);
            for (int i = 0; i < potions.Length; i++)
            {
                var cell = potions[i];
                var item = (Potion)(i + 1);
                bool active = potion == item;
                Paint(cell.frame, active);
                cell.label.color = active ? Paper : Ink;
                effects[i].color = active ? Gold : Umber;
                amounts[i].color = active ? Gold : Jade;
                int count = bag.Count(item);
                amounts[i].text = count > 999 ? "999+" : $"{count}개";
                cell.icon.color = count > 0 ? Color.white : new Color(1, 1, 1, .55f);
            }
            bool assigned = false;
            for (int i = 0; i < bindings.Length; i++)
            {
                var cell = bindings[i];
                var item = bag.ItemAt(i);
                bool active = item == potion;
                assigned |= active;
                Paint(cell.frame, active);
                cell.icon.enabled = item != Potion.None;
                if (cell.icon.enabled) slots.ShowIcon(cell.icon, item);
                cell.mark.SetActive(!cell.icon.enabled);
                cell.label.color = active ? Gold : Umber;
            }
            bool hp = potion == Potion.HP;
            int now = hp ? bag.HP : bag.MP;
            int max = hp ? bag.MaxHP : bag.MaxMP;
            itemName.text = hp ? "HP 포션" : "MP 포션";
            detail.text = $"{(hp ? "체력" : "마나")}   {now} / {max}";
            int held = bag.Count(potion);
            note.text = held == 0 ? "은하슈퍼 앞에서 포션을 살 수 있어요." :
                held > 999 ? $"보유 수량   {held:N0}개" :
                assigned ? "퀵슬롯에서 같은 포션을 다시 누르면 비워요." : "위의 번호를 누르면 퀵슬롯에 등록돼요.";
            PotionButton();
        }

        void PotionButton()
        {
            waiting = bag.Remaining(potion) > 0;
            bool needed = potion == Potion.HP ? bag.HP < bag.MaxHP : bag.MP < bag.MaxMP;
            Button(bag.Count(potion) > 0 && needed && !waiting, "사용", "1개");
        }

        static void Compare(Text text, string label, int current, int next)
        {
            text.color = next > current ? Green : next < current ? Red : Ink;
            text.text = next == current ? $"{label}   {current}" : $"{label}   {current} → {next}";
        }

        int RefreshWorn(Cell[] rows)
        {
            var current = bag.Equipment;
            int count = 0;
            for (int i = 0; i < rows.Length; i++)
            {
                var slot = (GearSlot)i;
                var item = current.Worn(slot);
                if (item != Gear.None) count++;
                var row = rows[i];
                ShowGear(row.icon, item);
                row.label.text = !bag.Available ? "—" : item != Gear.None ? GearInfo.For(item, Woodi).Name : i == 0 ? "맨손" : "기본";
                row.label.color = item == Gear.None ? Umber : Ink;
                row.mark.SetActive(item == Gear.None);
            }
            return count;
        }

        void RefreshEquipment()
        {
            var current = bag.Equipment;
            int count = RefreshWorn(worn);
            equippedCount.text = $"착용   {count} / {worn.Length}";
            bool chosen = selected >= 0;
            var card = chosen ? GearInfo.At(selected, Woodi) : default;
            var old = current.Worn(card.Slot);
            bool remove = chosen && old == card.Item;
            var after = chosen ? current.Toggle(card) : current;
            // 방금 입은 뒤에는 현재 수치를 유지한다. 해제로 줄어드는 수치는 아래 안내에 따로 표시한다.
            preview = remove ? current : after;
            previewTag.SetActive(chosen && !remove);
            lastFrame = -1;
            Compare(attack, "공격력", bag.Attack, bag.AttackWith(preview));
            Compare(defence, "방어력", current.Defence, preview.Defence);
            string part = card.Slot == GearSlot.Weapon ? "무기" : card.Slot == GearSlot.Top ? "상의" : "하의";
            itemName.text = chosen ? card.Name : "착용 장비";
            detail.text = chosen ? $"{part}   ·   {(card.Slot == GearSlot.Weapon ? "공격력" : "방어력")} +{card.Bonus}" : "장비를 골라 보세요.";
            string verb = remove ? "해제" : old != Gear.None ? "교체" : "장착";
            Button(chosen && bag.Available, verb, chosen ? part : "—");
            if (!chosen) note.text = bag.RodEquipped ? bag.SelectedBait < 0 ? "낚싯대 장착 · 미끼를 선택하세요." :
                $"낚싯대 · {Fishing.Baits[bag.SelectedBait].name} {bag.Bait(bag.SelectedBait)}개" : "낚시 버튼에서 낚싯대와 미끼를 설정해요.";
            else if (remove) note.text = card.Slot == GearSlot.Weapon
                ? $"착용 중   ·   해제 시 공격력 {bag.Attack} → {bag.AttackWith(after)}"
                : $"착용 중   ·   해제 시 방어력 {current.Defence} → {after.Defence}";
            else if (card.Item == Gear.Bow) note.text = "활을 들면 기본 공격이 바뀌고 집중 사격을 써요.";
            else if (card.Item == Gear.Gloves) note.text = "잽과 스트레이트, 훅, 어퍼컷, 스웨이를 써요.";
            else note.text = old == Gear.None ? "상의와 하의는 따로 입을 수 있어요." : $"현재 착용 중   ·   {GearInfo.For(old, Woodi).Name}";
        }

        void Button(bool enabled, string label, string hint)
        {
            action.uvRect = new Rect(enabled ? 0 : 2f / 3f, 28f / 144, 1f / 3, 44f / 144);
            actionLabel.text = label;
            actionHint.text = hint;
        }

        void LateUpdate()
        {
            if (!modal.activeSelf) return;
            if (bag.Revision != revision || (page == Page.Character && profile.Changed(player))) Refresh();
            if (page == Page.Skills) return;
            if (page == Page.Supplies)
            {
                if (waiting && bag.Remaining(potion) <= 0) PotionButton();
                return;
            }

            int frame = (int)(Time.time / .16f) % 5;
            if (frame == lastFrame) return;
            lastFrame = frame;
            int direction = Directions[rotation];
            body.sprite = player.idle[direction * 5 + frame];
            Dress(bottom, preview.bottom);
            Dress(top, preview.top);
            Dress(weapon, preview.weapon);

            void Dress(Image image, Gear item)
            {
                image.sprite = player.outfit.Frame(item, direction, frame);
                image.enabled = image.sprite;
            }
        }
    }
}
