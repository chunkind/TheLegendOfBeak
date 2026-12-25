using System;
using System.Collections.Generic;
using System.IO;
using UnityEngine;

namespace Beak.World
{
    internal sealed partial class FriendSession
    {
        internal struct ResidentStep
        {
            internal Vector2Int from, to;
            internal int direction;
            internal bool hidden, seated, sleeping, talking;
            internal float start, duration;
            internal float Progress => duration == 0 ? 0 : Mathf.Clamp01((Time.unscaledTime - start) / duration);
            internal Vector2 Point => Vector2.Lerp(VillageMap.Center(from), VillageMap.Center(to), Progress);
        }

        // 거리와 실내에 같은 주민 번호가 존재하므로 맵 번호를 함께 사용한다.
        readonly Dictionary<(int, int), ResidentStep> residents = new();
        internal bool TryResident(int map, int id, out ResidentStep step) =>
            residents.TryGetValue((map, id), out step);

        internal bool HasEnvironment { get; private set; }
        VillageClimate conditions;
        int talkMap, talkId;
        internal int TalkStatus { get; private set; }

        internal VillageClimate ServerClimate(long now)
        {
            var climate = conditions;
            climate.time = now;
            return climate;
        }

        void ReadEnvironment(int size)
        {
            if (size < 13 || (size - 13) % 12 != 0) throw new InvalidDataException();
            // 날짜와 계절은 월드 시계로 계산한다. 구름, 강수 강도, 번개 시각은 서버의 확정값만 쓴다.
            conditions = VillageClimate.Evaluate(WorldTime, Summer, 0, -1, Weather.Clear);
            conditions.clouds = reader.ReadUInt16() / 1000f;
            conditions.strength = reader.ReadUInt16() / 1000f;
            int kind = reader.ReadByte();
            conditions.strike = reader.ReadInt64();
            if (kind > 2 || conditions.clouds > 1 || conditions.strength > 1) throw new InvalidDataException();
            conditions.weather = kind == 2 ? Weather.Storm : conditions.strength <= 0 ? Weather.Clear :
                kind == 1 ? Weather.Snow : Weather.Rain;

            residents.Clear();
            for (int i = 13; i < size; i += 12)
            {
                int map = reader.ReadByte(), id = reader.ReadByte();
                var from = new Vector2Int(reader.ReadByte(), reader.ReadByte());
                var to = new Vector2Int(reader.ReadByte(), reader.ReadByte());
                int direction = reader.ReadByte(), flags = reader.ReadByte();
                int duration = reader.ReadUInt16(), elapsed = reader.ReadUInt16();
                if (direction > 3 || elapsed > duration || from.x >= 100 || from.y >= 100 ||
                    to.x >= 100 || to.y >= 100 || map == 0 || map > VillageMap.ArcheryGym) throw new InvalidDataException();
                residents[(map, id)] = new ResidentStep
                {
                    from = from, to = to, direction = direction,
                    hidden = (flags & 1) != 0, seated = (flags & 2) != 0,
                    sleeping = (flags & 4) != 0, talking = (flags & 8) != 0,
                    start = Time.unscaledTime - elapsed * .001f, duration = duration * .001f
                };
            }
            HasEnvironment = true;
        }

        internal void Talk(FriendPose pose, int resident, bool close)
        {
            if (!Online) return;
            try
            {
                if (!close)
                {
                    SendPosition(pose);
                    talkMap = pose.map;
                    talkId = resident;
                    TalkStatus = -1;
                }
                Packet(WireId.Talk);
                writer.Write((byte)talkMap);
                writer.Write((byte)talkId);
                writer.Write(close);
                FlushPacket();
                if (close) talkMap = talkId = TalkStatus = 0;
            }
            catch (Exception e) when (NetworkError(e)) { Stop("서버 연결이 끊겼어요."); }
        }
    }
}
