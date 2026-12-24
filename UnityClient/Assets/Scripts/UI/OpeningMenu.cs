using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;
using UnityEngine.Video;

namespace Beak.World
{
    public sealed partial class OpeningMenu : MonoBehaviour
    {
        public Texture2D town;
        public VideoClip intro;
        public Font font;

        Canvas canvas;
        RectTransform menu, start, replay, picture, dock, skip;
        RawImage movie;
        VideoPlayer player;
        Rect safe;
        Vector2 screen;
        float deadline;
        bool loading;
        static readonly Color32 Ink = new(38, 31, 41, 255);
        static readonly Color32 Paper = new(255, 246, 227, 255);
        static readonly Color32 Gold = new(255, 213, 123, 255);

        static RectTransform Box(Transform parent, string title)
        {
            var rect = (RectTransform)new GameObject(title, typeof(RectTransform)).transform;
            rect.SetParent(parent, false);
            return rect;
        }

        static void Place(RectTransform rect, float x, float y, float width, float height)
        {
            rect.sizeDelta = new Vector2(width, height);
            rect.anchoredPosition = new Vector2(x, y);
        }

        Text Label(RectTransform parent, string value, int size, Color tint)
        {
            var rect = Box(parent, value);
            rect.anchorMin = Vector2.zero;
            rect.anchorMax = Vector2.one;
            rect.sizeDelta = Vector2.zero;
            var text = rect.gameObject.AddComponent<Text>();
            text.font = font;
            text.text = value;
            text.fontSize = size;
            text.color = tint;
            text.alignment = TextAnchor.MiddleCenter;
            return text;
        }

        RectTransform Button(string title, bool primary, RectTransform parent = null)
        {
            var rect = Box(parent ? parent : dock, title);
            var frame = rect.gameObject.AddComponent<QuickSlotFrame>();
            frame.edge = Ink;
            frame.face = primary ? Gold : new Color32(49, 116, 124, 255);
            frame.shadow = primary ? new Color32(179, 102, 58, 255) : new Color32(23, 57, 64, 255);
            frame.highlight = primary ? Paper : new Color32(122, 182, 169, 255);
            Label(rect, title, primary ? 22 : 16, primary ? Ink : Paper);
            return rect;
        }

        static bool returning;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void ResetReturn() => returning = false;

        internal static void ReturnToTitle()
        {
            returning = true;
            UnityEngine.SceneManagement.SceneManager.LoadSceneAsync("Opening");
        }

        void Awake()
        {
            canvas = Box(transform, "시작 화면").gameObject.AddComponent<Canvas>();
            canvas.renderMode = RenderMode.ScreenSpaceOverlay;
            canvas.pixelPerfect = true;
            menu = Box(canvas.transform, "타이틀");
            picture = Box(menu, "마을");
            picture.gameObject.AddComponent<RawImage>().texture = town;
            dock = Box(menu, "메뉴");
            dock.gameObject.AddComponent<Image>().color = new Color32(31, 69, 63, 255);
            var trim = Box(dock, "금색 띠");
            trim.anchorMin = new Vector2(0, 1);
            trim.anchorMax = Vector2.one;
            Place(trim, 0, -2, 0, 4);
            trim.gameObject.AddComponent<Image>().color = Gold;
            start = Button("게임 시작", true);
            replay = Button("인트로 다시 보기", false);
            movie = Box(canvas.transform, "영상").gameObject.AddComponent<RawImage>();
            movie.enabled = false;
            skip = Box(canvas.transform, "안내");
            Label(skip, "화면을 누르면 건너뜁니다", 14, Paper);
            BuildAlbum();
            BuildAccount();
            Layout();
            // 마을에서 돌아오는 경우에도 앨범은 최신 저장 기록으로 다시 구성한다.
            if (returning)
            {
                returning = false;
                ShowMenu();
            }
            else PlayIntro();
        }

        void Layout()
        {
            safe = Screen.safeArea;
            screen = new Vector2(Screen.width, Screen.height);
            if (safe.width <= 0 || safe.height <= 0) safe = new Rect(Vector2.zero, screen);
            float scale = Mathf.Max(.01f, Mathf.Min(safe.width / 432, safe.height / 720));
            canvas.scaleFactor = scale;
            var center = (safe.center - screen * .5f) / scale;
            float h = safe.height / scale;
            float w = screen.x / scale;
            // 원본 가운데 432픽셀에 제목이 모두 들어온다. 긴 화면에서는 하단 여백을 메뉴에 배분한다.
            float art = Mathf.Min(600, h - 160);
            float bottom = safe.yMin / scale;
            Place(account, center.x, center.y, safe.width / scale, h);
            Place(selection, center.x, center.y, safe.width / scale, h);
            Place(menu, center.x, center.y, safe.width / scale, h);
            Place(picture, 0, (h - art) / 2, art * town.width / town.height, art);
            Place(dock, 0, -(art + bottom) / 2, w + 2 * Mathf.Abs(center.x), h - art + bottom);
            Place(start, 0, 31 + bottom / 2, 268, 60);
            Place(replay, 0, -32 + bottom / 2, 268, 50);
            Place(skip, center.x, center.y - h / 2 + 38, 360, 44);
            float ratio = intro && intro.height > 0 ? (float)intro.width / intro.height : 1;
            float width = Mathf.Min(safe.width / scale, (h - 120) * ratio);
            Place(movie.rectTransform, center.x, center.y, width, width / ratio);
        }

        void PlayIntro()
        {
            if (!intro)
            {
                ShowMenu();
                replay.gameObject.SetActive(false);
                return;
            }
            menu.gameObject.SetActive(false);
            skip.gameObject.SetActive(true);
            player = gameObject.AddComponent<VideoPlayer>();
            player.playOnAwake = false;
            player.renderMode = VideoRenderMode.APIOnly;
            player.audioOutputMode = VideoAudioOutputMode.Direct;
            player.clip = intro;
            player.loopPointReached += Finished;
            player.errorReceived += Failed;
            deadline = Time.unscaledTime + 10;
            player.Play();
        }

        void Finished(VideoPlayer source)
        {
            if (source == player) ShowMenu();
        }

        void Failed(VideoPlayer source, string message)
        {
            Debug.LogWarning("인트로 재생 실패 " + message);
            Finished(source);
        }

        void ShowMenu()
        {
            movie.enabled = false;
            movie.texture = null;
            if (player)
            {
                player.loopPointReached -= Finished;
                player.errorReceived -= Failed;
                player.Stop();
                Destroy(player);
                player = null;
            }
            skip.gameObject.SetActive(false);
            menu.gameObject.SetActive(true);
        }

        void Update()
        {
            if (screen.x != Screen.width || screen.y != Screen.height || safe != Screen.safeArea) Layout();
            if (loading) return;
            var keyboard = Keyboard.current;
            bool confirm = keyboard != null && (keyboard.enterKey.wasPressedThisFrame || keyboard.spaceKey.wasPressedThisFrame);
            bool tap = VillageDialogue.Pressed(out var point);
            HandleInput(tap, point, confirm, keyboard != null && keyboard.escapeKey.wasPressedThisFrame);
        }

        void HandleInput(bool tap, Vector2 point, bool confirm, bool cancel)
        {
            if (player)
            {
                // 일부 기기는 첫 프레임 준비나 종료 콜백이 누락돼도 시작 화면에 진입할 수 있어야 한다.
                if (tap || confirm || cancel || Time.unscaledTime >= deadline)
                {
                    ShowMenu();
                    return;
                }
                if (player.texture && movie.texture != player.texture)
                {
                    movie.texture = player.texture;
                    movie.enabled = true;
                    deadline = Time.unscaledTime + (float)intro.length + 5;
                }
                return;
            }
            if (account.gameObject.activeSelf)
            {
                AccountInput(tap, point, cancel);
                return;
            }
            if (selection.gameObject.activeSelf)
            {
                Choose(tap, point, confirm, cancel);
                return;
            }
            if (confirm || tap && RectTransformUtility.RectangleContainsScreenPoint(start, point))
            {
                ShowAccount();
            }
            else if (tap && RectTransformUtility.RectangleContainsScreenPoint(replay, point)) PlayIntro();
        }
    }
}
