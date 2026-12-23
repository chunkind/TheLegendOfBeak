using UnityEngine;
using UnityEngine.UI;

namespace Beak.World
{
    // 게임 화면과 같은 픽셀 배율을 쓰며 터치 입력을 가로채지 않는다.
    internal sealed class FriendBadge
    {
        readonly RectTransform root, fill, bar;
        readonly Text name;
        readonly Image[] sparks = new Image[4], flashes = new Image[8];
        ulong actor;
        bool woodi;
        static readonly Color Ink = new Color32(49, 34, 40, 255);

        static RectTransform Part(RectTransform parent, string title, int w, int h, float x, float y)
        {
            var rect = new GameObject(title, typeof(RectTransform)).GetComponent<RectTransform>();
            rect.SetParent(parent, false);
            rect.sizeDelta = new Vector2(w, h);
            rect.anchoredPosition = new Vector2(x, y);
            return rect;
        }

        static Image Pixel(RectTransform parent, int w, int h, float x, float y, Color color)
        {
            var pixel = Part(parent, "Pixel", w, h, x, y).gameObject.AddComponent<Image>();
            pixel.color = color;
            pixel.raycastTarget = false;
            return pixel;
        }

        internal FriendBadge(RectTransform parent, Font font)
        {
            root = Part(parent, "Friend status", 0, 0, 0, 0);
            root.SetAsFirstSibling();
            name = Part(root, "Name", 160, 22, 0, 66).gameObject.AddComponent<Text>();
            name.font = font;
            name.fontSize = 13;
            name.alignment = TextAnchor.MiddleCenter;
            name.color = new Color32(255, 246, 207, 255);
            name.raycastTarget = false;
            name.gameObject.AddComponent<Outline>().effectColor = Ink;
            bar = Pixel(root, 46, 6, 0, 53, Ink).rectTransform;
            Pixel(bar, 44, 4, 0, 0, new Color32(100, 57, 60, 255));
            fill = Pixel(bar, 44, 4, -22, 0, new Color32(241, 99, 80, 255)).rectTransform;
            fill.pivot = new Vector2(0, .5f);
            for (int i = 0; i < sparks.Length; ++i)
            {
                sparks[i] = Pixel(root, 6, 2, 0, 0, Color.white);
                Pixel(sparks[i].rectTransform, 2, 6, 0, 0, Color.white);
            }
            for (int i = 0; i < flashes.Length; ++i)
                flashes[i] = Pixel(root, 3, 3, 0, 0, i % 2 == 0 ? VillageInventory.Gold : Color.white);
        }

        internal void Hide() => root.gameObject.SetActive(false);

        internal void Draw(Vector2 feet, FriendAvatar guest, FriendPose pose)
        {
            root.gameObject.SetActive(true);
            root.position = (Vector2)Vector2Int.RoundToInt(feet);
            if (actor != pose.actor || woodi != pose.woodi || name.text.Length == 0)
            {
                actor = pose.actor;
                woodi = pose.woodi;
                name.text = (woodi ? "우디" : "하리") + (actor == 0 ? "" : $" {actor}");
            }
            bar.gameObject.SetActive(pose.maxHp > 0);
            if (pose.maxHp > 0)
            {
                int width = pose.hp == 0 ? 0 : pose.hp == pose.maxHp ? 44 :
                    Mathf.Clamp(Mathf.RoundToInt(44f * pose.hp / pose.maxHp), 1, 43);
                fill.sizeDelta = new Vector2(width, 4);
            }

            float now = Time.unscaledTime;
            for (int i = 0; i < sparks.Length; ++i)
            {
                bool heal = (pose.effects & 4) != 0 && ((pose.effects & 2) == 0 || i < 2);
                var spark = sparks[i];
                spark.gameObject.SetActive(heal || (pose.effects & 2) != 0);
                if (!spark.gameObject.activeSelf) continue;
                spark.color = heal ? new Color32(88, 238, 140, 255) : new Color32(91, 210, 255, 255);
                float age = Mathf.Repeat(now * 1.45f + i * .25f, 1);
                spark.rectTransform.anchoredPosition = new Vector2((i % 2 == 0 ? -1 : 1) * (15 + (int)(age * 5)), 4 + (int)(age * 40));
            }
            float burst = 1 - (guest.PunchUntil - now) / .22f;
            for (int i = 0; i < flashes.Length; ++i)
            {
                var flash = flashes[i];
                flash.gameObject.SetActive(burst < 1);
                if (burst >= 1) continue;
                float angle = i * Mathf.PI / 4;
                var center = guest.PunchDirection * 32 + Vector2.up * 18;
                flash.rectTransform.anchoredPosition = Vector2Int.RoundToInt(center +
                    new Vector2(Mathf.Cos(angle), Mathf.Sin(angle)) * (3 + burst * 15));
            }
        }
    }
}
