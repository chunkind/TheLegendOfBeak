using System;
using System.Collections;
using System.Text;
using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.Networking;
using UnityEngine.UI;

namespace Beak.World
{
    public sealed partial class OpeningMenu
    {
        const string AuthUrl = "https://chunkind.com/api/auth/";
        [Serializable] sealed class Credentials { public string email, password; }
        [Serializable] sealed class LoginReply { public string accessToken, email; public int expiresIn; }

        // 비밀번호와 토큰은 기기 저장 파일이나 로그에 남기지 않는다.
        static string accessToken, accountEmail;
        static DateTime expires;
        static bool SignedIn => !string.IsNullOrEmpty(accessToken) && DateTime.UtcNow < expires;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void ForgetAccount()
        {
            accessToken = accountEmail = null;
            expires = default;
        }

        RectTransform account, submit, changeMode, closeAccount;
        readonly RectTransform[] fields = new RectTransform[3];
        readonly Text[] captions = new Text[3];
        readonly string[] draft = { "", "", "" };
        Text heading, notice, submitLabel, modeLabel;
        bool registering, pending, connected;
        int editing = -1;
        Keyboard typingKeyboard;
        TouchScreenKeyboard mobileInput;

        void BuildAccount()
        {
            account = Box(canvas.transform, "CK World");
            var shade = Box(account, "배경");
            Place(shade, 0, 0, 4000, 4000);
            shade.gameObject.AddComponent<Image>().color = new Color32(12, 27, 34, 208);
            var panel = Box(account, "계정");
            Place(panel, 0, 26, 392, 532);
            var frame = panel.gameObject.AddComponent<QuickSlotFrame>();
            frame.face = new Color32(31, 69, 63, 255);
            frame.edge = Ink;
            frame.highlight = Gold;
            frame.shadow = Ink;
            Text Line(string title, int y, int height, int size, Color tint)
            {
                var rect = Box(panel, title);
                Place(rect, 0, y, 350, height);
                return Label(rect, title, size, tint);
            }
            heading = Line("CK World", 219, 40, 24, Gold);
            for (int i = 0; i < fields.Length; i++)
            {
                var rect = fields[i] = Box(panel, "입력 " + i);
                Place(rect, 0, 150 - 62 * i, 330, 50);
                rect.gameObject.AddComponent<Image>().color = Paper;
                var inset = Box(rect, "내용");
                Place(inset, 0, 0, 306, 44);
                captions[i] = Label(inset, "", 17, Ink);
                captions[i].alignment = TextAnchor.MiddleLeft;
            }
            notice = Line("", -34, 58, 16, Paper);
            submit = Button("로그인", true, panel);
            Place(submit, 0, -99, 330, 56);
            submitLabel = submit.GetComponentInChildren<Text>();
            changeMode = Button("회원가입", false, panel);
            Place(changeMode, -85, -163, 160, 48);
            modeLabel = changeMode.GetComponentInChildren<Text>();
            closeAccount = Button("뒤로", false, panel);
            Place(closeAccount, 85, -163, 160, 48);
            Line("캐릭터는 이 기기에 저장됩니다", -222, 34, 15, Paper);
            account.gameObject.SetActive(false);
        }

        void ShowAccount()
        {
            if (!SignedIn) ForgetAccount();
            account.gameObject.SetActive(true);
            AccountMode(false);
        }

        void AccountMode(bool signup, string message = "")
        {
            EndTyping();
            registering = signup;
            connected = SignedIn;
            draft[1] = draft[2] = "";
            heading.text = connected ? "CK World 계정" : signup ? "CK World 회원가입" : "CK World 로그인";
            submitLabel.text = connected ? "캐릭터 선택" : signup ? "가입하기" : "로그인";
            modeLabel.text = connected ? "로그아웃" : signup ? "로그인으로" : "회원가입";
            notice.text = message;
            for (int i = 0; i < fields.Length; i++)
                fields[i].gameObject.SetActive(i == 0 || !connected && (signup || i == 1));
            RefreshFields();
        }

        void RefreshFields()
        {
            for (int i = 0; i < fields.Length; i++)
            {
                string value = connected && i == 0 ? accountEmail : draft[i];
                if (i != 0) value = new string('*', value.Length);
                if (value.Length > 24) value = "..." + value.Substring(value.Length - 21);
                if (value.Length == 0)
                    value = i == 0 ? "이메일" : i == 2 ? "비밀번호 확인" : registering ? "비밀번호 (10~128자)" : "비밀번호";
                captions[i].text = value + (editing == i ? " |" : "");
                captions[i].supportRichText = false;
            }
        }

        void EndTyping()
        {
            if (typingKeyboard != null) typingKeyboard.onTextInput -= TypeCharacter;
            typingKeyboard = null;
            if (mobileInput != null) mobileInput.active = false;
            mobileInput = null;
            editing = -1;
        }

        void Edit(int index)
        {
            EndTyping();
            editing = index;
            if (TouchScreenKeyboard.isSupported)
                mobileInput = TouchScreenKeyboard.Open(draft[index],
                    index == 0 ? TouchScreenKeyboardType.EmailAddress : TouchScreenKeyboardType.Default,
                    false, false, index != 0, false, "", index == 0 ? 254 : 128);
            else if ((typingKeyboard = Keyboard.current) != null)
                typingKeyboard.onTextInput += TypeCharacter;
            RefreshFields();
        }

        void TypeCharacter(char c)
        {
            if (editing < 0) return;
            if (c == '\b' && draft[editing].Length > 0) draft[editing] = draft[editing][..^1];
            else if (!char.IsControl(c) && draft[editing].Length < (editing == 0 ? 254 : 128))
                draft[editing] += c;
            RefreshFields();
        }

        void AccountInput(bool tap, Vector2 point, bool cancel)
        {
            if (pending) return;
            bool Hit(RectTransform rect) => tap && RectTransformUtility.RectangleContainsScreenPoint(rect, point);
            if (mobileInput != null)
            {
                if (mobileInput.status != TouchScreenKeyboard.Status.Canceled)
                    draft[editing] = mobileInput.text;
                if (mobileInput.status != TouchScreenKeyboard.Status.Visible) EndTyping();
                RefreshFields();
                return;
            }
            if (cancel || Hit(closeAccount))
            {
                EndTyping();
                draft[1] = draft[2] = "";
                account.gameObject.SetActive(false);
                return;
            }
            if (Hit(changeMode))
            {
                if (connected) StartCoroutine(RequestAccount("logout"));
                else AccountMode(!registering);
                return;
            }
            if (!connected)
            {
                for (int i = 0; i < (registering ? 3 : 2); i++)
                    if (Hit(fields[i])) { Edit(i); return; }
                if (typingKeyboard != null && typingKeyboard.tabKey.wasPressedThisFrame)
                {
                    Edit((editing + 1) % (registering ? 3 : 2));
                    return;
                }
            }
            if (!Hit(submit) && Keyboard.current?.enterKey.wasPressedThisFrame != true) return;
            EndTyping();
            RefreshFields();
            if (connected) StartCoroutine(RequestAccount("me"));
            else if (!draft[0].Contains("@") || string.IsNullOrWhiteSpace(draft[1]))
                notice.text = "이메일과 비밀번호를 입력해 주세요";
            else if (registering && draft[1].Length < 10) notice.text = "비밀번호는 10자 이상 입력해 주세요";
            else if (registering && draft[1] != draft[2]) notice.text = "비밀번호가 일치하지 않아요";
            else StartCoroutine(RequestAccount(registering ? "signup" : "login"));
        }

        IEnumerator RequestAccount(string action)
        {
            pending = true;
            notice.text = "서버에 연결하는 중...";
            using var request = new UnityWebRequest(AuthUrl + action, action == "me" ? "GET" : "POST");
            request.downloadHandler = new DownloadHandlerBuffer();
            request.timeout = 15;
            request.redirectLimit = 0;
            if (action == "login" || action == "signup")
            {
                var body = JsonUtility.ToJson(new Credentials { email = draft[0].Trim(), password = draft[1] });
                request.uploadHandler = new UploadHandlerRaw(Encoding.UTF8.GetBytes(body));
                request.SetRequestHeader("Content-Type", "application/json");
                draft[1] = draft[2] = "";
                RefreshFields();
            }
            else request.SetRequestHeader("Authorization", "Bearer " + accessToken);
            yield return request.SendWebRequest();
            pending = false;
            long code = request.responseCode;
            if (action == "logout")
            {
                ForgetAccount();
                draft[0] = "";
                AccountMode(false, code == 204 || code == 401 ? "로그아웃했어요" : "기기에서만 로그아웃했어요");
                yield break;
            }
            if (action == "me" && code == 401)
            {
                ForgetAccount();
                AccountMode(false, "로그인이 만료됐어요. 다시 로그인해 주세요");
                yield break;
            }
            if (action == "signup" && code == 201)
            {
                AccountMode(false, "가입이 완료됐어요. 로그인해 주세요");
                yield break;
            }
            if (request.result != UnityWebRequest.Result.Success || code != 200)
            {
                notice.text = code switch {
                    400 => "이메일 형식과 비밀번호를 확인해 주세요",
                    401 => "이메일 또는 비밀번호가 맞지 않아요",
                    409 => "이미 가입한 이메일이에요",
                    _ => "연결할 수 없어요. 잠시 후 다시 시도해 주세요"
                };
                yield break;
            }
            if (action == "login")
            {
                LoginReply reply = null;
                try { reply = JsonUtility.FromJson<LoginReply>(request.downloadHandler.text); }
                catch (ArgumentException) { }
                if (string.IsNullOrEmpty(reply?.accessToken) || string.IsNullOrEmpty(reply.email) ||
                    reply.expiresIn <= 0 || reply.expiresIn > 86400)
                {
                    notice.text = "로그인 응답을 확인할 수 없어요";
                    yield break;
                }
                accountEmail = reply.email;
                accessToken = reply.accessToken;
                expires = DateTime.UtcNow.AddSeconds(reply.expiresIn);
            }
            if (!SignedIn) { ShowAccount(); yield break; }
            account.gameObject.SetActive(false);
            selection.gameObject.SetActive(true);
            RefreshChoice();
        }
    }
}
