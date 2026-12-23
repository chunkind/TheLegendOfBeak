using System.Collections.Generic;
using UnityEngine;

namespace Beak.World
{
    [System.Serializable]
    internal struct FriendPose
    {
        public int map, facing, column;
        public bool woodi;
        public Vector2 point;
        public PlayerEquipment gear;

        public bool Valid => map > 0 && map <= 38 && (uint)facing < 4 && (uint)column < 27 &&
            point.x >= 0 && point.x < 100 && point.y <= 0 && point.y > -100 && gear.Valid;
    }

    // 친구는 렌더러만 생성한다. 두 번째 조이스틱, 카메라, 캐릭터 저장소를 만들지 않는다.
    internal sealed class FriendAvatar
    {
        readonly SpriteRenderer body;
        readonly PlayerOutfit outfit = new();
        readonly Dictionary<int, Sprite> frames = new();
        readonly Texture2D[] sheets;
        VillageMap current;
        public bool Woodi { get; }

        public FriendAvatar(bool woodi)
        {
            Woodi = woodi;
            var hari = Resources.Load<VillagePlayer>("Prefabs/Characters/Hari");
            var boy = hari.friendWoodi;
            sheets = woodi ? new[] { boy.idle, boy.walk, boy.punch, boy.bow } :
                new[] { hari.idle[0].texture, hari.walk[0].texture, hari.attack.punch[0].texture, hari.attack.bow[0].texture };
            body = new GameObject(woodi ? "Friend Woodi" : "Friend Hari").AddComponent<SpriteRenderer>();
            var source = hari.GetComponent<SpriteRenderer>();
            body.sharedMaterial = source.sharedMaterial;
            body.sortingLayerID = source.sortingLayerID;
            var shadow = Object.Instantiate(hari.shadow, body.transform, false);
            outfit.gearSheet = woodi ? boy.gear : hari.outfit.gearSheet;
            outfit.clothesSheet = woodi ? boy.clothes : hari.outfit.clothesSheet;
            if (woodi) outfit.woodiIcons = boy.icons;
            outfit.Initialize(body, shadow);
        }

        Sprite Frame(int facing, int column)
        {
            int id = facing * 27 + column;
            if (frames.TryGetValue(id, out var cached)) return cached;
            int sheet = column < 5 ? 0 : column < 13 ? 1 : column < 20 ? 2 : 3;
            int first = sheet switch { 0 => 0, 1 => 5, 2 => 13, _ => 20 };
            var rect = new Rect((column - first) * 64, (3 - facing) * 64, 64, 64);
            return frames[id] = Sprite.Create(sheets[sheet], rect, new Vector2(.5f, .25f),
                VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
        }

        public void Draw(VillageMap map, FriendPose pose)
        {
            bool visible = pose.map == map.mapId && pose.point.x < map.size.x && -pose.point.y < map.size.y;
            var root = body.transform;
            if (body.gameObject.activeSelf != visible) body.gameObject.SetActive(visible);
            if (!visible) { current = null; return; }
            Vector2 pos = root.localPosition;
            if (current != map || (pos - pose.point).sqrMagnitude > 9)
            {
                current = map;
                root.SetParent(map.transform, false);
                pos = pose.point;
            }
            else pos = Vector2.MoveTowards(pos, pose.point, 9 * Time.unscaledDeltaTime);
            root.localPosition = (Vector2)Vector2Int.RoundToInt(pos * 32) / 32;
            body.sprite = Frame(pose.facing, pose.column);
            outfit.Draw(pose.gear, pose.facing, pose.column, VillageMap.ActorOrder(pos.y) - 1, Color.white);
        }

        public void Dispose()
        {
            outfit.Dispose();
            foreach (var sprite in frames.Values) Object.Destroy(sprite);
            if (body) Object.Destroy(body.gameObject);
        }
    }
}
