using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed partial class VillageInventory
    {
        RectTransform friendPanel, pad;
        readonly RectTransform[] digits = new RectTransform[12];
        Text friendCode, primary, secondary, third, returnKey;
        bool typingCode, editingAddress;
        string draft;
        TouchScreenKeyboard mobile;
        Keyboard desktop;
        bool serverMode;
        string entered;
        int lastSeconds, lastCount;
        string lastStatus;

        void BuildFriendMenu()
        {
            friendPanel = MenuBox(menuPanel, "Friends", 0, 0, 330, 320);
            friendCode = MenuLabel(MenuBox(friendPanel, "Code", 0, 126, 320, 36), "", 24, Ink);
            primary = MenuKey(MenuBox(friendPanel, "Primary", 0, 63, 300, 48), "", true);
            secondary = MenuKey(MenuBox(friendPanel, "Secondary", 0, 6, 300, 48), "", false);
            third = MenuKey(MenuBox(friendPanel, "Third", 0, -51, 300, 48), "", false);
            returnKey = MenuKey(MenuBox(friendPanel, "Back", 0, -123, 300, 48), "돌아가기", false);
            pad = MenuBox(friendPanel, "Keypad", 0, 0, 308, 202);
            for (int i = 0; i < digits.Length; i++)
            {
                string key = i switch { 9 => "지우기", 10 => "0", 11 => "붙여넣기", _ => (i + 1).ToString() };
                digits[i] = MenuBox(pad, key, (i % 3 - 1) * 102, 78 - i / 3 * 49, 96, 45);
                MenuKey(digits[i], key, false);
            }
            friendCode.resizeTextForBestFit = true;
            friendCode.resizeTextMinSize = 10;
            friendCode.resizeTextMaxSize = 24;
            friendPanel.gameObject.SetActive(false);
        }

        void RefreshFriends()
        {
            var session = player.Friends;
            lastSeconds = session.SecondsLeft;
            lastCount = session.Count;
            lastStatus = session.Status;
            bool keypad = typingCode && !session.Searching;
            bool room = session.Hosting || session.Visiting;
            menuTitle.text = session.Visiting ? "친구 월드" : session.Hosting ? "내 월드" :
                keypad ? "초대 코드 입력" : "친구 초대 · 방문";
            friendCode.text = keypad ? entered.PadRight(8, '_') :
                session.Searching ? "친구 찾는 중…" : session.Code ??
                (room ? $"함께하는 인원  {session.Count} / {FriendSession.Capacity}" :
                    session.UseServer ? session.Address : "같은 Wi-Fi에서 만나기");
            pad.gameObject.SetActive(keypad);
            primary.transform.parent.gameObject.SetActive(!session.Searching);
            secondary.transform.parent.gameObject.SetActive(!typingCode && !session.Visiting && (!room || session.Code != null));
            third.transform.parent.gameObject.SetActive(session.Code != null || !room && !typingCode && !session.Searching);
            primary.text = session.Visiting ? "내 월드로 돌아가기" : session.Hosting ? "새 코드 받기" :
                keypad ? "방문하기" : "초대 코드 받기";
            secondary.text = session.Hosting ? "코드 복사" : "친구 월드 방문";
            third.text = room ? "새 초대 닫기" : "서버 주소 · 연결 설정";
            returnKey.text = session.Searching ? "검색 취소" : "돌아가기";
            Place(primary, keypad ? 78 : 0, keypad ? -127 : 63);
            Place(returnKey, keypad ? -78 : 0, keypad ? -127 : -123);
            menuHint.text = session.Code != null ? $"함께하는 인원  {session.Count} / 8    ·    남은 시간 {lastSeconds / 60}:{lastSeconds % 60:00}" :
                session.Status ?? "숫자 8자리로 초대할 수 있어요.";

            static void Place(Text text, int x, int y)
            {
                var rect = (RectTransform)text.transform.parent;
                rect.anchoredPosition = new Vector2(x, y);
                rect.sizeDelta = text.rectTransform.sizeDelta = new Vector2(x == 0 ? 300 : 144, 48);
            }
        }

        void TypeAddress(char ch)
        {
            if (ch == '\b' && draft.Length > 0) draft = draft.Substring(0, draft.Length - 1);
            else if (draft.Length < 259 && (char.IsLetterOrDigit(ch) || ch == '.' || ch == '-' || ch == ':'))
                draft += ch;
        }

        void EndAddress()
        {
            if (desktop != null) desktop.onTextInput -= TypeAddress;
            if (mobile != null) mobile.active = false;
            desktop = null;
            mobile = null;
            editingAddress = false;
        }

        void OnDestroy() => EndAddress();

        internal void FinishVisit()
        {
            Close();
            typingCode = false;
            entered = "";
        }

        void PollFriends(bool cancel, bool tap, Vector2 point)
        {
            var session = player.Friends;
            bool Hit(Transform key) => tap && key.gameObject.activeInHierarchy &&
                RectTransformUtility.RectangleContainsScreenPoint((RectTransform)key, point);
            if (editingAddress)
            {
                if (mobile != null) draft = mobile.text;
                if (cancel || Hit(returnKey.transform.parent) || mobile?.status == TouchScreenKeyboard.Status.Canceled)
                {
                    EndAddress();
                    RefreshFriends();
                    return;
                }
                if (Hit(secondary.transform.parent))
                {
                    serverMode = !serverMode;
                    secondary.text = serverMode ? "연결 방식    게임 서버" : "연결 방식    같은 Wi-Fi";
                }
                if (Hit(third.transform.parent)) draft = (GUIUtility.systemCopyBuffer ?? "").Trim();
                if (Hit(primary.transform.parent) || Keyboard.current?.enterKey.wasPressedThisFrame == true ||
                    mobile?.status == TouchScreenKeyboard.Status.Done)
                {
                    if (serverMode && !FriendSession.ParseAddress(draft, out _, out _))
                    {
                        menuHint.text = "주소 예시    192.168.0.10:8989";
                        if (mobile != null && !mobile.active) mobile = null;
                        return;
                    }
                    if (serverMode) session.Address = draft.Trim();
                    session.UseServer = serverMode;
                    PlayerPrefs.SetString(FriendSession.AddressKey, session.Address);
                    PlayerPrefs.SetInt(FriendSession.ModeKey, serverMode ? 1 : 0);
                    PlayerPrefs.Save();
                    EndAddress();
                    RefreshFriends();
                    menuHint.text = "연결 설정을 저장했어요.";
                    return;
                }
                if (Hit(friendCode.transform) && TouchScreenKeyboard.isSupported)
                    mobile = TouchScreenKeyboard.Open(draft, TouchScreenKeyboardType.URL, false);
                friendCode.text = draft.Length == 0 ? "주소를 입력하세요" : draft;
                return;
            }
            var keyboard = Keyboard.current;
            if (!cancel && !tap && !(typingCode && keyboard != null && keyboard.anyKey.wasPressedThisFrame))
            {
                if (session.Status != lastStatus || session.Count != lastCount ||
                    session.Code != null && session.SecondsLeft != lastSeconds) RefreshFriends();
                return;
            }
            if (cancel || Hit(returnKey.transform.parent))
            {
                if (session.Searching) session.Stop("검색을 취소했어요.");
                else if (typingCode) typingCode = false;
                else { ShowMenu(MenuPage.Main); return; }
            }
            else if (session.Searching) { RefreshFriends(); return; }
            else if (typingCode)
            {
                var keys = Keyboard.current;
                bool Down(Key key) => keys != null && keys[key].wasPressedThisFrame;
                for (int i = 0; i < 10; i++)
                    if (entered.Length < 8 && (Hit(digits[i == 0 ? 10 : i - 1]) ||
                        Down(i == 0 ? Key.Digit0 : (Key)((int)Key.Digit1 + i - 1)) || Down((Key)((int)Key.Numpad0 + i)))) entered += i;
                if ((Down(Key.Backspace) || Hit(digits[9])) && entered.Length > 0)
                    entered = entered.Substring(0, entered.Length - 1);
                if (Hit(digits[11]) || keys != null && keys.ctrlKey.isPressed && Down(Key.V))
                {
                    string value = (GUIUtility.systemCopyBuffer ?? "").Trim();
                    if (value.Length == 8 && System.Array.TrueForAll(value.ToCharArray(), c => c >= '0' && c <= '9'))
                        entered = value;
                    else { menuHint.text = "숫자 8자리를 복사해 주세요."; return; }
                }
                if (Hit(primary.transform.parent) || Down(Key.Enter))
                {
                    if (entered.Length != 8) { menuHint.text = "숫자 8자리를 입력해 주세요."; return; }
                    session.Join(entered, Time.realtimeSinceStartupAsDouble);
                }
            }
            else if (Hit(primary.transform.parent))
            {
                if (session.Visiting) session.Stop("내 월드로 돌아왔어요.");
                else session.Host(Time.realtimeSinceStartupAsDouble);
            }
            else if (Hit(secondary.transform.parent))
            {
                if (session.Hosting && session.Code == null) { RefreshFriends(); return; }
                if (session.Code != null)
                {
                    GUIUtility.systemCopyBuffer = session.Code;
                    menuHint.text = "초대 코드를 복사했어요.";
                    return;
                }
                entered = "";
                typingCode = true;
            }
            else if (Hit(third.transform.parent))
            {
                if (session.Hosting) session.Lock();
                else
                {
                    editingAddress = true;
                    serverMode = session.UseServer;
                    draft = session.Address;
                    menuTitle.text = "서버 연결 설정";
                    friendCode.text = draft;
                    primary.text = "저장";
                    secondary.text = serverMode ? "연결 방식    게임 서버" : "연결 방식    같은 Wi-Fi";
                    third.text = "주소 붙여넣기";
                    returnKey.text = "취소";
                    menuHint.text = "주소를 눌러 입력  ·  기본 포트 8989";
                    if (!TouchScreenKeyboard.isSupported)
                    {
                        desktop = Keyboard.current;
                        if (desktop != null) desktop.onTextInput += TypeAddress;
                    }
                    return;
                }
            }
            RefreshFriends();
        }
    }
}
