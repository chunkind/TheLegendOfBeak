using UnityEngine;
using UnityEngine.UI;

namespace Beak.World
{
    // 카메라의 픽셀 보정이 끝난 뒤 하리의 손을 기준으로 낚싯대와 수면을 같은 배율로 그린다.
    internal sealed class FishingLine
    {
        readonly RectTransform origin, rod, thread, bobber, shadow, ring, alert;
        readonly RawImage silhouette;
        static readonly Color Ink = new Color32(58, 41, 40, 255);
        static readonly Color Cream = new Color32(255, 245, 192, 255);
        static readonly Color Red = new Color32(224, 54, 36, 255);

        public FishingLine(RectTransform parent, Texture2D fish)
        {
            origin = Part(parent, "Fishing line", 0, 0);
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

        public void Draw(Vector2 feet, Vector2 target, float age, float wait, float rise, int cm)
        {
            origin.position = feet;
            int side = target.x < -16 ? -1 : 1;
            var hand = new Vector2(10 * side, 18);
            // 앞을 볼 때 낚싯대가 얼굴을 가리지 않게 바깥쪽으로 기울인다.
            var tip = hand + new Vector2(side * 32, target.y > 16 ? 34 : 23);
            Segment(rod, hand, tip);
            float t = Mathf.Clamp01(age / .32f);
            var surface = Vector2.Lerp(hand, target, t) + Vector2.up * (156 * t * (1 - t));
            bool bite = age >= wait + rise;
            float bob = Mathf.Sin(age * 3.49f);
            float lift = bite ? 12 + bob : age < wait ? bob : 9 * Mathf.Clamp01((age - wait) / Mathf.Max(.001f, rise));
            bobber.anchoredPosition = Vector2Int.RoundToInt(surface + Vector2.up * (lift - 5));
            Segment(thread, tip, bobber.anchoredPosition + Vector2.up * 8);
            alert.gameObject.SetActive(bite);
            ring.gameObject.SetActive(t >= 1);
            ring.anchoredPosition = target;
            ring.localScale = Vector3.one * (.7f + Mathf.Repeat(age * (bite ? 3 : 1.5f), .65f));
            // 입질 전에는 어종을 숨기고 길이 구간에 맞는 그림자만 접근시킨다.
            float progress = Mathf.Clamp01(1 - (wait - age) / 1.6f);
            shadow.gameObject.SetActive(progress > 0);
            float width = cm <= 16 ? 14 : cm <= 27 ? 21 : cm <= 41 ? 28 : cm <= 60 ? 35 : 42;
            shadow.sizeDelta = new Vector2(width, width * .58f);
            shadow.anchoredPosition = target + new Vector2(42 * (1 - progress) + width * .32f, -4 + Mathf.Sin(age * 4) * 2);
        }
    }
}