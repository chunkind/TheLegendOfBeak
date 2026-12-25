using System.Collections.Generic;
using UnityEngine;

namespace Beak.World
{
    [System.Serializable]
    internal struct FriendPose
    {
        internal byte door, opening;
        public int map, facing, column;
        public bool woodi;
        public Vector2 point;
        public PlayerEquipment gear;
        public ulong actor;
        public int hp, maxHp;
        public byte effects, attack;
        internal SwayMotion Sway => gear.weapon == Gear.Gloves && (effects & 2) != 0 &&
            column < PlayerOutfit.SwayFrames && (effects >> 4) is >= 7 and <= 10
            ? (SwayMotion)(effects >> 4) : SwayMotion.None;
        public uint sequence;
        public bool ValidStatus => maxHp >= 0 && maxHp <= 1000050 && (uint)hp <= maxHp && attack < 16;

        public bool Valid => map > 0 && map <= VillageMap.ArcheryGym && (uint)facing < 4 &&
            (uint)column < (gear.weapon == Gear.Gloves ? PlayerOutfit.Columns : PlayerOutfit.Boxing) &&
            point.x >= 0 && point.x < 100 && point.y <= 0 && point.y > -100 && gear.Valid;
    }

    // 친구는 렌더러만 생성한다. 두 번째 조이스틱, 카메라, 캐릭터 저장소를 만들지 않는다.
    internal sealed class FriendAvatar
    {
        readonly SpriteRenderer body, shadow;
        readonly PlayerOutfit outfit = new();
        readonly Dictionary<int, Sprite> frames = new();
        readonly Texture2D[] sheets;
        VillageMap current;
        public bool Woodi { get; }

        internal ulong Actor { get; }
        internal bool Visible => body && body.gameObject.activeSelf;
        internal Vector3 Feet => body.transform.position;
        internal float PunchUntil { get; private set; }
        internal Vector2 PunchDirection { get; private set; }
        readonly Sprite[] arrows;
        SpriteRenderer arrow;
        uint played;
        bool inSway;
        double swayStarted;
        Vector2 origin, direction;
        float range, released;

        public FriendAvatar(bool woodi, ulong actor)
        {
            Actor = actor;
            Woodi = woodi;
            var hari = Resources.Load<VillagePlayer>("Prefabs/Characters/Hari");
            arrows = hari.attack.arrows;
            var boy = hari.friendWoodi;
            sheets = woodi ? new[] { boy.idle, boy.walk, boy.punch, boy.bow } :
                new[] { hari.idle[0].texture, hari.walk[0].texture, hari.attack.punch[0].texture, hari.attack.bow[0].texture };
            body = new GameObject(woodi ? "Friend Woodi" : "Friend Hari").AddComponent<SpriteRenderer>();
            var source = hari.GetComponent<SpriteRenderer>();
            body.sharedMaterial = source.sharedMaterial;
            body.sortingLayerID = source.sortingLayerID;
            shadow = Object.Instantiate(hari.shadow, body.transform, false);
            outfit.gearSheet = woodi ? boy.gear : hari.outfit.gearSheet;
            outfit.clothesSheet = woodi ? boy.clothes : hari.outfit.clothesSheet;
            if (woodi) outfit.woodiIcons = boy.icons;
            outfit.Initialize(body, shadow);
        }

        Sprite Frame(int facing, ref int column)
        {
            if (column >= PlayerOutfit.Boxing)
            {
                var sprite = outfit.BoxingBody(facing, ref column);
                if (sprite) return sprite;
            }
            int id = facing * PlayerOutfit.Boxing + column;
            if (frames.TryGetValue(id, out var cached)) return cached;
            int sheet = column < 5 ? 0 : column < 13 ? 1 : column < 20 ? 2 : 3;
            int first = sheet switch { 0 => 0, 1 => 5, 2 => 13, _ => 20 };
            var rect = new Rect((column - first) * 64, (3 - facing) * 64, 64, 64);
            return frames[id] = Sprite.Create(sheets[sheet], rect, new Vector2(.5f, .25f),
                VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
        }

        public void Draw(VillageMap map, FriendPose pose, bool inCombat)
        {
            bool visible = pose.map == map.mapId && pose.point.x < map.size.x && -pose.point.y < map.size.y;
            var root = body.transform;
            if (body.gameObject.activeSelf != visible) body.gameObject.SetActive(visible);
            if (!visible)
            {
                outfit.ClearSwayTrail();
                current = null;
                inSway = false;
                played = pose.sequence;
                PunchUntil = range = 0;
                if (arrow) arrow.enabled = false;
                return;
            }
            bool resting = (pose.effects & 8) != 0;
            bool changedBed = shadow.enabled == resting;
            shadow.enabled = !resting;
            if (resting)
            {
                pose.gear.weapon = Gear.None;
                pose.point.y += 2f / VillageMap.PixelsPerCell;
                pose.facing = 1;
                pose.column = 3;
            }
            var motion = pose.Sway;
            Vector2 pos = root.localPosition;
            if (current != map || changedBed || (pos - pose.point).sqrMagnitude > 9)
            {
                outfit.ClearSwayTrail();
                inSway = false;
                current = map;
                root.SetParent(map.transform, false);
                pos = pose.point;
            }
            else
            {
                if (!inSway && motion != SwayMotion.None) outfit.BeginSwayTrail();
                pos = Vector2.MoveTowards(pos, pose.point, 9 * Time.unscaledDeltaTime);
            }
            root.localPosition = (Vector2)Vector2Int.RoundToInt(pos * 32) / 32;
            // 낚시 시작으로 장갑을 가린 직후에는 이전 권투 프레임을 쓰지 않는다.
            if (pose.column >= PlayerOutfit.Boxing && pose.gear.weapon != Gear.Gloves) pose.column = 0;
            // 위치를 80ms마다 받아도 사이에 있는 24ms짜리 스웨이 프레임을 재생한다.
            if (motion != SwayMotion.None)
            {
                double step = (double)PlayerOutfit.SwayDuration / PlayerOutfit.SwayFrames;
                if (!inSway) swayStarted = Time.timeAsDouble - pose.column * step;
                int frame = (int)((Time.timeAsDouble - swayStarted) / step);
                pose.column = Mathf.Clamp(frame, pose.column, PlayerOutfit.SwayFrames - 1);
            }
            inSway = motion != SwayMotion.None;
            var guard = outfit.GuardBody(inCombat, pose.gear.weapon, pose.facing, ref pose.column, motion);
            body.sprite = guard ?? Frame(pose.facing, ref pose.column);
            body.color = (pose.effects & 2) != 0 ? new Color(.72f, 1, 1, .65f) : Color.white;
            outfit.Draw(pose.gear, pose.facing, pose.column, VillageMap.ActorOrder(pos.y) - 1, body.color, guard);
            PlayAttack(map, pose);
        }

        // 공격 번호가 같은 연속 스냅샷은 한 번만 재생한다. 친구의 투사체에는 충돌 피해를 부여하지 않는다.
        void PlayAttack(VillageMap map, FriendPose pose)
        {
            float now = Time.unscaledTime;
            if (played != pose.sequence)
            {
                played = pose.sequence;
                int kind = pose.attack & 3, facing = pose.attack >> 2;
                if (kind == 3)
                {
                    PunchUntil = now + .22f;
                    PunchDirection = PlayerAttack.Direction(facing);
                }
                if (kind == 1 || kind == 2)
                {
                    if (!arrow)
                    {
                        arrow = new GameObject("Friend Arrow").AddComponent<SpriteRenderer>();
                        arrow.sharedMaterial = body.sharedMaterial;
                        arrow.sortingLayerID = body.sortingLayerID;
                    }
                    arrow.transform.SetParent(map.transform, false);
                    arrow.sprite = arrows[facing];
                    arrow.color = kind == 2 ? new Color(1, .84f, .42f) : Color.white;
                    origin = pose.point;
                    released = now;
                    direction = PlayerAttack.Direction(facing);
                    range = PlayerAttack.TravelLimit(map, origin, facing, kind == 2 ? SkillInfo.ShotRange : 5);
                }
            }
            if (!arrow) return;
            float distance = (now - released) * 24;
            arrow.enabled = distance < range;
            if (!arrow.enabled) return;
            Vector2 feet = origin + direction * distance;
            arrow.transform.localPosition = (Vector2)Vector2Int.RoundToInt((feet + Vector2.up * .55f) * 32) / 32;
            arrow.sortingOrder = VillageMap.ActorOrder(feet.y) + 3;
        }

        public void Dispose()
        {
            if (arrow) Object.Destroy(arrow.gameObject);
            outfit.Dispose();
            foreach (var sprite in frames.Values) Object.Destroy(sprite);
            if (body) Object.Destroy(body.gameObject);
        }
    }
}
