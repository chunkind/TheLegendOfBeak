using System;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using UnityEngine;

namespace Beak.World
{
    // 방장이 직접 월드를 연다. 검색 패킷에는 초대 코드나 캐릭터 정보를 넣지 않는다.
    internal sealed partial class FriendSession : IDisposable
    {
        const int Port = 39748, Magic = 0x314B424E;
        const int HeaderBytes = 13, PoseBytes = 15;
        internal const int Capacity = 8;
        enum Kind : byte { Search, Challenge, Join, Full, Update, World, Leave, End }
        sealed class Peer
        {
            public IPEndPoint address;
            public long token;
            public int sequence;
            public double seen;
            public bool extended, home;
        }

        readonly Peer[] peers = new Peer[Capacity];
        readonly byte[] buffer = new byte[1024];
        readonly MemoryStream stream = new(512);
        readonly BinaryWriter writer;
        readonly BinaryReader reader;
        readonly FriendPose[] incoming = new FriendPose[Capacity];
        internal readonly FriendPose[] Poses = new FriendPose[Capacity];
        Socket socket;
        IPEndPoint server;
        long nonce, searchId, challenge;
        int sequence, lastWorld;
        double nextSend, lastSeen, expiry, retryAfter;
        int misses;
        string secret;

        internal bool Hosting { get; private set; }
        internal bool Searching => (socket != null || tcp != null) && !Hosting && !Visiting;
        internal bool Visiting => server != null || remoteGuest;
        internal string Code => Hosting ? secret : null;
        internal int SecondsLeft => Math.Max(0, (int)Math.Ceiling(expiry - Time.realtimeSinceStartupAsDouble));
        internal string Status { get; private set; }
        internal int Slot { get; private set; }
        internal int WorldSequence => lastWorld;
        internal long WorldTime { get; private set; }
        internal long Summer { get; private set; }
        internal int Count
        {
            get
            {
                int count = 1;
                for (int i = 1; i < Capacity; i++) if (Poses[i].map != 0) count++;
                return count;
            }
        }

        internal FriendSession()
        {
            writer = new BinaryWriter(stream);
            reader = new BinaryReader(new MemoryStream(buffer));
        }

        static long RandomId()
        {
            var bytes = new byte[8];
            using var rng = RandomNumberGenerator.Create();
            rng.GetBytes(bytes);
            return BitConverter.ToInt64(bytes, 0) & long.MaxValue;
        }

        internal bool Host(double now)
        {
            if (Visiting || Searching) return false;
            if (tcp != null) { SendWorld(1); return tcp != null; }
            if (UseServer) return Connect(null, now);
            if (!Hosting && !Open(true)) return false;
            Hosting = true;
            challenge = RandomId();
            secret = (RandomId() % 100000000).ToString("D8");
            expiry = now + 300;
            Status = "5분 안에 친구에게 코드를 알려 주세요.";
            return true;
        }

        internal void Lock()
        {
            if (tcp != null) { SendWorld(2); return; }
            secret = null;
            Status = "새 방문을 닫았어요.";
            if (Count == 1) Stop(Status);
        }

        internal void Join(string code, double now)
        {
            if (socket != null || tcp != null || code == null || code.Length != 8) return;
            foreach (var digit in code) if (digit < '0' || digit > '9') return;
            if (now < retryAfter) { Status = "잠시 뒤 다시 시도해 주세요."; return; }
            if (UseServer) { Connect(code, now); return; }
            if (!Open(false)) return;
            secret = code;
            searchId = RandomId();
            nonce = RandomId();
            lastSeen = now;
            Status = "같은 Wi-Fi에서 친구를 찾고 있어요.";
        }

        bool Open(bool host)
        {
            try
            {
                socket = new Socket(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
                socket.Blocking = false;
                socket.EnableBroadcast = !host;
                socket.Bind(new IPEndPoint(IPAddress.Any, host ? Port : 0));
                return true;
            }
            catch (SocketException) { Stop("Wi-Fi 연결과 네트워크 권한을 확인해 주세요."); return false; }
        }

        // 새 코드마다 바뀌는 방장 난수와 방문자의 요청 번호를 함께 확인한다.
        static byte[] Proof(string code, long host, long guest)
        {
            using var mac = new HMACSHA256(Encoding.ASCII.GetBytes(code));
            return mac.ComputeHash(Encoding.ASCII.GetBytes(host.ToString("X16") + guest.ToString("X16")));
        }

        void Begin(Kind kind, long id)
        {
            stream.Position = 0;
            writer.Write(Magic);
            writer.Write((byte)kind);
            writer.Write(id);
        }

        void Send(IPEndPoint address)
        {
            try { socket.SendTo(stream.GetBuffer(), 0, (int)stream.Position, SocketFlags.None, address); }
            catch (SocketException) { /* 다음 전송 주기에 다시 시도하고 응답이 계속 없으면 연결을 해제한다. */ }
        }

        // 서버와 근거리 연결이 같은 순서로 표시 정보를 읽는다. 피해 판정이나 보상에는 사용하지 않는다.
        const int StatusBytes = 22;
        bool extendedHost;
        internal bool SharedHome { get; private set; }
        byte lanEffect;
        uint lanSequence;
        double lanUntil;

        internal void LocalStrike(Skill skill, int direction, bool bow)
        {
            if (socket == null) return;
            lanSequence++;
            bool punch = SkillInfo.RankSource(skill) == Skill.Punch;
            lanEffect = (byte)((direction << 2) | (skill == Skill.Shot ? 2 : punch ? 3 : bow ? 1 : 0));
            lanUntil = Time.unscaledTimeAsDouble + .32;
        }

        void WriteStatus(FriendPose pose)
        {
            writer.Write(pose.actor);
            writer.Write(pose.hp);
            writer.Write(pose.maxHp);
            // 근거리 연결은 버전을 교환하지 않는다. 기존 주먹 열을 유지하고 상태 바이트 상위에 동작 번호만 싣는다.
            int motion = pose.gear.weapon == Gear.Gloves && pose.column >= PlayerOutfit.Boxing
                ? 1 + (pose.column - PlayerOutfit.Boxing) / PlayerAttack.Frames : (int)pose.Sway;
            writer.Write((byte)((pose.effects & 15) | (motion << 4)));
            writer.Write(pose.sequence);
            writer.Write(pose.attack);
        }

        void ReadStatus(ref FriendPose pose, bool doors = false)
        {
            pose.actor = reader.ReadUInt64();
            if (doors) { pose.door = reader.ReadByte(); pose.opening = reader.ReadByte(); }
            pose.hp = reader.ReadInt32();
            pose.maxHp = reader.ReadInt32();
            pose.effects = reader.ReadByte();
            if (tcp == null)
            {
                int motion = pose.effects >> 4;
                if (pose.Sway == SwayMotion.None) pose.effects &= 15;
                int frame = pose.column - PlayerOutfit.Punch;
                if (pose.gear.weapon == Gear.Gloves && motion is >= 1 and <= 6 && (uint)frame < PlayerAttack.Frames)
                    pose.column = PlayerOutfit.Boxing + (motion - 1) * PlayerAttack.Frames + frame;
            }
            pose.sequence = reader.ReadUInt32();
            pose.attack = reader.ReadByte();
        }

        void WritePose(FriendPose pose)
        {
            writer.Write((byte)pose.map);
            writer.Write(pose.woodi);
            writer.Write(pose.point.x);
            writer.Write(pose.point.y);
            writer.Write((byte)pose.facing);
            int column = pose.column;
            if (column >= PlayerOutfit.Boxing)
            {
                // 장비를 바꾼 직후에는 이전 프레임의 권투 동작이 한 번 남을 수 있다.
                if (pose.gear.weapon != Gear.Gloves) column = 0;
                else if (tcp == null || Bag == null)
                    column = PlayerOutfit.Punch + (column - PlayerOutfit.Boxing) % PlayerAttack.Frames;
            }
            writer.Write((byte)column);
            writer.Write((byte)pose.gear.weapon);
            writer.Write((byte)pose.gear.top);
            writer.Write((byte)pose.gear.bottom);
        }

        FriendPose ReadPose() => new()
        {
            map = reader.ReadByte(), woodi = reader.ReadBoolean(),
            point = new Vector2(reader.ReadSingle(), reader.ReadSingle()),
            facing = reader.ReadByte(), column = reader.ReadByte(),
            gear = new PlayerEquipment { weapon = (Gear)reader.ReadByte(), top = (Gear)reader.ReadByte(), bottom = (Gear)reader.ReadByte() }
        };

        internal void Tick(double now, FriendPose local, long clock, long summer)
        {
            if (tcp != null) { TickServer(now, local); return; }
            if (socket == null) return;
            local.actor = (ulong)(Slot + 1);
            local.sequence = lanSequence;
            local.attack = Time.unscaledTimeAsDouble < lanUntil ? lanEffect : (byte)0;
            if (Searching) Poses[0] = local;
            if (Hosting)
            {
                Poses[0] = local;
                for (int i = 1; i < Capacity; i++)
                    if (peers[i] != null && now - peers[i].seen > 8) Remove(i);
                if (Code != null && now >= expiry) Lock();
                if (Hosting && Code == null && Count == 1) Stop("방문이 끝났어요.");
            }
            // 한 프레임의 수신량을 제한해 네트워크가 조작과 렌더링을 막지 않도록 한다.
            try
            {
                for (int i = 0; i < 32 && socket != null && socket.Poll(0, SelectMode.SelectRead); i++)
                {
                    EndPoint source = new IPEndPoint(IPAddress.Any, 0);
                    int size = socket.ReceiveFrom(buffer, ref source);
                    if (size < HeaderBytes) continue;
                    reader.BaseStream.Position = 0;
                    if (reader.ReadInt32() != Magic) continue;
                    var kind = (Kind)reader.ReadByte();
                    long token = reader.ReadInt64();
                    if (Hosting) ReceiveHost((IPEndPoint)source, kind, token, size, now);
                    else if (token == (kind == Kind.Challenge ? searchId : nonce)) ReceiveGuest((IPEndPoint)source, kind, size, now);
                }
            }
            catch (SocketException) { /* 일시적인 수신 실패는 아래 무응답 시간으로 판정한다. */ }
            if (socket == null) return;
            if (!Hosting && now - lastSeen > (Searching ? 5 : 8))
            {
                if (Searching && ++misses >= 5) { retryAfter = now + 10; misses = 0; }
                Stop(Searching ? "코드와 같은 Wi-Fi 연결을 확인해 주세요." : "친구와 연결이 끊겼어요.");
                return;
            }
            if (now < nextSend) return;
            nextSend = now + (Searching ? .65 : .08);
            sequence++;
            if (Searching)
            {
                Begin(Kind.Search, searchId);
                Send(new IPEndPoint(IPAddress.Broadcast, Port));
            }
            else if (Visiting)
            {
                Begin(Kind.Update, nonce);
                writer.Write(sequence);
                WritePose(local);
                // 구형 방장이 확장 패킷을 무시하면 기존 크기의 이동 패킷도 보낸다.
                WriteStatus(local);
                writer.Write(local.door);
                writer.Write(local.opening);
                Send(server);
                stream.Position -= 2;
                if (!SharedHome) Send(server);
                if (!extendedHost)
                {
                    stream.Position -= StatusBytes;
                    Send(server);
                }
            }
            else
            {
                for (int i = 1; i < Capacity; i++)
                {
                    var peer = peers[i];
                    if (peer == null) continue;
                    Begin(Kind.World, peer.token);
                    writer.Write(sequence);
                    writer.Write((byte)i);
                    writer.Write(clock);
                    writer.Write(summer);
                    foreach (var pose in Poses) WritePose(pose);
                    if (peer.extended) foreach (var pose in Poses) WriteStatus(pose);
                    if (peer.home)
                    {
                        foreach (var pose in Poses) { writer.Write(pose.door); writer.Write(pose.opening); }
                        for (int j = 0; j < 3; j++)
                        {
                            var fish = Bag?.InTank(j) ?? default;
                            writer.Write((byte)fish.id);
                            writer.Write((byte)fish.growth);
                        }
                    }
                    Send(peer.address);
                }
            }
        }

        void ReceiveHost(IPEndPoint source, Kind kind, long token, int size, double now)
        {
            int free = -1;
            for (int i = 1; i < Capacity; i++)
            {
                var peer = peers[i];
                if (peer == null) { if (free < 0) free = i; continue; }
                if (!peer.address.Equals(source)) continue;
                if (peer.token != token) return;
                if (kind == Kind.Leave) Remove(i);
                bool home = size == HeaderBytes + 4 + PoseBytes + StatusBytes + 2;
                bool extended = home || size == HeaderBytes + 4 + PoseBytes + StatusBytes;
                if (kind != Kind.Update || (!extended && size != HeaderBytes + 4 + PoseBytes)) return;
                int number = reader.ReadInt32();
                var pose = ReadPose();
                if (number <= peer.sequence || !pose.Valid || pose.woodi != Poses[i].woodi) return;
                if (extended)
                {
                    ReadStatus(ref pose);
                    if (!pose.ValidStatus) return;
                    peer.extended = true;
                    if (home)
                    {
                        pose.door = reader.ReadByte();
                        pose.opening = reader.ReadByte();
                        peer.home = true;
                    }
                }
                pose.actor = (ulong)(i + 1);
                peer.sequence = number;
                peer.seen = now;
                Poses[i] = pose;
                return;
            }
            if (Code == null) return;
            if (kind == Kind.Search && size == HeaderBytes)
            {
                Begin(Kind.Challenge, token);
                writer.Write(challenge);
                writer.Write(Proof(Code, token, challenge));
                Send(source);
            }
            if (kind != Kind.Join || size != HeaderBytes + 32 + PoseBytes) return;
            var expected = Proof(Code, challenge, token);
            int difference = 0;
            foreach (byte b in expected) difference |= b ^ reader.ReadByte();
            var initial = ReadPose();
            if (difference != 0 || !initial.Valid) return;
            if (free < 0) { Begin(Kind.Full, token); Send(source); return; }
            peers[free] = new Peer { token = token, address = source, seen = now };
            initial.map = Poses[0].map;
            initial.point = Poses[0].point;
            initial.actor = (ulong)(free + 1);
            Poses[free] = initial;
        }

        void ReceiveGuest(IPEndPoint source, Kind kind, int size, double now)
        {
            if (source.Port != Port || Visiting && !source.Equals(server)) return;
            if (Searching && kind == Kind.Challenge && size == HeaderBytes + 8 + 32)
            {
                // 같은 네트워크에 다른 방장이 있어도 입력한 코드와 일치하는 방장에게만 입장한다.
                long host = reader.ReadInt64();
                int difference = 0;
                foreach (byte b in Proof(secret, searchId, host)) difference |= b ^ reader.ReadByte();
                if (difference != 0) return;
                Begin(Kind.Join, nonce);
                writer.Write(Proof(secret, host, nonce));
                WritePose(Poses[0]);
                Send(source);
                return;
            }
            if (Searching && kind == Kind.Full) { Stop("친구 월드가 가득 찼어요."); return; }
            if (Visiting && kind == Kind.End) { Stop("방장이 월드를 닫았어요."); return; }
            const int worldBytes = HeaderBytes + 21 + Capacity * PoseBytes;
            bool home = size == worldBytes + Capacity * (StatusBytes + 2) + 6;
            bool extended = home || size == worldBytes + Capacity * StatusBytes;
            if (kind != Kind.World || (!extended && size != worldBytes)) return;
            int number = reader.ReadInt32(), slot = reader.ReadByte();
            long clock = reader.ReadInt64(), start = reader.ReadInt64();
            if (number <= lastWorld || slot < 1 || slot >= Capacity || Visiting && slot != Slot ||
                clock <= 0 || clock > 10000000000000L || start <= 0 || start > 4000000) return;
            for (int i = 0; i < Capacity; i++)
            {
                incoming[i] = ReadPose();
                if ((incoming[i].map != 0 || i == 0 || i == slot) && !incoming[i].Valid) return;
            }
            if (extended)
            {
                for (int i = 0; i < Capacity; ++i)
                {
                    ReadStatus(ref incoming[i]);
                    if (!incoming[i].ValidStatus) return;
                }
            }
            if (home)
            {
                for (int i = 0; i < Capacity; i++)
                {
                    incoming[i].door = reader.ReadByte();
                    incoming[i].opening = reader.ReadByte();
                }
                for (int i = 0; i < 3; i++)
                {
                    int id = reader.ReadByte(), growth = reader.ReadByte();
                    if (id > Fishing.Species.Length || growth > 3) return;
                    HostTank[i] = new PlayerInventory.TankFish { id = id, growth = growth };
                }
            }
            SharedHome = home;
            extendedHost = extended;
            Array.Copy(incoming, Poses, Capacity);
            if (Searching) nextSend = 0;
            server = source;
            Slot = slot;
            lastSeen = now;
            lastWorld = number;
            WorldTime = clock;
            Summer = start;
            misses = 0;
            secret = null;
            Status = "친구 월드를 방문 중이에요.";
        }

        void Remove(int i)
        {
            peers[i] = null;
            Poses[i] = default;
        }

        internal void Stop(string message)
        {
            DisconnectServer();
            if (server != null) { Begin(Kind.Leave, nonce); Send(server); }
            for (int i = 1; i < Capacity; i++)
            {
                if (peers[i] != null) { Begin(Kind.End, peers[i].token); Send(peers[i].address); }
                Remove(i);
            }
            socket?.Dispose();
            socket = null;
            server = null;
            Hosting = false;
            secret = null;
            Slot = sequence = lastWorld = 0;
            SharedHome = extendedHost = false;
            lanUntil = 0;
            nextSend = 0;
            Poses[0] = default;
            Status = message;
        }

        public void Dispose()
        {
            Stop(null);
            writer.Dispose();
            reader.Dispose();
        }
    }
}
