using UnityEngine;
using BedMode = Beak.World.FriendSession.BedMode;

namespace Beak.World
{
    public sealed partial class VillagePlayer
    {
        bool sleeping, inBed, friendInBed, serverBed, overnight, previewSleep, waking;
        Vector2 beforeBed;
        float skipSeconds, nextPulse, requestTime;
        long morning;

        internal VillageBed SleepBed => !Friends.Searching && map.mapId == VillageMap.RoofRoom && bed &&
            !InTransit && bed.Near(CurrentCell) && Inventory.Available && Inventory.HP > 0 ? bed : null;

        void SetFriendBed(bool occupied)
        {
            if (friendInBed == occupied) return;
            friendInBed = occupied;
            if (bed && !inBed && !reviving) bed.Cover(occupied);
        }

        internal void StartSleep()
        {
            if (!SleepBed || Attacking) return;
            if (friendInBed)
            {
                if (quickSlots) quickSlots.Notice("친구가 침대를 사용하고 있어요.");
                return;
            }
            beforeBed = position;
            serverBed = Friends.Online;
            overnight = VillageClock.IsNight(map.Hour);
            morning = VillageClock.NextMorning(VillageClock.Now);
            previewSleep = false;
#if UNITY_EDITOR
            previewSleep = !serverBed && view && view.previewTime;
#endif
            sleeping = true;
            waking = false;
            skipSeconds = 0;
            requestTime = Time.unscaledTime;
            dialogue.Clear();
            if (inventoryWindow) inventoryWindow.ShowButtons(false);
            if (quickSlots) quickSlots.CancelInput();
            if (joystick) joystick.BlockInput(true);
            if (serverBed) Friends.RequestBed(true, CurrentPose());
            else LieDown();
        }

        void LieDown()
        {
            inBed = true;
            nextPulse = Time.unscaledTime + 1;
            Face(Vector2.down);
            position = VillageMap.Center(bed.Cell);
            shadow.enabled = false;
            bed.Cover(true);
            Draw(0, true);
        }

        void UpdateSleep()
        {
            bool skip;
            if (serverBed)
            {
                if (!Friends.Online) { FinishRest("연결이 끊겨 일어났어요."); return; }
                var mode = Friends.BedStatus;
                if ((mode == BedMode.Waiting || waking) && Time.unscaledTime - requestTime > 5)
                {
                    Friends.Stop("침대 사용 응답이 늦어 연결을 종료했어요.");
                    FinishRest(Friends.Status);
                    return;
                }
                if (mode == BedMode.Waiting) return;
                if (mode == BedMode.Occupied) { FinishRest("지금은 침대를 사용할 수 없어요."); return; }
                if (mode == BedMode.Sunrise)
                {
                    // 방문자는 자신의 달력을 건드리지 않는다. 방장만 실제로 건너뛴 시간을 보존한다.
                    bool saved = Inventory.FinishNight(Friends.Visiting ? 0 : Friends.SkippedMs);
                    VillageClock.Offset = Friends.BedTime - System.DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
                    view.RefreshClock();
                    FinishRest(saved ? "아침이에요!   HP·MP 회복" : "회복을 저장하지 못했어요.", true);
                    return;
                }
                if (Friends.Recovery > 0)
                {
                    if (!Inventory.RecoverAtBed(Friends.Recovery))
                    {
                        Friends.Stop("회복 저장 실패");
                        FinishRest("회복을 저장하지 못했어요.");
                        return;
                    }
                    Friends.Recovery = 0;
                }
                if (mode == BedMode.Awake) { FinishRest("침대에서 일어났어요.", true); return; }
                if (!inBed) LieDown();
                overnight = mode == BedMode.Night || mode == BedMode.Skip;
                skip = mode == BedMode.Skip;
            }
            else
            {
                // 직접 연결에서는 동시에 누른 경우 방장부터 낮은 슬롯 번호가 우선한다.
                for (int i = 0; i < Friends.Slot; i++)
                    if ((Friends.Poses[i].effects & 8) != 0 && Friends.Poses[i].map == VillageMap.RoofRoom)
                    {
                        FinishRest("친구가 침대를 사용하고 있어요.");
                        return;
                    }
                if (Time.unscaledTime >= nextPulse)
                {
                    int pulses = 1 + Mathf.FloorToInt(Time.unscaledTime - nextPulse);
                    nextPulse += pulses;
                    if (!Inventory.RecoverAtBed(pulses * 5)) { FinishRest("회복을 저장하지 못했어요."); return; }
                }
                skip = overnight && !Friends.Visiting && Friends.Count == 1;
                if (overnight && ((!previewSleep && VillageClock.Now >= morning) || (skip && skipSeconds >= 3)))
                {
                    bool saved = previewSleep || Friends.Visiting ? Inventory.RecoverAtBed(int.MaxValue) :
                        Inventory.TrySleepUntil(morning);
#if UNITY_EDITOR
                    if (previewSleep) view.previewHour = VillageClock.WakeHour;
                    else
#endif
                    if (saved && !Friends.Visiting) VillageClock.Offset = Inventory.SleepOffset;
                    view.RefreshClock();
                    FinishRest(saved ? "아침이에요!   HP·MP 회복" : "회복을 저장하지 못했어요.");
                    return;
                }
            }

            // 친구가 입장하면 즉시 밝게 복원하고 다시 혼자가 된 순간부터 3초를 센다.
            skipSeconds = skip ? skipSeconds + Time.unscaledDeltaTime : 0;
            Fade(Mathf.SmoothStep(0, 1, Mathf.InverseLerp(.7f, 1.5f, skipSeconds)) *
                (1 - Mathf.SmoothStep(0, 1, Mathf.InverseLerp(2, 3, skipSeconds))));
            dialogue.Layout(quickSlots);
            if (!waking && dialogue.RestControl(bed, overnight)) WakeEarly();
        }

        void WakeEarly()
        {
            if (!serverBed) { FinishRest("침대에서 일어났어요."); return; }
            waking = true;
            requestTime = Time.unscaledTime;
            Friends.RequestBed(false, default);
        }

        void FinishRest(string message, bool useServerCell = false)
        {
            if (useServerCell) beforeBed = VillageMap.Center(Friends.BedExit);
            LeaveBed();
            Draw(0);
            if (quickSlots) quickSlots.Notice(message);
        }

        void LeaveBed()
        {
            sleeping = inBed = waking = false;
            Fade(0);
            bed.Cover(friendInBed);
            position = beforeBed;
            if (!CanStand(position) || OccupiedByFriend(position))
                FindLanding(VillageMap.Cell(position));
            shadow.enabled = true;
            if (dialogue) dialogue.Clear();
            if (joystick) joystick.BlockInput(false);
        }
    }
}
