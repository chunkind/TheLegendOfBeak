using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed partial class VillageInventory
    {
        const string MapSetting = "Beak.Settings.MiniMap";
        const string SoundSetting = "Beak.Settings.Effects";
        const string MusicSetting = "Beak.Settings.Music";
        internal static bool MusicEnabled => PlayerPrefs.GetInt(MusicSetting, 1) != 0;
        internal static bool EffectsEnabled => PlayerPrefs.GetInt(SoundSetting, 1) != 0;

        enum MenuPage { Main, Settings, Leave, Quit, Friends }
        enum Command { Friends, Resume, Info, Bag, Gear, Skills, Journal, Settings, Leave, Quit, Map, Sound, Music, Back, Confirm }
        readonly Dictionary<Command, Text> menuItems = new();
        RectTransform menuButton, menuPanel;
        Text menuTitle, menuHint;
        MenuPage menuPage;
        bool leaving;

        static RectTransform MenuBox(Transform parent, string label, int x, int y, int width, int height)
        {
            var rect = (RectTransform)new GameObject(label, typeof(RectTransform)).transform;
            rect.SetParent(parent, false);
            rect.sizeDelta = new Vector2(width, height);
            rect.anchoredPosition = new Vector2(x, y);
            return rect;
        }

        Text MenuLabel(RectTransform rect, string caption, int size, Color tint)
        {
            var text = rect.gameObject.AddComponent<Text>();
            text.font = title.font;
            text.fontSize = size;
            text.color = tint;
            text.text = caption;
            text.raycastTarget = false;
            text.alignment = TextAnchor.MiddleCenter;
            return text;
        }

        Text MenuKey(RectTransform rect, string caption, bool primary)
        {
            Paint(rect.gameObject.AddComponent<QuickSlotFrame>(), primary);
            return MenuLabel(MenuBox(rect, "Label", 0, 1, (int)rect.sizeDelta.x, (int)rect.sizeDelta.y),
                caption, 17, primary ? Paper : Ink);
        }

        void BuildMenu()
        {
            slots.MiniMap.Visible = PlayerPrefs.GetInt(MapSetting, 1) != 0;
            // 시계 오른쪽에 독립된 터치 영역을 둬 위쪽 단축 버튼과 미니맵 위치를 유지한다.
            menuButton = MenuBox(transform, "Menu", 186, -93, 60, 44);
            menuButton.anchorMin = menuButton.anchorMax = Vector2.up;
            MenuKey(menuButton, "메뉴", true);

            menuPanel = MenuBox(transform, "Game Menu", 0, 0, 344, 378);
            menuPanel.anchorMin = menuPanel.anchorMax = Vector2.zero;
            var paperFrame = menuPanel.gameObject.AddComponent<QuickSlotFrame>();
            Paint(paperFrame, false);
            paperFrame.face = Paper;
            menuTitle = MenuLabel(MenuBox(menuPanel, "Title", 0, 155, 316, 36), "", 23, Jade);
            menuHint = MenuLabel(MenuBox(menuPanel, "Hint", 0, -160, 322, 32), "", 14, Ink);
            Add(Command.Resume, "계속하기", -78, 105, true);
            Add(Command.Friends, "친구 초대 · 방문", 78, 105, true);
            BuildFriendMenu();
            Add(Command.Info, "캐릭터 정보", -78, 50);
            Add(Command.Bag, "가방", 78, 50);
            Add(Command.Gear, "장비", -78, -5);
            Add(Command.Skills, "스킬", 78, -5);
            Add(Command.Journal, "낚시 도감", -78, -60);
            Add(Command.Settings, "환경설정", 78, -60);
            bool canQuit = Application.platform != RuntimePlatform.IPhonePlayer && Application.platform != RuntimePlatform.WebGLPlayer;
            Add(Command.Leave, "메인 화면", canQuit ? -78 : 0, -115);
            if (canQuit) Add(Command.Quit, "게임 종료", 78, -115);
            Add(Command.Map, "", 0, 90);
            Add(Command.Music, "", 0, 30);
            Add(Command.Sound, "", 0, -30);
            Add(Command.Back, "돌아가기", 0, -65, true);
            Add(Command.Confirm, "", 0, 12);
            menuPanel.gameObject.SetActive(false);

            void Add(Command command, string caption, int x, int y, bool primary = false)
            {
                var rect = MenuBox(menuPanel, command.ToString(), x, y, x == 0 ? 304 : 148, 48);
                menuItems.Add(command, MenuKey(rect, caption, primary));
            }
        }

        void ShowMenu(MenuPage next)
        {
            if (menuPage == MenuPage.Friends && player.Friends.Searching) player.Friends.Stop("검색을 취소했어요.");
            friendPanel.gameObject.SetActive(next == MenuPage.Friends);
            menuPage = next;
            if (next == MenuPage.Friends)
            {
                foreach (var item in menuItems.Values) item.transform.parent.gameObject.SetActive(false);
                menuPanel.sizeDelta = new Vector2(344, 408);
                menuTitle.rectTransform.anchoredPosition = new Vector2(0, 170);
                menuHint.rectTransform.anchoredPosition = new Vector2(0, -178);
                typingCode = false;
                entered = "";
                RefreshFriends();
                FitMenu();
                return;
            }
            bool main = next == MenuPage.Main, settings = next == MenuPage.Settings;
            int height = main ? 378 : settings ? 348 : 242;
            menuPanel.sizeDelta = new Vector2(344, height);
            menuTitle.rectTransform.anchoredPosition = new Vector2(0, height / 2 - 34);
            menuHint.rectTransform.anchoredPosition = new Vector2(0, 25 - height / 2);
            menuItems[Command.Back].transform.parent.localPosition = new Vector3(0, settings ? -90 : -49, 0);
            menuTitle.text = next switch
            {
                MenuPage.Main => "게임 메뉴",
                MenuPage.Settings => "환경설정",
                MenuPage.Leave => "메인 화면으로 돌아갈까요?",
                _ => "게임을 종료할까요?"
            };
            menuHint.text = main ? $"{player.characterName}   Lv. {bag.Level}     ·     {bag.Money:N0}원" :
                settings ? "두 캐릭터에 공통으로 적용돼요." : "현재 위치와 진행 상황을 저장해요.";
            menuItems[Command.Map].text = "미니맵     " + (slots.MiniMap.Visible ? "켜짐" : "꺼짐");
            menuItems[Command.Music].text = "배경음악     " + (MusicEnabled ? "켜짐" : "꺼짐");
            menuItems[Command.Sound].text = "효과음     " + (EffectsEnabled ? "켜짐" : "꺼짐");
            menuItems[Command.Back].text = settings ? "돌아가기" : "취소";
            menuItems[Command.Confirm].text = next == MenuPage.Leave ? "저장하고 돌아가기" : "저장하고 종료";
            foreach (var pair in menuItems)
            {
                bool visible = pair.Key switch
                {
                    Command.Map or Command.Sound or Command.Music => settings,
                    Command.Back => !main,
                    Command.Confirm => !main && !settings,
                    _ => main
                };
                pair.Value.transform.parent.gameObject.SetActive(visible);
            }
            menuPanel.gameObject.SetActive(true);
            FitMenu();
        }

        void FitMenu()
        {
            Rect bounds = dialogue.Content;
            menuPanel.anchoredPosition = bounds.center;
            float fit = Mathf.Min(bounds.width / menuPanel.sizeDelta.x, bounds.height / menuPanel.sizeDelta.y);
            menuPanel.localScale = Vector3.one * Mathf.Clamp(fit, .1f, 1);
        }

        void CloseMenu()
        {
            if (editingAddress) EndAddress();
            if (player.Friends.Searching) player.Friends.Stop("검색을 취소했어요.");
            menuPanel.gameObject.SetActive(false);
            if (player.joystick) player.joystick.BlockInput(false);
        }

        bool PollMenu(bool escape, bool pressed, Vector2 point)
        {
            if (leaving) return true;
            bool Hit(RectTransform rect) => pressed && rect.gameObject.activeInHierarchy &&
                RectTransformUtility.RectangleContainsScreenPoint(rect, point);
            if (!menuPanel.gameObject.activeSelf)
            {
                if (!escape && !Hit(menuButton)) return false;
                dialogue.Clear();
                slots.CancelInput();
                if (player.joystick) player.joystick.BlockInput(true);
                ShowMenu(MenuPage.Main);
                return true;
            }
            FitMenu();
            if (menuPage == MenuPage.Friends)
            {
                PollFriends(escape || pressed && !Hit(menuPanel), pressed, point);
                return true;
            }
            if (escape || pressed && !Hit(menuPanel))
            {
                if (menuPage == MenuPage.Main) CloseMenu();
                else ShowMenu(MenuPage.Main);
                return true;
            }
            if (pressed)
                foreach (var pair in menuItems)
                    if (Hit((RectTransform)pair.Value.transform.parent))
                    {
                        RunMenu(pair.Key);
                        break;
                    }
            return true;
        }

        void RunMenu(Command command)
        {
            switch (command)
            {
                case Command.Friends: ShowMenu(MenuPage.Friends); return;
                case Command.Settings: ShowMenu(MenuPage.Settings); return;
                case Command.Back: ShowMenu(MenuPage.Main); return;
                case Command.Leave: ShowMenu(MenuPage.Leave); return;
                case Command.Quit: ShowMenu(MenuPage.Quit); return;
                case Command.Map:
                case Command.Music:
                case Command.Sound:
                    bool map = command == Command.Map;
                    string key = map ? MapSetting : command == Command.Music ? MusicSetting : SoundSetting;
                    bool enabledNow = map ? slots.MiniMap.Visible : PlayerPrefs.GetInt(key, 1) != 0;
                    PlayerPrefs.SetInt(key, enabledNow ? 0 : 1);
                    PlayerPrefs.Save();
                    if (map) slots.MiniMap.Visible = !enabledNow;
                    ShowMenu(MenuPage.Settings);
                    return;
                case Command.Confirm:
                    // 저장에 실패하면 현재 씬을 유지해 다시 시도하거나 취소할 수 있게 한다.
                    if (!player.SavePosition(true))
                    {
                        menuHint.text = "저장하지 못했어요. 다시 시도해 주세요.";
                        return;
                    }
                    leaving = true;
                    if (menuPage == MenuPage.Leave) OpeningMenu.ReturnToTitle();
                    else
                    {
#if UNITY_EDITOR
                        UnityEditor.EditorApplication.isPlaying = false;
#else
                        Application.Quit();
#endif
                    }
                    return;
            }
            CloseMenu();
            switch (command)
            {
                case Command.Info: Open(Page.Character); break;
                case Command.Bag: Open(Page.Supplies); break;
                case Command.Gear: Open(Page.Equipment); break;
                case Command.Skills: Open(Page.Skills); break;
                case Command.Journal: dialogue.OpenJournal(player, slots); break;
            }
        }
    }
}
