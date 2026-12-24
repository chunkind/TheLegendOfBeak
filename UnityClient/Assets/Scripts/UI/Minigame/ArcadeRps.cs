using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.UI;

namespace Beak.World
{
    // 한 번 만든 오락기 화면을 재사용한다. 입력은 대화창이 이동과 퀵슬롯보다 먼저 전달한다.
    internal sealed class ArcadeRps
    {
        enum Phase { Choose, Rolling, Result, RetryPrize }
        enum Cue { Start, Roll, Win, Draw, Lose }
        const int Goal = 3;
        static readonly string[] Names = { "가위", "바위", "보" };
        static readonly Color Cream = new Color32(255, 240, 191, 255);
        static readonly Color Gold = new Color32(255, 213, 123, 255);
        static readonly Color Ink = new Color32(38, 31, 41, 255);
        readonly RectTransform root, exit, next;
        readonly Texture2D sheet;
        readonly Font font;
        readonly AudioSource audio;
        readonly AudioClip[] sounds;
        readonly RawImage hand, machine, crown, selection;
        readonly RawImage[] stars = new RawImage[6];
        readonly RectTransform[] choices = new RectTransform[3];
        readonly Text status, left, right, balance, advance;
        readonly string hero;
        PlayerInventory bag;
        Phase phase;
        int mine, cpu, wins, losses;
        float since;
        bool paid;
        bool Finished => wins == Goal || losses == Goal;
        public bool Active => root.gameObject.activeSelf;

        public static bool CanPlay(VillageMap map, Vector2Int cell)
        {
            // 원본의 위쪽 네 자리와 아래쪽 네 자리만 사용한다. (4, 6)은 기철이 자리다.
            return map.mapId == 8 && (cell.y == 6 && cell.x is 2 or 6 or 8 or 10 ||
                cell.y == 10 && cell.x is 3 or 5 or 13 or 15);
        }

        public ArcadeRps(RectTransform parent, Font type, Texture2D atlas, AudioClip[] clips, string hero)
        {
            this.hero = hero;
            font = type;
            sheet = atlas;
            sounds = clips;
            root = new GameObject("Arcade", typeof(RectTransform)).GetComponent<RectTransform>();
            root.SetParent(parent, false);
            root.anchorMin = root.anchorMax = Vector2.zero;
            root.sizeDelta = new Vector2(448, 514);
            audio = root.gameObject.AddComponent<AudioSource>();
            audio.playOnAwake = false;
            Pic("Cabinet", 0, 0, 0, 0, 448, 448);
            Label(hero, 67, 114, 66, 18, Cream);
            Label("3선승제", 224, 114, 106, 16, Gold);
            Label("오락기", 378, 114, 70, 18, Cream);
            for (int i = 0; i < 3; i++)
            {
                stars[i] = Pic("Score", 98 + i * 24, 103, 288, 448, 24, 24);
                stars[i + 3] = Pic("Score", 317 - i * 24, 103, 288, 448, 24, 24);
            }
            hand = Pic("Player", 66, 138, 0, 448, 96, 112);
            machine = Pic("Machine", 286, 138, 0, 560, 96, 112);
            crown = Pic("Crown", 162, 143, 352, 448, 32, 32);
            left = Label("", 114, 256, 100, 16, Cream);
            right = Label("", 334, 256, 100, 16, Cream);
            status = Label("", 224, 287, 330, 19, Gold);
            selection = Pic("Selected", 54, 325, 288, 672, 96, 64);
            for (int i = 0; i < 3; i++)
            {
                int x = 102 + i * 122;
                Pic(Names[i], x - 48, 325, i * 96, 672, 96, 64);
                Label(Names[i], x, 387, 96, 17, Ink);
                choices[i] = Box("Choice", x - 58, 324, 116, 78);
            }
            balance = Label("", 224, 423, 426, 17, Cream);
            exit = Button("Exit", 4, new Color32(104, 58, 55, 255));
            Label(Application.isMobilePlatform ? "나가기" : "Esc  나가기", 110, 483, 200, 19, Cream);
            next = Button("Next", 232, new Color32(35, 90, 94, 255));
            advance = Label("", 338, 483, 206, 19, Gold);
        }

        // 시트의 왼쪽 위 픽셀 좌표를 기준으로 표시 영역과 터치 영역을 함께 맞춘다.
        RectTransform Box(string name, int x, int y, int w, int h)
        {
            var rect = new GameObject(name, typeof(RectTransform)).GetComponent<RectTransform>();
            rect.SetParent(root, false);
            rect.anchorMin = rect.anchorMax = rect.pivot = Vector2.up;
            rect.sizeDelta = new Vector2(w, h);
            rect.anchoredPosition = new Vector2(x, -y);
            return rect;
        }

        RectTransform Button(string name, int x, Color color)
        {
            var rect = Box(name, x, 454, 212, 58);
            // 본체와 같은 한 픽셀 외곽선 안에 밝은 윗면과 그늘진 아랫면을 둔다.
            rect.gameObject.AddComponent<Image>().color = Ink;
            Box("Rim", x + 1, 455, 210, 56).gameObject.AddComponent<Image>().color = Cream;
            Box("Shadow", x + 2, 456, 208, 54).gameObject.AddComponent<Image>().color = Color.Lerp(color, Ink, .5f);
            Box("Highlight", x + 2, 456, 208, 50).gameObject.AddComponent<Image>().color = Color.Lerp(color, Cream, .35f);
            Box("Face", x + 4, 458, 204, 48).gameObject.AddComponent<Image>().color = color;
            return rect;
        }

        Text Label(string value, int x, int y, int width, int size, Color color)
        {
            var label = Box("Label", x - width / 2, y - 16, width, 32).gameObject.AddComponent<Text>();
            label.font = font;
            label.fontSize = size;
            label.alignment = TextAnchor.MiddleCenter;
            label.color = color;
            label.text = value;
            label.raycastTarget = false;
            return label;
        }

        RawImage Pic(string name, int x, int y, int u, int v, int w, int h)
        {
            var image = Box(name, x, y, w, h).gameObject.AddComponent<RawImage>();
            image.texture = sheet;
            image.raycastTarget = false;
            Region(image, u, v);
            return image;
        }

        void Region(RawImage image, int x, int y)
        {
            Vector2 size = image.rectTransform.sizeDelta;
            image.uvRect = new Rect((float)x / sheet.width, 1f - (y + size.y) / sheet.height,
                size.x / sheet.width, size.y / sheet.height);
        }

        public void Fit(Rect content)
        {
            root.anchoredPosition = content.center;
            root.localScale = Vector3.one * Mathf.Min(1, Mathf.Min(content.width / 448, content.height / 514));
        }

        public void Open(PlayerInventory inventory, Rect content)
        {
            bag = inventory;
            root.gameObject.SetActive(true);
            root.SetAsLastSibling();
            Fit(content);
            Restart();
        }

        void Restart()
        {
            wins = losses = mine = 0;
            paid = false;
            Choose();
            Play(Cue.Start);
        }

        public void Close() => root.gameObject.SetActive(false);

        void Play(Cue cue)
        {
            if (VillageInventory.EffectsEnabled && sounds != null && (int)cue < sounds.Length && sounds[(int)cue])
                audio.PlayOneShot(sounds[(int)cue]);
        }

        void Choose()
        {
            phase = Phase.Choose;
            crown.enabled = false;
            right.text = "?";
            Select(mine);
            Score();
            status.text = paid ? "다음 손을 골라 주세요" : bag.Money < PlayerInventory.ArcadeCost
                ? $"{PlayerInventory.ArcadeCost}원이 필요해요" : $"첫 손에 {PlayerInventory.ArcadeCost}원 · 3승 상금 {PlayerInventory.ArcadePrize}원";
            advance.text = Application.isMobilePlatform ? "내기" : "Space  내기";
        }

        void Select(int choice)
        {
            mine = choice;
            selection.rectTransform.anchoredPosition = new Vector2(54 + mine * 122, -325);
            Region(hand, 96 * mine, 448);
            left.text = Names[mine];
        }

        void Score()
        {
            for (int i = 0; i < Goal; i++)
            {
                Region(stars[i], i < wins ? 312 : 288, 448);
                Region(stars[3 + i], i < losses ? 312 : 288, 448);
            }
            balance.text = $"소지금  {bag.Money:N0}원     ·     {wins}승 {losses}패";
        }

        bool serverHand;

        void Submit()
        {
            serverHand = bag.Online;
            if (serverHand)
            {
                if (!paid && bag.Money < PlayerInventory.ArcadeCost) { status.text = "100원이 필요해요"; return; }
                bag.Session.Hand = -1;
                if (!bag.Session.Submit(BagAction.Arcade, mine, paid ? 0 : 1)) return;
            }
            // 첫 선택에서만 결제한다. 무승부와 다음 손은 잔액이 0원이어도 계속 진행한다.
            if (!serverHand && !paid && !bag.TryStartArcade())
            {
                status.text = bag.Money < PlayerInventory.ArcadeCost ? $"{PlayerInventory.ArcadeCost}원이 필요해요" : "결제할 수 없어요";
                return;
            }
            paid = true;
            phase = Phase.Rolling;
            since = Time.unscaledTime;
            cpu = serverHand ? -1 : Random.Range(0, 3);
            Score();
            advance.text = "승부 중";
            Play(Cue.Roll);
        }

        void Reveal()
        {
            int result = (mine - cpu + 3) % 3;
            if (result == 1) wins++;
            if (result == 2) losses++;
            phase = Phase.Result;
            Region(machine, cpu * 96, 560);
            right.text = Names[cpu];
            crown.enabled = result != 0;
            crown.rectTransform.anchoredPosition = new Vector2(result == 1 ? 162 : 382, -143);
            status.text = result == 0 ? "비겼다!" : result == 1 ? "이겼다!" :
                Finished ? "오락기가 먼저 3승!" : "아깝다, 졌어!";
            Play(result == 0 ? Cue.Draw : result == 1 ? Cue.Win : Cue.Lose);
            advance.text = Finished ? "다시 도전" : "계속하기";
            Score();
            if (wins == Goal) Collect();
        }

        void Collect()
        {
            // 저장 실패 시 승패를 다시 계산하지 않고 상금 저장만 재시도한다.
            if (!serverHand && !bag.TryCollectArcadePrize())
            {
                phase = Phase.RetryPrize;
                status.text = "상금을 저장하지 못했어요";
                advance.text = "다시 받기";
                return;
            }
            phase = Phase.Result;
            status.text = $"{hero} 승리!  +{PlayerInventory.ArcadePrize}원";
            advance.text = "다시 도전";
            Score();
        }

        // 닫는 프레임까지 입력을 소비하고 다음 프레임부터 이동을 허용한다.
        public bool Poll()
        {
            var keys = Keyboard.current;
            bool Down(Key key) => keys != null && keys[key].wasPressedThisFrame;
            bool pressed = VillageDialogue.Pressed(out var point);
            bool Hit(RectTransform rect) => pressed && RectTransformUtility.RectangleContainsScreenPoint(rect, point);
            if (paid && serverHand != bag.Online) return true;
            if (phase == Phase.Rolling || phase == Phase.Choose)
            {
                float period = phase == Phase.Rolling ? .065f : .15f;
                Region(machine, 96 * (Mathf.FloorToInt(Time.unscaledTime / period) % 3), 560);
            }
            if (phase == Phase.Rolling)
            {
                float elapsed = Time.unscaledTime - since;
                if (serverHand)
                {
                    if (!bag.Online || bag.Session.Hand == 0) return true;
                    if (bag.Session.Hand < 0) return false;
                    cpu = bag.Session.Hand - 1;
                }
                if (elapsed >= .6f) Reveal();
                else status.text = elapsed < .2f ? "가위!" : elapsed < .4f ? "바위!" : "보!";
                return false;
            }
            if (Down(Key.Escape) || Hit(exit)) return true;
            bool confirm = Down(Key.Space) || Down(Key.Enter) || Hit(next);
            if (phase == Phase.RetryPrize)
            {
                if (confirm) Collect();
            }
            else if (phase == Phase.Result)
            {
                if (confirm)
                {
                    if (Finished) Restart();
                    else Choose();
                }
            }
            else
            {
                if (Down(Key.LeftArrow) || Down(Key.A)) Select((mine + 2) % 3);
                if (Down(Key.RightArrow) || Down(Key.D)) Select((mine + 1) % 3);
                for (int i = 0; i < choices.Length; i++)
                    if (Down((Key)((int)Key.Digit1 + i)) || Hit(choices[i]))
                    {
                        Select(i);
                        confirm = true;
                        break;
                    }
                if (confirm) Submit();
            }
            return false;
        }
    }
}