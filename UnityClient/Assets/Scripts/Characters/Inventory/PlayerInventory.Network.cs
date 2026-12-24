using System;
using System.IO;
using UnityEngine;

namespace Beak.World
{
    // C++ UnityProgress.inl에서 읽는 요청 번호와 같다.
    internal enum BagAction : byte { Update = 0, Revive = 1, Upgrade = 2, Cast = 3, Trade = 4, Drink = 5, Rod = 6, Bait = 7, Food = 8, SellFish = 9, Deposit = 10, Withdraw = 11, Feed = 12, Arcade = 13 }

    internal sealed partial class FriendSession
    {
        internal PlayerInventory Bag;
        internal Func<FriendPose> GetPose;
        internal readonly PlayerInventory.TankFish[] HostTank = new PlayerInventory.TankFish[3];
        internal int Hand;
        internal bool Rejected;
        internal bool Submit(BagAction operation, int a = 0, int b = 0)
        {
            if (!Online) return false;
            try
            {
                if (GetPose != null) SendPosition(GetPose());
                Packet(WireId.Bag);
                writer.Write((byte)operation);
                writer.Write(a);
                writer.Write(b);
                FlushPacket();
                return true;
            }
            catch (Exception e) when (NetworkError(e)) { Stop("서버 연결이 끊겼어요."); return false; }
        }

#if UNITY_EDITOR
        internal bool DebugWorld(int minute, int weather, bool reset)
        {
            if (!Online || !Hosting || !System.Net.IPAddress.IsLoopback(((System.Net.IPEndPoint)tcp.Client.RemoteEndPoint).Address)) return false;
            try
            {
                Packet(WireId.DebugWorld);
                if (reset) { writer.Write((byte)16); writer.Write(true); }
                else
                {
                    writer.Write((byte)8);
                    writer.Write((byte)(minute < 128 ? minute : (minute & 127) | 128));
                    if (minute >= 128) writer.Write((byte)(minute >> 7));
                }
                writer.Write((byte)24);
                writer.Write((byte)(reset ? 0 : weather == 3 ? 4 : weather == 4 ? 3 : weather));
                FlushPacket();
                return true;
            }
            catch (Exception e) when (NetworkError(e)) { Stop("서버 연결이 끊겼어요."); return false; }
        }
#endif
    }

    public sealed partial class PlayerInventory
    {
        internal FriendSession Session;
        internal bool NewLengthRecord { get; private set; }
        internal bool Online => Session?.Online == true;
        int pending;
        Record confirmed;

        // 서버의 가방 응답(WireId.Bag) 크기. ReadBag이 읽는 순서와 항목 수를 그대로 더한 값이다.
        // 어종·미끼·스킬 수가 바뀌면 이 값도 함께 바뀌므로 서버와 같은 형식인지 확인해야 한다.
        internal static readonly int BagReplyBytes =
            1 + 4 +                                                          // 요청 번호, 결과
            4 * (6 + 2 +                                                     // 경험치·체력·마나·돈·포션 2종, 낚싯대·먹이
                 Fishing.Baits.Length + Fishing.Species.Length * (3 + FullGrowth) + // 미끼, 어종별 수량·최장·잡은 수·성장 칸
                 SkillInfo.Count) +                                          // 스킬 단계
            8 * TankSize + 8;                                                // 어항, 먹이 준 날

        // 연속 입력은 화면에 즉시 표시하되 마지막 승인 전에는 저장 파일에 쓰지 않는다.
        bool Commit(Record next, BagAction op, int a = 0, int b = 0)
        {
            if (!Online) return Save(next);
            if (!Session.Submit(op, a, b)) return false;
            if (pending++ == 0) confirmed = record;
            record = next;
            Revision++;
            return true;
        }

        internal void Rollback()
        {
            if (pending == 0) return;
            pending = 0;
            Save(confirmed);
        }

        internal void WriteBag(BinaryWriter w)
        {
            var s = record;
            w.Write(s.hp); w.Write(s.mp); w.Write(s.money); w.Write(s.hpPotions); w.Write(s.mpPotions);
            w.Write(s.rod ? 1 : 0); w.Write(s.food);
            foreach (int n in s.bait) w.Write(n);
            foreach (int n in s.fish) w.Write(n);
            foreach (int n in s.raised) w.Write(n);
            foreach (int n in s.longest) w.Write(n);
            foreach (long n in s.catches) w.Write((uint)n);
            foreach (var fish in s.tank) { w.Write(fish.id); w.Write(fish.growth); }
            foreach (int rank in s.skillRanks) w.Write(rank);
            w.Write(s.fedDay);
        }

        internal void ReadBag(BinaryReader r)
        {
            var op = (BagAction)r.ReadByte();
            int result = r.ReadInt32();
            var s = record;
            s.experience = r.ReadInt32();
            s.hp = r.ReadInt32(); s.mp = r.ReadInt32(); s.money = r.ReadInt32();
            s.hpPotions = r.ReadInt32(); s.mpPotions = r.ReadInt32();
            s.rod = r.ReadInt32() != 0; s.food = r.ReadInt32();
            int[] Read(int length)
            {
                int[] values = new int[length];
                for (int i = 0; i < length; i++) values[i] = r.ReadInt32();
                return values;
            }
            int species = Fishing.Species.Length;
            s.bait = Read(Fishing.Baits.Length); s.fish = Read(species);
            s.raised = Read(species * FullGrowth); s.longest = Read(species);
            s.catches = new long[species];
            for (int i = 0; i < species; i++) s.catches[i] = r.ReadUInt32();
            s.tank = new TankFish[TankSize];
            for (int i = 0; i < TankSize; i++) s.tank[i] = new TankFish { id = r.ReadInt32(), growth = r.ReadInt32() };
            s.skillRanks = Read(SkillInfo.Count); s.fedDay = r.ReadInt64();
            if (s.experience < 0 || s.hp < 0 || s.hp > s.MaxHP || s.mp < 0 || s.mp > s.MaxMP ||
                s.money < 0 || s.hpPotions < 0 || s.mpPotions < 0 || !ValidFishing(s) || !ValidTank(s) ||
                s.SkillPoints < 0 || s.skillRanks[0] != 0 || s.skillRanks[(int)Skill.Basic] != 1) throw new InvalidDataException();
            for (int i = (int)Skill.Heal; i < SkillInfo.Count; i++)
                if (s.skillRanks[i] < 1 || s.skillRanks[i] > SkillInfo.MaxRank) throw new InvalidDataException();
            if (op == BagAction.Arcade)
            {
                if ((uint)result > 3) throw new InvalidDataException();
                Session.Hand = result;
            }
            else if (op != BagAction.Update && pending > 0) pending--;
            if (op == BagAction.Update)
                for (int i = 0; i < species; i++)
                    if (s.fish[i] > record.fish[i]) NewLengthRecord = s.longest[i] > record.longest[i];
            if (result == 0) Session.Rejected = true;
            // 승인된 중간 결과도 즉시 보존한다. 이후 요청의 예상치는 화면에만 유지한다.
            if (pending > 0)
            {
                confirmed = s;
                if (!Persist(confirmed)) throw new IOException();
            }
            else if (!Save(s)) throw new IOException();
        }
    }
}