using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed class VillageShop : MonoBehaviour
    {
        public enum Action { Stay, Talk, Close }

        [System.Serializable]
        public class Row
        {
            public Potion item;
            public RectTransform area;
            public RawImage selection;
            public Text name, owned, price;
        }

        public RectTransform paper, close, talk;
        public Image buyTab, sellTab;
        public Text buyLabel, sellLabel;
        public Row[] rows;
        public Text minus, plus, maximum, quantity, money, message;
        public RawImage trade;
        public Text tradeLabel, total;

        static readonly Color Ink = new Color32(80, 51, 56, 255);
        static readonly Color Jade = new Color32(31, 69, 63, 255);
        static readonly Color Paper = new Color32(255, 240, 191, 255);
        static readonly Color Tan = new Color32(228, 191, 146, 255);
        static readonly Color Muted = new Color32(132, 80, 62, 255);
        static readonly Color Red = new Color32(180, 65, 52, 255);

        PlayerInventory bag;
        bool selling;
        int selected, amount;

        public void Open(PlayerInventory inventory, RectTransform safeArea, Rect content)
        {
            bag = inventory;
            selling = false;
            selected = 0;
            amount = 1;
            gameObject.SetActive(true);
            Fit(safeArea, content);
            Refresh();
        }

        // 배경은 화면 전체를 덮고, 장부만 대화창과 같은 영역에 맞춘다.
        public void Fit(RectTransform safeArea, Rect content)
        {
            paper.anchoredPosition = safeArea.anchoredPosition + content.center - safeArea.rect.size * .5f;
            float scale = Mathf.Min(1, Mathf.Min(content.width / paper.sizeDelta.x, content.height / paper.sizeDelta.y));
            paper.localScale = Vector3.one * Mathf.Max(.1f, scale);
        }

        void SetTab(bool sell)
        {
            selling = sell;
            // 판매할 때는 현재 고른 물건이 없으면 보유 중인 첫 물건을 선택한다.
            if (sell && bag.Count(rows[selected].item) == 0)
            {
                for (int i = 0; i < rows.Length; ++i)
                    if (bag.Count(rows[i].item) > 0) { selected = i; break; }
            }
            Select(selected);
        }

        void Select(int index)
        {
            selected = index;
            amount = 1;
            Refresh();
        }

        void Refresh()
        {
            buyTab.color = selling ? Tan : Jade;
            sellTab.color = selling ? Jade : Tan;
            buyLabel.color = selling ? Ink : Paper;
            sellLabel.color = selling ? Paper : Ink;
            int price = PlayerInventory.Price(selling);
            for (int i = 0; i < rows.Length; ++i)
            {
                Row row = rows[i];
                row.selection.enabled = i == selected;
                row.name.color = i == selected ? Red : Ink;
                row.owned.text = bag.Available ? $"보유 {bag.Count(row.item):N0}개" : "보유 —";
                row.price.text = $"{price}원";
            }

            Potion item = rows[selected].item;
            int limit = bag.Limit(item, selling);
            amount = limit == 0 ? 0 : Mathf.Clamp(amount, 1, limit);
            quantity.text = $"{amount:N0}개";
            minus.color = amount > 1 ? Ink : Muted;
            plus.color = maximum.color = amount < limit ? Ink : Muted;
            money.text = bag.Available ? $"{bag.Money:N0}원" : "—";
            tradeLabel.text = selling ? "판매" : "구매";
            total.text = amount > 0 ? $"{price * amount:N0}원" : "불가";
            // 기존 상점 시트의 왼쪽에는 기본 버튼, 오른쪽에는 비활성 버튼이 있다.
            var uv = trade.uvRect;
            uv.x = limit == 0 ? 2f / 3f : 0;
            trade.uvRect = uv;

            message.color = Red;
            if (!bag.Available) message.text = "소지품 기록을 불러올 수 없어요.";
            else if (limit == 0 && selling && bag.Count(item) == 0) message.text = "판매할 포션이 없어요.";
            else if (limit == 0 && !selling && bag.Money < price) message.text = "소지금이 부족해요.";
            else if (limit == 0) message.text = "더 이상 보유할 수 없어요.";
            else
            {
                message.color = Muted;
                message.text = Application.isMobilePlatform
                    ? "물건과 수량을 고른 후 아래 버튼을 눌러 주세요."
                    : "Tab 구매·판매   ↑↓ 선택   ←→ 수량   Space 거래";
            }
        }

        void Trade()
        {
            Row row = rows[selected];
            if (amount == 0)
            {
                Refresh();
                return;
            }
            int count = amount;
            if (!bag.TryTrade(row.item, selling, count))
            {
                Refresh();
                message.color = Red;
                message.text = "저장하지 못해 거래를 취소했어요.";
                return;
            }

            // 여러 개를 거래한 뒤 같은 수량을 실수로 다시 주문하지 않도록 한 개로 되돌린다.
            amount = 1;
            Refresh();
            int price = count * PlayerInventory.Price(selling);
            message.color = Jade;
            message.text = $"{row.name.text} {count:N0}개 {(selling ? "판매" : "구매")} 완료   {(selling ? "+" : "-")}{price:N0}원";
        }

        // 대화창에서 받은 한 번의 입력으로 한 가지 동작만 처리한다.
        public Action HandleInput(Keyboard keys, bool pressed, Vector2 point)
        {
            bool Hit(RectTransform area) => pressed && RectTransformUtility.RectangleContainsScreenPoint(area, point);
            bool KeyDown(Key key) => keys != null && keys[key].wasPressedThisFrame;

            if (Hit(close) || KeyDown(Key.Escape)) return Action.Close;
            if (Hit(talk) || KeyDown(Key.T)) return Action.Talk;
            if (Hit(buyTab.rectTransform)) SetTab(false);
            else if (Hit(sellTab.rectTransform)) SetTab(true);
            else if (KeyDown(Key.Tab)) SetTab(!selling);
            else if (KeyDown(Key.W) || KeyDown(Key.UpArrow)) Select((selected + rows.Length - 1) % rows.Length);
            else if (KeyDown(Key.S) || KeyDown(Key.DownArrow)) Select((selected + 1) % rows.Length);
            else if (Hit(minus.rectTransform) || KeyDown(Key.A) || KeyDown(Key.LeftArrow)) { amount--; Refresh(); }
            else if (Hit(plus.rectTransform) || KeyDown(Key.D) || KeyDown(Key.RightArrow)) { amount++; Refresh(); }
            else if (Hit(maximum.rectTransform)) { amount = bag.Limit(rows[selected].item, selling); Refresh(); }
            else if (Hit(trade.rectTransform) || KeyDown(Key.Space) || KeyDown(Key.Enter)) Trade();
            else if (pressed)
            {
                for (int i = 0; i < rows.Length; ++i)
                {
                    if (!Hit(rows[i].area)) continue;
                    Select(i);
                    break;
                }
            }

            return Action.Stay;
        }
    }
}
