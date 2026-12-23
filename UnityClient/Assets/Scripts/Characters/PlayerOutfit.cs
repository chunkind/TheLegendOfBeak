using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;

namespace Beak.World
{
    // 몸체와 옷은 한 묶음으로 정렬한다. 하리와 주민의 발이 한 픽셀 차이여도 옷만 앞에 남지 않는다.
    [System.Serializable]
    public sealed class PlayerOutfit
    {
        public Texture2D gearSheet, clothesSheet;
        [System.NonSerialized] internal Texture2D woodiIcons;
        public const int Walk = 5, Punch = 13, Bow = 20;
        const int Columns = 27, Size = 64;
        readonly Dictionary<int, Sprite> cache = new();
        SortingGroup group;
        SpriteRenderer legs, torso, hands;
        int lastPose = -1;
        PlayerEquipment last;

        internal void Initialize(SpriteRenderer body, SpriteRenderer shadow)
        {
            group = body.gameObject.AddComponent<SortingGroup>();
            group.sortingLayerID = body.sortingLayerID;
            shadow.sortingOrder = -1;
            body.sortingOrder = 0;
            // 하의의 허리선을 상의가 덮고, 장갑과 활은 가장 앞에 놓인다.
            legs = Layer("Bottom", 1);
            torso = Layer("Top", 2);
            hands = Layer("Weapon", 3);

            SpriteRenderer Layer(string name, int order)
            {
                var part = new GameObject(name).AddComponent<SpriteRenderer>();
                part.transform.SetParent(body.transform, false);
                part.gameObject.layer = body.gameObject.layer;
                part.sharedMaterial = body.sharedMaterial;
                part.sortingLayerID = body.sortingLayerID;
                part.sortingOrder = order;
                return part;
            }
        }

        // 원본의 투명 여백과 발 기준점을 보존한다. 장비창과 마을이 같은 프레임을 사용한다.
        internal Sprite Frame(Gear item, int facing, int column)
        {
            if (item == Gear.None) return null;
            // 활 시위를 당기는 모션은 몸체에 활까지 포함되어 있다.
            if (item == Gear.Bow && column >= Bow) return null;
            int id = ((int)item * 4 + facing) * Columns + column;
            if (cache.TryGetValue(id, out var frame)) return frame;

            int block = GearInfo.IndexOf(item, woodiIcons);
            if (block < 0) return null;
            bool clothes = block >= GearInfo.ClothesStart;
            var sheet = clothes ? clothesSheet : gearSheet;
            if (!sheet) return null;
            if (clothes) block -= GearInfo.ClothesStart;
            int row = block * 4 + facing;
            var rect = new Rect(column * Size, sheet.height - (row + 1) * Size, Size, Size);
            frame = Sprite.Create(sheet, rect, new Vector2(.5f, .25f),
                VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
            cache.Add(id, frame);
            return frame;
        }

        internal void Draw(PlayerEquipment worn, int facing, int column, int order, Color tint)
        {
            group.sortingOrder = order + 2;
            if (legs.color != tint) legs.color = torso.color = hands.color = tint;
            int pose = facing * Columns + column;
            if (pose == lastPose && worn.bottom == last.bottom && worn.top == last.top && worn.weapon == last.weapon) return;
            legs.sprite = Frame(worn.bottom, facing, column);
            torso.sprite = Frame(worn.top, facing, column);
            hands.sprite = Frame(worn.weapon, facing, column);
            lastPose = pose;
            last = worn;
        }

        internal void Dispose()
        {
            foreach (var frame in cache.Values) Object.Destroy(frame);
            cache.Clear();
        }
    }
}
