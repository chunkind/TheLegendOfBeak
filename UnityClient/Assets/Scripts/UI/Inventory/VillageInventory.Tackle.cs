using UnityEngine;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed partial class VillageInventory
    {
        RectTransform tackleButton, tacklePanel, tackleDone;
        readonly RectTransform[] tackleRows = new RectTransform[1 + Fishing.Baits.Length];
        readonly Text[] tackleLabels = new Text[1 + Fishing.Baits.Length];
        Text tackleHint;

        void BuildTackle()
        {
            tackleButton = MenuBox(paper, "낚시 장비", -124, 230, 100, 42);
            MenuKey(tackleButton, "낚시", true);
            tacklePanel = MenuBox(paper, "낚시", 0, 0, 384, 414);
            Paint(tacklePanel.gameObject.AddComponent<QuickSlotFrame>(), false);
            MenuLabel(MenuBox(tacklePanel, "제목", 0, 169, 356, 36), "낚싯대와 미끼", 22, Ink);
            for (int i = 0; i < tackleRows.Length; i++)
            {
                tackleRows[i] = MenuBox(tacklePanel, "장비", 0, 113 - 57 * i, 340, 50);
                tackleLabels[i] = MenuKey(tackleRows[i], "", false);
            }
            tackleHint = MenuLabel(MenuBox(tacklePanel, "안내", 0, -114, 350, 50), "", 15, Ink);
            tackleDone = MenuBox(tacklePanel, "닫기", 0, -166, 180, 44);
            MenuKey(tackleDone, "완료", true);
            tacklePanel.gameObject.SetActive(false);
            tackleButton.gameObject.SetActive(false);
        }

        void ShowTackle(string message = null)
        {
            for (int i = 0; i < tackleRows.Length; i++)
            {
                bool chosen = i == 0 ? bag.RodEquipped : bag.SelectedBait == i - 1;
                Paint(tackleRows[i].GetComponent<QuickSlotFrame>(), chosen);
                tackleLabels[i].color = chosen ? Gold : Ink;
                tackleLabels[i].text = i == 0 ? "대나무 낚싯대    " + (!bag.HasRod ? "미보유" : chosen ? "장착 중 · 해제" : "장착") :
                    $"{Fishing.Baits[i - 1].name}   {bag.Bait(i - 1)}개    {(chosen ? "선택 중" : "선택")}";
            }
            tackleHint.text = message ?? (!bag.HasRod ? bag.TackleHint : !bag.RodEquipped ? "낚싯대를 눌러 장착하세요." :
                bag.SelectedBait < 0 ? "사용할 미끼를 고르세요." : bag.Bait(bag.SelectedBait) == 0 ?
                "선택한 미끼를 다 썼어요." : "물가에서 공격 버튼을 눌러 던지세요.");
        }

        void SelectTackle(int row)
        {
            if (!bag.HasRod) { ShowTackle(); return; }
            if (row > 0 && bag.Bait(row - 1) == 0)
            {
                ShowTackle("낚시용품점 (38, 62)에서 미끼를 구입하세요.");
                return;
            }
            bool ok = row == 0 ? bag.SetTackle(!bag.RodEquipped, bag.SelectedBait) :
                bag.SetTackle(bag.RodEquipped, row - 1);
            Refresh();
            ShowTackle(ok ? null : "장비를 저장하지 못했어요.");
        }
    }
}
