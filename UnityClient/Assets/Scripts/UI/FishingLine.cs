using UnityEngine;
using UnityEngine.UI;

namespace Beak.World
{
    // 카메라의 픽셀 보정이 끝난 뒤 하리의 손을 기준으로 낚싯대와 수면을 같은 배율로 그린다.
    internal sealed class FishingLine
    {
        readonly RectTransform origin, hole, rod, thread, bobber, shadow, ring, alert;
        readonly RawImage silhouette, landed;
        readonly RectTransform grip;
        readonly RectTransform[] drops = new RectTransform[6];
        static readonly Color Ink = new Color32(58, 41, 40, 255);
        static readonly Color Cream = new Color32(255, 245, 192, 255);
        static readonly Color Red = new Color32(224, 54, 36, 255);

        public FishingLine(RectTransform parent, Texture2D fish, bool guest = false)
        {
            origin = Part(parent, "Fishing line", 0, 0);
            if (guest)
            {
                origin.SetAsFirstSibling();
                origin.gameObject.AddComponent<CanvasGroup>().blocksRaycasts = false;
            }
            hole = Part(origin, "Ice hole", 0, 0);
            // 계단식 타원 가장자리에 눈과 잘린 얼음의 단면을 한 픽셀씩 남긴다.
            void Oval(int w, int h, int y, Color32 color)
            {
                Part(hole, "Rim", w, h - 6, color, 0, y);
                Part(hole, "Rim", w - 4, h - 2, color, 0, y);
                Part(hole, "Rim", w - 10, h, color, 0, y);
            }
            Oval(28, 16, 0, new Color32(89, 126, 151, 255));
            Oval(26, 14, 0, new Color32(235, 248, 250, 255));
            Oval(24, 12, 0, new Color32(41, 76, 96, 255));
            Oval(22, 10, -1, new Color32(54, 142, 150, 255));
            Part(hole, "Glint", 5, 1, Cream, -5, 1);
            Part(hole, "Glint", 3, 1, Cream, 6, -3);
            shadow = Part(origin, "Shadow", 32, 19);
            silhouette = shadow.gameObject.AddComponent<RawImage>();
            silhouette.texture = fish;
            silhouette.color = new Color(.38f, .58f, .62f, .78f);
            silhouette.uvRect = new Rect(.5f, 5f / 6, .5f, 1f / 6);
            ring = Part(origin, "Ripples", 0, 0);
            for (int s = -1; s <= 1; s += 2)
            {
                Part(ring, "Ripple", 6, 1, Cream, s * 10, 0);
                Part(ring, "Ripple", 4, 1, Cream, s * 7, -2);
                Part(ring, "Ripple", 3, 1, Cream, s * 6, 2);
            }
            thread = Part(origin, "Thread", 1, 1, new Color(1, .97f, .78f, .85f));
            rod = Part(origin, "Bamboo", 42, 4, Ink);
            Part(rod, "Wood", 40, 2, new Color32(227, 166, 74, 255));
            for (int i = -12; i <= 12; i += 12) Part(rod, "Joint", 2, 4, Ink, i, 0);
            grip = Part(origin, "Grip", 6, 6, Ink);
            Part(grip, "Hand", 4, 4, new Color32(252, 189, 134, 255));
            Part(grip, "Fingers", 3, 2, VillageInventory.Paper, 0, 1);
            landed = Part(origin, "Catch", 0, 0).gameObject.AddComponent<RawImage>();
            landed.texture = fish;
            landed.rectTransform.pivot = new Vector2(.08f, .46f);
            for (int i = 0; i < drops.Length; i++)
                drops[i] = Part(origin, "Spray", 2, 3, i % 2 == 0 ? Cream : new Color32(134, 196, 198, 255));
            bobber = Part(origin, "Float", 42, 46);
            Part(bobber, "Stem", 4, 16, Ink);
            Part(bobber, "Stripe", 2, 14, Cream);
            Part(bobber, "Stripe", 2, 4, Red, 0, 1);
            Part(bobber, "Tip", 8, 8, Ink, 0, 7);
            Part(bobber, "Tip", 6, 6, Red, 0, 7);
            Part(bobber, "Glint", 2, 2, Cream, -1, 8);
            alert = Part(bobber, "Bite", 0, 0, null, 0, 25);
            Part(alert, "Mark", 7, 15, Ink);
            Part(alert, "Mark", 5, 13, VillageInventory.Gold);
            Part(alert, "Dot", 7, 6, Ink, 0, -11);
            Part(alert, "Dot", 5, 4, VillageInventory.Gold, 0, -11);
        }

        static RectTransform Part(RectTransform parent, string name, int w, int h, Color? tint = null, int x = 0, int y = 0)
        {
            var rect = new GameObject(name, typeof(RectTransform)).GetComponent<RectTransform>();
            rect.SetParent(parent, false);
            rect.sizeDelta = new Vector2(w, h);
            rect.anchoredPosition = new Vector2(x, y);
            if (tint.HasValue) rect.gameObject.AddComponent<Image>().color = tint.Value;
            return rect;
        }

        public void Show(bool visible) => origin.gameObject.SetActive(visible);
        public bool Hit(Vector2 point) => RectTransformUtility.RectangleContainsScreenPoint(bobber, point);

        static void Segment(RectTransform part, Vector2 a, Vector2 b)
        {
            Vector2 d = b - a;
            part.anchoredPosition = (a + b) * .5f;
            part.localRotation = Quaternion.Euler(0, 0, Mathf.Atan2(d.y, d.x) * Mathf.Rad2Deg);
            part.sizeDelta = new Vector2(d.magnitude, part.sizeDelta.y);
        }

        Vector2 Swing(Vector2 target, float swing, out Vector2 hand)
        {
            // 캐릭터의 기준점은 시트 아래에서 16px 위다. 옆모습에서는 몸 중앙에 가까운 손을 쓴다.
            bool profile = Mathf.Abs(target.x) > Mathf.Abs(target.y);
            int side = target.x < -16 ? -1 : 1;
            hand = new Vector2(profile ? -2 * side : 11 * side, 4);
            grip.anchoredPosition = hand;
            float angle = Mathf.Lerp(target.y > 16 ? 53 : profile ? 28 : 15, profile ? 55 : 68, swing);
            float radians = angle * Mathf.Deg2Rad;
            var axis = new Vector2(side * Mathf.Cos(radians), Mathf.Sin(radians));
            var tip = hand + axis * 36;
            Segment(rod, hand - axis * 6, tip);
            return tip;
        }

        public void Land(Vector2 feet, Vector2 target, float progress, int species, int cm, bool ice)
        {
            origin.position = feet;
            float t = Mathf.Clamp01(progress);
            float pull = Mathf.SmoothStep(0, 1, t / .45f);
            var tip = Swing(target, pull, out var hand);
            int side = tip.x < hand.x ? -1 : 1;
            hole.gameObject.SetActive(ice);
            hole.anchoredPosition = target;
            shadow.gameObject.SetActive(false);
            bobber.gameObject.SetActive(false);
            ring.gameObject.SetActive(t < .4f);
            ring.anchoredPosition = target;
            ring.localScale = Vector3.one * ((ice ? .6f : 1) + t * 2);
            for (int i = 0; i < drops.Length; i++)
            {
                var drop = drops[i];
                float wave = t * 3;
                drop.gameObject.SetActive(wave < 1);
                drop.anchoredPosition = target + new Vector2((i - 2.5f) * 10 * wave,
                    (18 + i % 3 * 7) * 4 * wave * (1 - wave));
            }

            // 수면에서 튀어 오른 뒤 줄 끝에서 진자처럼 흔들리며 멈춘다.
            float flight = Mathf.Clamp01(t / .64f);
            float sway = Mathf.Sin((t - .64f) * 14) * 12 * (1 - t);
            var hook = Vector2.Lerp(target, tip + new Vector2(side * (12 + sway), -13), flight)
                + Vector2.up * (4 * flight * (1 - flight) * 48);
            Segment(thread, tip, hook);
            landed.gameObject.SetActive(true);
            landed.uvRect = FishJournal.Region(species, true);
            float width = Mathf.Clamp(cm * .65f, 26, 54);
            var fish = landed.rectTransform;
            fish.sizeDelta = new Vector2(width, width * .58f);
            fish.anchoredPosition = hook;
            fish.localScale = new Vector3(side, 1, 1);
            fish.localRotation = Quaternion.Euler(0, 0, side * (-52 + 22 * Mathf.Sin(t * 28) * (1 - t)));
        }

        public void Draw(Vector2 feet, Vector2 target, float age, float wait, float rise, int cm, bool ice)
        {
            origin.position = feet;
            landed.gameObject.SetActive(false);
            foreach (var drop in drops) drop.gameObject.SetActive(false);
            bobber.gameObject.SetActive(true);
            hole.gameObject.SetActive(ice);
            hole.anchoredPosition = target;
            float t = Mathf.Clamp01(age / .32f);
            var tip = Swing(target, 1 - Mathf.SmoothStep(0, 1, t), out var hand);
            var surface = Vector2.Lerp(tip, target, t) + Vector2.up * (156 * t * (1 - t));
            if (ice) surface = target + Vector2.up * (4 + 16 * (1 - t));
            bool bite = age >= wait + rise;
            float bob = Mathf.Sin(age * 3.49f);
            float lift = bite ? 12 + bob : age < wait ? bob : 9 * Mathf.Clamp01((age - wait) / Mathf.Max(.001f, rise));
            bobber.anchoredPosition = Vector2Int.RoundToInt(surface + Vector2.up * (lift - 5));
            Segment(thread, tip, bobber.anchoredPosition + Vector2.up * 8);
            alert.gameObject.SetActive(bite);
            ring.gameObject.SetActive(t >= 1);
            ring.anchoredPosition = target;
            ring.localScale = Vector3.one * (ice ? .65f : 1f) * (.7f + Mathf.Repeat(age * (bite ? 3 : 1.5f), .65f));
            // 입질 전에는 어종을 숨기고 길이 구간에 맞는 그림자만 접근시킨다.
            float progress = Mathf.Clamp01(1 - (wait - age) / 1.6f);
            shadow.gameObject.SetActive(progress > 0);
            float width = cm <= 16 ? 14 : cm <= 27 ? 21 : cm <= 41 ? 28 : cm <= 60 ? 35 : 42;
            if (ice)
            {
                shadow.sizeDelta = new Vector2(14, 8);
                shadow.anchoredPosition = target + new Vector2(21 * (1 - progress), -1);
                silhouette.color = new Color(.13f, .29f, .38f, .58f * progress);
                return;
            }
            silhouette.color = new Color(.38f, .58f, .62f, .78f);
            shadow.sizeDelta = new Vector2(width, width * .58f);
            shadow.anchoredPosition = target + new Vector2(42 * (1 - progress) + width * .32f, -4 + Mathf.Sin(age * 4) * 2);
        }
    }
}