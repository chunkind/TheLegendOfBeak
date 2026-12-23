using UnityEngine;

namespace Beak.World
{
    [System.Serializable]
    public sealed class WoodiAppearance
    {
        public Texture2D idle, walk, punch, bow, gear, clothes, icons;

        // 선택 직후에 열리는 마을에서 한 번만 받는다. 마을 씬을 직접 실행하면 프리팹 설정을 유지한다.
        internal static WoodiAppearance Pending;
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void ResetSelection() => Pending = null;

        // 자동 분할된 우디 원본은 프레임마다 여백이 다르다. 옷과 동일한 64픽셀 칸과 발 기준점을 쓴다.
        static Sprite[] Frames(Texture2D sheet, int columns)
        {
            var frames = new Sprite[columns * 4];
            for (int i = 0; i < frames.Length; i++)
            {
                var rect = new Rect(i % columns * 64, (3 - i / columns) * 64, 64, 64);
                frames[i] = Sprite.Create(sheet, rect, new Vector2(.5f, .25f),
                    VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
            }
            return frames;
        }

        internal void Apply(VillagePlayer player)
        {
            player.characterName = "우디";
            player.idle = Frames(idle, 5);
            player.walk = Frames(walk, 8);
            player.attack.punch = Frames(punch, 7);
            player.attack.bow = Frames(bow, 7);
            player.GetComponent<SpriteRenderer>().sprite = player.idle[5];
            player.outfit.woodiIcons = icons;
            player.outfit.gearSheet = gear;
            player.outfit.clothesSheet = clothes;
        }

        internal static void Release(VillagePlayer player)
        {
            foreach (var frames in new[] { player.idle, player.walk, player.attack.punch, player.attack.bow })
                foreach (var sprite in frames) Object.Destroy(sprite);
        }
    }
}
