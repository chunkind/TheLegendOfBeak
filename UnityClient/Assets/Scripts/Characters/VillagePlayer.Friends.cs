using UnityEngine;

namespace Beak.World
{
    public sealed partial class VillagePlayer
    {
        internal readonly FriendSession Friends = new();
        readonly FriendAvatar[] guests = new FriendAvatar[FriendSession.Capacity];
        bool visitingWorld;
        int syncedWorld;
        bool serverCalendar;

        internal FriendPose CurrentPose() => new()
        {
            woodi = outfit.woodiIcons, map = map.mapId,
            point = sleeping && serverBed ? beforeBed : position,
            column = friendPose, facing = (int)facing, gear = Inventory.Equipment,
            hp = Inventory.HP, maxHp = Inventory.MaxHP,
            effects = (byte)((Inventory.Dodging ? 2 : 0) | (Inventory.Healing ? 4 : 0) | (inBed ? 8 : 0))
        };

        void OnServerCombat(int kind, int amount, Vector2 point)
        {
            if (kind == 2) RewardKill();
            if (kind == 1 && forest) ShowHit(point, amount, false);
            if (kind == 3 && Inventory.ApplyServerDamage(amount) && forest)
            {
                forest.FlashDamage();
                ShowHit(position, amount, true);
            }
        }

        void TickFriends()
        {
            var session = Friends;
            if (friendInBed && !session.Hosting && !session.Visiting) SetFriendBed(false);
            if (!session.Online && serverCalendar)
            {
                serverCalendar = false;
                VillageClock.Offset = Inventory.SleepOffset;
                view.SetCalendar(Inventory.SummerStart, inventoryId);
                view.RefreshClock();
            }
            if (!session.Hosting && !session.Searching && !session.Visiting && !visitingWorld)
            {
                ClearGuests();
                return;
            }
            var local = CurrentPose();
            if (!session.UseServer) local.gear = friendGear;
            session.Experience = (Inventory.Level - 1) * PlayerInventory.ExperiencePerLevel + Inventory.LevelExperience;
            if (InTransit || Inventory.HP <= 0) session.Fighting = false;
            int count = session.Count;
            session.Tick(Time.realtimeSinceStartupAsDouble, local, VillageClock.Now, Inventory.SummerStart);
            if (session.Online && session.Hosting && !serverCalendar && session.WorldSequence > 0)
            {
                serverCalendar = true;
                VillageClock.Offset = session.WorldTime - System.DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
                view.SetCalendar(session.Summer, inventoryId);
                view.RefreshClock();
                Frozen = view.Climate.season == Season.Winter;
            }
            if (session.Hosting && count != session.Count && quickSlots)
                quickSlots.Notice(session.Count > count ? "친구가 방문했어요." : "친구가 돌아갔어요.");
            if (session.Visiting && !visitingWorld)
            {
                if (InTransit || !SavePosition(true) || !ArriveAtFriend())
                    session.Stop("친구 옆에 도착할 수 없어요.");
                else
                {
                    visitingWorld = true;
                    inventoryWindow.FinishVisit();
                    quickSlots.Notice("친구 월드에 도착했어요.");
                }
            }
            if (visitingWorld && !session.Visiting && !InTransit && Inventory.HP > 0)
            {
                // 이동 연출이나 부활을 마친 뒤 본래 월드의 시간과 위치를 함께 복구한다.
                visitingWorld = false;
                syncedWorld = 0;
                attack.Stop();
                inventoryWindow.FinishVisit();
                dialogue.Clear();
                quickSlots.CancelInput();
                if (quickSlots.Editing) quickSlots.ClosePicker();
                VillageClock.Offset = Inventory.SleepOffset;
                view.SetCalendar(Inventory.SummerStart, inventoryId);
                view.RefreshClock();
                Frozen = view.Climate.season == Season.Winter;
                RestorePosition();
                quickSlots.Notice(session.Status);
            }
            if (session.Visiting && session.WorldSequence != syncedWorld)
            {
                syncedWorld = session.WorldSequence;
                // 단말 시계의 오차만 보정하고 방문자의 수면 기록은 변경하지 않는다.
                long diff = session.WorldTime - VillageClock.Now;
                if (System.Math.Abs(diff) > 1000) VillageClock.Offset += diff;
            }
            bool occupied = false;
            for (int i = 0; i < guests.Length; i++)
            {
                var pose = session.Poses[i];
                bool active = i != session.Slot && pose.map != 0;
                if (guests[i] != null && (!active || guests[i].Woodi != pose.woodi || guests[i].Actor != pose.actor))
                {
                    guests[i].Dispose();
                    guests[i] = null;
                }
                if (!active) continue;
                guests[i] ??= new FriendAvatar(pose.woodi, pose.actor);
                if (session.Online && session.Lines[i].Active) pose.gear.weapon = Gear.None;
                if (pose.map == VillageMap.RoofRoom && (pose.effects & 8) != 0) occupied = true;
                guests[i].Draw(map, pose);
            }
            SetFriendBed(occupied);
        }

        bool ArriveAtFriend()
        {
            var host = Friends.Poses[0];
            var area = ResolveMap(host.map);
            if (!area || host.point.x >= area.size.x || -host.point.y >= area.size.y) return false;
            PrepareResidents(area);
            VillageClock.Offset = Friends.WorldTime - System.DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
            view.SetCalendar(Friends.Summer, host.woodi ? "Woodi" : "Hari");
            view.RefreshClock();
            Frozen = view.Climate.season == Season.Winter;
            var center = VillageMap.Cell(host.point);
            if (Friends.Online && Friends.Poses[Friends.Slot].map == host.map)
            {
                var landing = Friends.Poses[Friends.Slot].point;
                Enter(area, VillageMap.Cell(landing), Vector2.down);
                if (forest) forest.Sync(Friends, 0);
                if (!CanStand(position)) FindLanding(CurrentCell);
                Draw(0);
                return true;
            }
            Enter(area, center, Vector2.down);
            // 먼저 도착한 방문객과 출입구를 피하고 방장과 나란히 설 수 있는 칸을 우선한다.
            int best = int.MaxValue;
            for (int y = 0; y < area.size.y; y++)
            for (int x = 0; x < area.size.x; x++)
            {
                var cell = new Vector2Int(x, y);
                int distance = (cell - center).sqrMagnitude * 2 + (y == center.y ? 0 : 1);
                if (distance >= best) continue;
                var candidate = VillageMap.Center(cell);
                if (!CanStand(candidate) || OccupiedByFriend(candidate)) continue;
                bool doorway = false;
                foreach (var portal in map.passages)
                    if (VillageMap.Cell(portal.transform.localPosition) == cell) { doorway = true; break; }
                if (doorway) continue;
                position = candidate;
                best = distance;
            }
            if (best != int.MaxValue) { Draw(0); return true; }
            VillageClock.Offset = Inventory.SleepOffset;
            view.SetCalendar(Inventory.SummerStart, inventoryId);
            view.RefreshClock();
            Frozen = view.Climate.season == Season.Winter;
            RestorePosition();
            return false;
        }

        bool OccupiedByFriend(Vector2 point)
        {
            for (int i = 0; i < Friends.Poses.Length; i++)
            {
                var pose = Friends.Poses[i];
                if (i != Friends.Slot && pose.map == map.mapId && Overlap(point, pose.point)) return true;
            }
            return false;
        }

        internal FriendAvatar Guest(int slot) => guests[slot];

        void ClearGuests()
        {
            for (int i = 0; i < guests.Length; i++)
            {
                guests[i]?.Dispose();
                guests[i] = null;
            }
        }

        void DisposeFriends()
        {
            ClearGuests();
            Friends.Dispose();
            if (visitingWorld || serverCalendar) VillageClock.Offset = Inventory.SleepOffset;
        }
    }
}
