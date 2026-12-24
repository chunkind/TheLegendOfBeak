using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.SceneManagement;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed partial class OpeningMenu
    {
        public Texture2D album, hariIdle, hariGear, hariClothes;
        public WoodiAppearance woodi;

        RectTransform selection, enter, back;
        readonly RectTransform[] cards = new RectTransform[2];
        readonly Text[] names = new Text[2];
        readonly PlayerOutfit[] previews = new PlayerOutfit[2];
        readonly bool[] available = new bool[2];
        Text enterLabel;
        int choice;

        void BuildAlbum()
        {
            selection = Box(canvas.transform, "캐릭터 선택");
            var shade = Box(selection, "배경");
            Place(shade, 0, 0, 4000, 4000);
            shade.gameObject.AddComponent<Image>().color = new Color32(17, 35, 41, 213);
            var book = Box(selection, "앨범");
            Place(book, 0, 65, 560, 400);
            book.localScale = Vector3.one * .75f;
            book.gameObject.AddComponent<RawImage>().texture = album;
            var title = Box(book, "제목");
            Place(title, 0, 168, 172, 34);
            Label(title, "캐릭터 선택", 21, Paper);

            // 두 캐릭터를 확인만 해도 새 저장 기록이나 계절 시작일이 생기지 않게 한다.
            BuildCard(book, 0, "Hari", hariIdle, new PlayerOutfit { gearSheet = hariGear, clothesSheet = hariClothes });
            BuildCard(book, 1, "Woodi", woodi.idle, new PlayerOutfit {
                gearSheet = woodi.gear, clothesSheet = woodi.clothes, woodiIcons = woodi.icons });
            enter = Button("마을로 가기", true, selection);
            Place(enter, 0, -108, 268, 60);
            enterLabel = enter.GetComponentInChildren<Text>();
            back = Button("뒤로", false, selection);
            Place(back, 0, -174, 268, 50);
            selection.gameObject.SetActive(false);
        }

        void BuildCard(RectTransform book, int index, string id, Texture2D idleSheet, PlayerOutfit outfit)
        {
            previews[index] = outfit;
            var bag = new PlayerInventory(id, preview: true);
            available[index] = bag.Available;
            var card = cards[index] = Box(book, id);
            Place(card, index == 0 ? -117 : 117, 6, 212, 266);
            var body = Box(card, "앞모습");
            Place(body, 0, 103, 144, 144);
            var image = body.gameObject.AddComponent<RawImage>();
            image.texture = idleSheet;
            image.uvRect = new Rect(0, .5f, .2f, .25f);
            var gear = bag.Equipment;
            foreach (var item in new[] { gear.bottom, gear.top, gear.weapon })
            {
                var frame = outfit.Frame(item, 1, 0);
                if (!frame) continue;
                var layer = Box(body, item.ToString());
                Place(layer, 0, 0, 144, 144);
                layer.gameObject.AddComponent<Image>().sprite = frame;
            }
            var name = Box(card, "이름");
            Place(name, 0, -5, 210, 34);
            names[index] = Label(name, "", 24, Ink);
            var level = Box(card, "레벨");
            Place(level, 0, -41, 210, 32);
            Label(level, bag.Available ? $"Lv. {bag.Level}" : "저장 확인 필요", 20, Ink);
            var money = Box(card, "소지금");
            Place(money, 0, -77, 210, 32);
            Label(money, bag.Available ? $"{bag.Money:N0}원" : "—", 19, Ink);
        }

        void RefreshChoice()
        {
            for (int i = 0; i < 2; i++)
            {
                string hero = i == 0 ? "하리" : "우디";
                names[i].text = choice == i ? $"▶ {hero} ◀" : hero;
                names[i].color = choice == i ? new Color32(158, 65, 42, 255) : Ink;
            }
            enterLabel.text = !available[choice] ? "저장 확인 필요" : choice == 0 ? "하리로 시작" : "우디로 시작";
        }

        void Choose(bool tap, Vector2 point, bool confirm, bool cancel)
        {
            bool Hit(RectTransform rect) => tap && RectTransformUtility.RectangleContainsScreenPoint(rect, point);
            if (cancel || Hit(back))
            {
                selection.gameObject.SetActive(false);
                return;
            }
            var keys = Keyboard.current;
            if (Hit(cards[0]) || keys != null && keys.leftArrowKey.wasPressedThisFrame) choice = 0;
            else if (Hit(cards[1]) || keys != null && keys.rightArrowKey.wasPressedThisFrame) choice = 1;
            else if ((confirm || Hit(enter)) && available[choice])
            {
                if (!SignedIn)
                {
                    selection.gameObject.SetActive(false);
                    ShowAccount();
                    return;
                }
                loading = true;
                enterLabel.text = "불러오는 중…";
                WoodiAppearance.Pending = choice == 1 ? woodi : null;
                SceneManager.LoadSceneAsync("CliffVillage");
                return;
            }
            else return;
            RefreshChoice();
        }

        void OnDestroy()
        {
            EndTyping();
            foreach (var outfit in previews) outfit?.Dispose();
        }
    }
}
