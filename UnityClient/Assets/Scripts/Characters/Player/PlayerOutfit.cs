using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;

namespace Beak.World
{
    // 친구 상태의 상위 네 비트 중 1~6은 권투 공격용이다. 스웨이는 시선을 기준으로 구분한다.
    internal enum SwayMotion : byte { None, Back = 7, Forward, Left, Right }

    // 몸체와 옷은 한 묶음으로 정렬한다. 하리와 주민의 발이 한 픽셀 차이여도 옷만 앞에 남지 않는다.
    [System.Serializable]
    public sealed class PlayerOutfit
    {
        public Texture2D gearSheet, clothesSheet;
        [System.NonSerialized] internal Texture2D woodiIcons;
        public const int Walk = 5, Punch = 13, Bow = 20;
        internal const int Boxing = 27, Columns = Boxing + 6 * PlayerAttack.Frames;
        internal const int SwayFrames = 5;
        internal const float SwayDuration = .12f;
        const int Size = 64, SwayColumns = 4 * SwayFrames, CachedColumns = Columns + Punch + SwayColumns;
        Texture2D boxingSheet, guardSheet, guardWalkSheet, swaySheet;
        bool checkedBoxing, checkedGuard, checkedGuardWalk, checkedSway;
        readonly Dictionary<int, Sprite> cache = new();
        SortingGroup group;
        SpriteRenderer body, legs, torso, hands;
        SwayTrail trail;
        int lastPose = -1;
        PlayerEquipment last;

        internal void Initialize(SpriteRenderer body, SpriteRenderer shadow)
        {
            this.body = body;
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

        // 공격과 가드 시트는 처음 필요한 시점에만 읽는다. 잘못 축소된 시트는 몸과 장비 모두 원본으로 돌린다.
        Texture2D LoadBoxing(string action, int columns)
        {
            string path = $"Boxing/{(woodiIcons ? "woodi" : "hari")}_{action}";
            var sheet = Resources.Load<Texture2D>(path);
            if (sheet && sheet.width == columns * Size && sheet.height == 10 * 4 * Size) return sheet;
            Debug.LogWarning($"권투 시트를 확인해 주세요. {path}");
            return null;
        }

        internal Sprite GuardBody(bool inCombat, Gear weapon, int facing, ref int column, SwayMotion motion)
        {
            if (weapon != Gear.Gloves || column >= Punch) return null;
            if (motion != SwayMotion.None && column < SwayFrames)
            {
                if (!checkedSway)
                {
                    checkedSway = true;
                    swaySheet = LoadBoxing("sway", SwayColumns);
                }
                if (swaySheet)
                {
                    column += Punch + ((int)motion - (int)SwayMotion.Back) * SwayFrames;
                    return Slice(Gear.None, facing, column, true);
                }
            }
            if (!inCombat) return null;
            if (column >= Walk)
            {
                if (!checkedGuardWalk)
                {
                    checkedGuardWalk = true;
                    guardWalkSheet = LoadBoxing("guard_walk", Punch - Walk);
                }
            }
            else if (!checkedGuard)
            {
                checkedGuard = true;
                guardSheet = LoadBoxing("guard", Walk);
            }
            return Slice(Gear.None, facing, column, true);
        }

        internal Sprite BoxingBody(int facing, ref int column)
        {
            if (!checkedBoxing)
            {
                checkedBoxing = true;
                boxingSheet = LoadBoxing("boxing", Columns - Boxing);
            }
            if (boxingSheet) return Slice(Gear.None, facing, column);
            column = Punch + (column - Boxing) % PlayerAttack.Frames;
            return null;
        }

        // 원본의 투명 여백과 발 기준점을 보존한다. 장비창과 마을이 같은 프레임을 사용한다.
        internal Sprite Frame(Gear item, int facing, int column, bool guard = false)
        {
            if (item == Gear.None) return null;
            // 활 시위를 당기는 모션은 몸체에 활까지 포함되어 있다.
            if (item == Gear.Bow && column >= Bow) return null;
            return Slice(item, facing, column, guard);
        }

        // 가드 대기·걷기·스웨이의 캐시 번호는 일반 자세 및 권투 공격과 겹치지 않게 한다.
        static int PoseId(int facing, int column, bool guard) =>
            facing * CachedColumns + (guard ? Columns + column : column);

        Sprite Slice(Gear item, int facing, int column, bool guard = false)
        {
            int id = (int)item * 4 * CachedColumns + PoseId(facing, column, guard);
            if (cache.TryGetValue(id, out var frame)) return frame;

            int block = item == Gear.None ? 0 : GearInfo.IndexOf(item, woodiIcons);
            if (block < 0) return null;
            Texture2D sheet;
            if (guard || column >= Boxing)
            {
                // 권투 시트는 몸체와 장갑이 첫 두 묶음이며 나머지는 캐릭터별 의상 순서와 같다.
                if (!guard)
                {
                    sheet = boxingSheet;
                    column -= Boxing;
                }
                else if (column >= Punch)
                {
                    sheet = swaySheet;
                    column -= Punch;
                }
                else if (column >= Walk)
                {
                    sheet = guardWalkSheet;
                    column -= Walk;
                }
                else sheet = guardSheet;
                if (item == Gear.Gloves) block = 1;
            }
            else
            {
                bool clothes = block >= GearInfo.ClothesStart;
                sheet = clothes ? clothesSheet : gearSheet;
                if (clothes) block -= GearInfo.ClothesStart;
            }
            if (!sheet) return null;
            int row = block * 4 + facing;
            var rect = new Rect(column * Size, sheet.height - (row + 1) * Size, Size, Size);
            frame = Sprite.Create(sheet, rect, new Vector2(.5f, .25f),
                VillageMap.PixelsPerCell, 0, SpriteMeshType.FullRect);
            cache.Add(id, frame);
            return frame;
        }

        internal void BeginSwayTrail()
        {
            trail ??= new SwayTrail(body, legs, torso, hands);
            trail.Begin();
        }

        internal void ClearSwayTrail() => trail?.Clear();

        internal void Draw(PlayerEquipment worn, int facing, int column, int order, Color tint, bool guard)
        {
            group.sortingOrder = order + 2;
            if (legs.color != tint) legs.color = torso.color = hands.color = tint;
            int pose = PoseId(facing, column, guard);
            if (pose != lastPose || worn.bottom != last.bottom || worn.top != last.top || worn.weapon != last.weapon)
            {
                legs.sprite = Frame(worn.bottom, facing, column, guard);
                torso.sprite = Frame(worn.top, facing, column, guard);
                hands.sprite = Frame(worn.weapon, facing, column, guard);
                lastPose = pose;
                last = worn;
            }
            // 같은 자세가 두 프레임 이상 유지될 때도 위치와 투명도는 매번 갱신한다.
            trail?.Draw(guard && column >= Punch);
        }

        internal void Dispose()
        {
            foreach (var frame in cache.Values) Object.Destroy(frame);
            cache.Clear();
            boxingSheet = guardSheet = guardWalkSheet = swaySheet = null;
            checkedBoxing = checkedGuard = checkedGuardWalk = checkedSway = false;
        }
    }
}
