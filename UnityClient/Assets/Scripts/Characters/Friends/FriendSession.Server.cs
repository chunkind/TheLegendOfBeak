using System;
using System.IO;
using System.Net.Sockets;
using System.Text;
using System.Threading.Tasks;
using UnityEngine;

namespace Beak.World
{
    internal sealed partial class FriendSession
    {
        internal enum FishPhase : byte { Idle, Wait, Bite, Caught, Missed, Early, NoRod, NoWater, Full, Stopped }
        internal enum FishAction : byte { Cast = 1, Reel, Cancel, Early }
        internal struct FishLine
        {
            internal uint number;
            internal FishPhase phase;
            internal Vector2Int cell;
            internal bool ice, together;
            internal int cm, species;
            internal float wait, rise, start;
            internal bool Active => phase == FishPhase.Wait || phase == FishPhase.Bite;
            // 서버가 입질을 알리기 전에는 네트워크 지연 중에도 느낌표를 먼저 띄우지 않는다.
            internal float Age => phase == FishPhase.Wait ? Mathf.Min(wait + rise - .001f, Time.unscaledTime - start)
                : Time.unscaledTime - start;
        }
        internal readonly FishLine[] Lines = new FishLine[Capacity];
        uint castNumber;

        FishLine ReadLine()
        {
            var line = new FishLine { number = reader.ReadUInt32(), phase = (FishPhase)reader.ReadByte(),
                cell = new Vector2Int(reader.ReadByte(), reader.ReadByte()) };
            int flags = reader.ReadByte(), shadow = reader.ReadByte();
            line.ice = (flags & 1) != 0;
            line.together = (flags & 2) != 0;
            line.wait = reader.ReadUInt16() * .001f;
            line.rise = reader.ReadUInt16() * .001f;
            float left = reader.ReadUInt16() * .001f;
            line.start = Time.unscaledTime - line.wait - line.rise + left -
                (line.phase == FishPhase.Bite ? Fishing.BiteSeconds : 0);
            // PC판 도감에서는 빙어가 쏘가리보다 앞선다. 입질 중에는 크기 구간만 받는다.
            line.species = reader.ReadByte() switch { 4 => 0, 5 => 1, 6 => 2, 7 => 4, 8 => 3, 9 => 5, _ => -1 };
            line.cm = reader.ReadByte();
            if (line.Active) line.cm = shadow switch { 1 => 16, 2 => 27, 3 => 41, 4 => 60, _ => 61 };
            if (line.phase == FishPhase.Caught && line.species < 0 || line.cell.x >= 100 || line.cell.y >= 100 ||
                line.wait > 5 || line.rise > 1 || shadow > 5) throw new InvalidDataException();
            return line;
        }

        internal uint Fish(FishAction action, FriendPose pose, int bait)
        {
            if (!Online) return 0;
            try
            {
                if (action == FishAction.Cast)
                {
                    SendPosition(pose);
                    ++castNumber;
                }
                Packet(WireId.Fish);
                writer.Write(castNumber);
                writer.Write((byte)action);
                writer.Write((byte)bait);
                FlushPacket();
                return castNumber;
            }
            catch (Exception e) when (NetworkError(e)) { Stop("서버 연결이 끊겼어요."); return 0; }
        }

        internal struct Monster
        {
            internal ulong id;
            internal Vector2Int cell;
            internal byte facing, state, hp;
        }

        internal const string AddressKey = "Beak.Friend.Server";
        internal const string ModeKey = "Beak.Friend.UseServer";
        const string DefaultAddress = "ddubu.ddns.net:8989";
        const string MigrationKey = "Beak.Friend.HomeServerV1";
        internal string Address = DefaultAddress;
        internal bool UseServer = true;
        internal void LoadSettings()
        {
            Address = PlayerPrefs.GetString(AddressKey, DefaultAddress);
            UseServer = PlayerPrefs.GetInt(ModeKey, 1) != 0;

            // 업데이트 후 직접 선택한 로컬 테스트 주소와 Wi-Fi 방식은 다음 실행에도 유지한다.
            if (PlayerPrefs.HasKey(MigrationKey)) return;
            if (Address == "127.0.0.1:8989" || Address == "192.168.45.42:8989" || Address == DefaultAddress)
            {
                Address = DefaultAddress;
                UseServer = true;
                PlayerPrefs.SetString(AddressKey, Address);
                PlayerPrefs.SetInt(ModeKey, 1);
            }
            PlayerPrefs.SetInt(MigrationKey, 1);
            PlayerPrefs.Save();
        }
        internal bool Online => tcp != null && (Hosting || remoteGuest);
        internal readonly Monster[] Monsters = new Monster[100];
        internal int MonsterCount, MonsterMap;
        internal int Experience;
        internal bool Fighting;
        internal Action<int, int, Vector2> CombatEvent;
        internal Action<ulong, byte> BoxingHit;
        TcpClient tcp;
        Task connecting;
        NetworkStream wire;
        bool remoteGuest, admitted;
        internal (int map, Vector2 point)? Correction;
        string joinCode;
        readonly byte[] input = new byte[65536];
        int buffered, strikeNumber;

        internal static bool ParseAddress(string text, out string host, out int port)
        {
            port = 8989;
            var parts = text.Trim().Split(':');
            host = parts[0];
            return parts.Length <= 2 && host.Length > 0 && host.Length <= 253 &&
                Uri.CheckHostName(host) != UriHostNameType.Unknown &&
                (parts.Length == 1 || int.TryParse(parts[1], out port) && port > 0 && port <= 65535);
        }

        bool Connect(string code, double now)
        {
            if (!ParseAddress(Address, out var host, out var port)) { Status = "서버 주소를 확인해 주세요."; return false; }
            try
            {
                tcp = new TcpClient(AddressFamily.InterNetwork) { NoDelay = true, SendTimeout = 300 };
                connecting = tcp.ConnectAsync(host, port);
                joinCode = code;
                lastSeen = now;
                Status = "게임 서버에 연결 중이에요.";
                return true;
            }
            catch (Exception e) when (NetworkError(e)) { Stop("서버 주소와 연결을 확인해 주세요."); return false; }
        }

        static bool NetworkError(Exception e) => e is IOException || e is SocketException ||
            e is ObjectDisposedException || e is InvalidDataException || e is OperationCanceledException;

        void DisconnectServer()
        {
            Bag?.Rollback();
            Hand = 0;
            Array.Clear(HostTank, 0, HostTank.Length);
            BedStatus = BedMode.Awake;
            Recovery = 0;
            residents.Clear();
            HasEnvironment = false;
            TalkStatus = talkMap = talkId = 0;
            Array.Clear(Lines, 0, Lines.Length);
            tcp?.Close();
            tcp = null;
            wire = null;
            connecting = null;
            buffered = MonsterMap = MonsterCount = strikeNumber = 0;
            remoteGuest = admitted = false;
            Correction = null;
            joinCode = null;
        }

        // PC 클라이언트와 동일한 4바이트 크기·패킷 번호 헤더를 사용한다.
        void Packet(ushort id)
        {
            stream.Position = 0;
            writer.Write((ushort)0);
            writer.Write(id);
        }

        void FlushPacket()
        {
            var data = stream.GetBuffer();
            int size = (int)stream.Position;
            data[0] = (byte)size;
            data[1] = (byte)(size >> 8);
            wire.Write(data, 0, size);
        }

        // 기존 Protocol.proto의 C_World 필드 1(action)과 2(code)는 이 두 형식만 전송한다.
        void SendWorld(byte action)
        {
            try
            {
                Packet(WireId.WorldCommand);
                writer.Write((byte)8);
                writer.Write(action);
                if (action == 3)
                {
                    writer.Write((byte)18);
                    writer.Write((byte)8);
                    writer.Write(Encoding.ASCII.GetBytes(joinCode));
                }
                FlushPacket();
            }
            catch (Exception e) when (NetworkError(e)) { Stop("서버 연결이 끊겼어요."); }
        }

        internal enum BedMode : byte { Awake, Rest, Night, Skip, Occupied, Sunrise, Recover, Waiting }
        internal BedMode BedStatus { get; private set; }
        internal int Recovery;
        internal int SkippedMs { get; private set; }
        internal long BedTime { get; private set; }
        internal Vector2Int BedExit { get; private set; }

        internal void RequestBed(bool enter, FriendPose pose)
        {
            if (!Online) return;
            try
            {
                if (enter)
                {
                    Recovery = 0;
                    BedStatus = BedMode.Waiting;
                    SendPosition(pose);
                }
                Packet(WireId.Bed);
                writer.Write(enter);
                FlushPacket();
            }
            catch (Exception e) when (NetworkError(e)) { Stop("서버 연결이 끊겼어요."); }
        }

        void SendPosition(FriendPose pose)
        {
            Packet(WireId.Position);
            WritePose(pose);
            writer.Write((byte)((Fighting ? 1 : 0) | pose.effects));
            writer.Write(pose.hp);
            writer.Write(pose.maxHp);
            if (Bag != null) { writer.Write(pose.door); writer.Write(pose.opening); }
            FlushPacket();
        }

        internal void Strike(FriendPose pose, Skill skill, int rank, int direction, bool rightHand = false)
        {
            if (!Online) return;
            try
            {
                SendPosition(pose);
                Packet(WireId.Strike);
                writer.Write(++strikeNumber);
                // 8판에서는 별도 시전 없이 이어지는 오른손만 스킬 번호의 최상위 비트로 구분한다.
                writer.Write((byte)((int)skill | (rightHand ? 0x80 : 0)));
                writer.Write((byte)rank);
                writer.Write((byte)direction);
                FlushPacket();
            }
            catch (Exception e) when (NetworkError(e)) { Stop("서버 연결이 끊겼어요."); }
        }

        void TickServer(double now, FriendPose pose)
        {
            bool wasOnline = Online;
            if (now - lastSeen > 8) { Stop("게임 서버에서 응답이 없어요."); return; }
            try
            {
                if (connecting != null)
                {
                    if (!connecting.IsCompleted) return;
                    connecting.GetAwaiter().GetResult();
                    connecting = null;
                    wire = tcp.GetStream();
                    Packet(WireId.Hello);
                    writer.Write(Bag == null ? 5 : 8);
                    WritePose(pose);
                    writer.Write(Experience);
                    Bag?.WriteBag(writer);
                    FlushPacket();
                    SendWorld(joinCode == null ? (byte)1 : (byte)3);
                    if (tcp == null) return;
                }

                // TCP는 한 패킷이 여러 번에 나뉘거나 여러 패킷이 묶여 도착할 수 있다.
                if (tcp.Client.Poll(0, SelectMode.SelectRead))
                {
                    int n = wire.Read(input, buffered, input.Length - buffered);
                    if (n == 0) { Stop("서버 연결이 종료됐어요."); return; }
                    buffered += n;
                }
                int offset = 0;
                while (buffered - offset >= 4)
                {
                    int size = input[offset] | input[offset + 1] << 8;
                    int id = input[offset + 2] | input[offset + 3] << 8;
                    if (size < 4) throw new InvalidDataException();
                    if (buffered - offset < size) break;
                    if (id is WireId.World or WireId.Combat or WireId.Admission or WireId.Environment or
                        WireId.Talk or WireId.Bed or WireId.Bag or WireId.Correction)
                    {
                        if (size - 4 > buffer.Length) throw new InvalidDataException();
                        Buffer.BlockCopy(input, offset + 4, buffer, 0, size - 4);
                        reader.BaseStream.Position = 0;
                        ReadServer(id, size - 4, now);
                        if (tcp == null) return;
                        lastSeen = now;
                    }
                    offset += size;
                }
                buffered -= offset;
                if (offset > 0 && buffered > 0) Buffer.BlockCopy(input, offset, input, 0, buffered);
                if (!Online) return;
                if (Hosting && Code != null && now >= expiry) { Lock(); expiry = now + 10; }
                // 첫 입장과 충돌 보정 직전의 좌표를 다시 보내지 않는다.
                if (tcp != null && wasOnline && Correction == null && now >= nextSend)
                {
                    nextSend = now + .08;
                    SendPosition(pose);
                }
            }
            catch (Exception e) when (NetworkError(e)) { Stop("게임 서버와 주소를 확인해 주세요."); }
        }

        void ReadServer(int id, int size, double now)
        {
            if (id == WireId.Correction)
            {
                if (size != 9) throw new InvalidDataException();
                int map = reader.ReadByte();
                var point = new Vector2(reader.ReadSingle(), reader.ReadSingle());
                if (!(map > 0 && map <= VillageMap.ArcheryGym && point.x >= 0 && point.x < 100 && point.y <= 0 && point.y > -100))
                    throw new InvalidDataException();
                Correction = (map, point);
                return;
            }
            if (id == WireId.Bag)
            {
                if (size != PlayerInventory.BagReplyBytes || Bag == null) throw new InvalidDataException();
                Bag.ReadBag(reader);
                return;
            }
            if (id == WireId.Bed)
            {
                if (size != 15) throw new InvalidDataException();
                var status = (BedMode)reader.ReadByte();
                int amount = reader.ReadInt32();
                long time = reader.ReadInt64();
                var cell = new Vector2Int(reader.ReadByte(), reader.ReadByte());
                if (status > BedMode.Recover || amount < 0 || amount > VillageClock.DaySeconds * 1000 ||
                    time <= 0 || time > 10000000000000L || cell.x >= 100 || cell.y >= 100)
                    throw new InvalidDataException();
                if (status == BedMode.Recover) Recovery = Math.Min(1000050, Recovery + amount);
                else
                {
                    BedStatus = status;
                    SkippedMs = status == BedMode.Sunrise ? amount : 0;
                    BedTime = time;
                    BedExit = cell;
                }
                return;
            }
            if (id == WireId.Environment)
            {
                if (Online) ReadEnvironment(size);
                return;
            }
            if (id == WireId.Talk)
            {
                if (size != 3) throw new InvalidDataException();
                if (reader.ReadByte() == talkMap && reader.ReadByte() == talkId) TalkStatus = reader.ReadByte();
                return;
            }
            if (id == WireId.Admission)
            {
                if (size != 3 && size != 11) throw new InvalidDataException();
                int result = reader.ReadByte();
                bool guest = reader.ReadBoolean();
                int count = reader.ReadByte();
                if (result != 0)
                {
                    Stop(result switch { 1 => "초대 코드가 올바르지 않아요.", 2 => "친구 월드가 가득 찼어요.",
                        4 => "방장이 월드를 닫았어요.", 5 => "잠시 후 다시 시도해 주세요.", _ => "지금은 입장할 수 없어요." });
                    return;
                }
                // 입장 직후의 개인 월드 알림은 코드 발급이나 방문 승인이 아니다.
                if (guest) { admitted = true; return; }
                if (size == 11)
                {
                    string code = Encoding.ASCII.GetString(buffer, 3, 8);
                    if (secret != code) expiry = now + 300;
                    secret = code;
                    Hosting = true;
                    Status = "초대 코드를 친구에게 알려 주세요.";
                }
                else if (Hosting)
                {
                    secret = null;
                    Status = "새 방문을 닫았어요.";
                    if (count <= 1) Stop(Status);
                }
                return;
            }
            if (id == WireId.Combat)
            {
                if (!Online) return;
                // 7바이트 피해 알림은 공격자에게만 오고, 9바이트 권투 이펙트는 같은 방에도 전달된다.
                if (size == 9)
                {
                    ulong targetId = reader.ReadUInt64();
                    byte code = reader.ReadByte();
                    if (targetId != 0 && code < 6 * 4) BoxingHit?.Invoke(targetId, code);
                    return;
                }
                if (size != 7) return;
                int kind = reader.ReadByte(), value = reader.ReadInt32();
                var cell = new Vector2Int(reader.ReadByte(), reader.ReadByte());
                if (value > 0) CombatEvent?.Invoke(kind, value, VillageMap.Center(cell));
                return;
            }
            // 나머지는 WireId.World(세계 상태)다.
            if (size < 19 || (!Hosting && !admitted)) return;
            WorldTime = reader.ReadInt64();
            Summer = reader.ReadInt64();
            int slot = reader.ReadByte(), countPlayers = reader.ReadByte();
            if (countPlayers > Capacity || slot >= countPlayers || size < 19 + (Bag == null ? 0 : 6) + countPlayers * (PoseBytes + 17 + StatusBytes + (Bag == null ? 0 : 2)) ||
                WorldTime <= 0 || WorldTime > 10000000000000L || Summer <= 0 || Summer > 4000000) throw new InvalidDataException();
            Array.Clear(incoming, 0, incoming.Length);
            for (int i = 0; i < countPlayers; i++)
            {
                incoming[i] = ReadPose();
                Lines[i] = ReadLine();
                ReadStatus(ref incoming[i], Bag != null);
                if (!incoming[i].ValidStatus) throw new InvalidDataException();
                if (!incoming[i].Valid) throw new InvalidDataException();
            }
            if (Bag != null)
                for (int i = 0; i < 3; i++)
                {
                    int fish = reader.ReadByte(), growth = reader.ReadByte();
                    if (fish > Fishing.Species.Length || growth > 3) throw new InvalidDataException();
                    HostTank[i] = new PlayerInventory.TankFish { id = fish, growth = growth };
                }
            int countBirds = reader.ReadByte();
            if (countBirds > Monsters.Length || size != 19 + (Bag == null ? 0 : 6) + countPlayers * (PoseBytes + 17 + StatusBytes + (Bag == null ? 0 : 2)) + countBirds * 13)
                throw new InvalidDataException();
            for (int i = 0; i < countBirds; i++)
            {
                var bird = new Monster { id = reader.ReadUInt64(), cell = new Vector2Int(reader.ReadByte(), reader.ReadByte()),
                    facing = reader.ReadByte(), state = reader.ReadByte(), hp = reader.ReadByte() };
                if (bird.facing > 3 || bird.hp > ForestChicken.MaxHP || bird.cell.x >= 100 || bird.cell.y >= 100)
                    throw new InvalidDataException();
                Monsters[i] = bird;
            }
            Slot = slot;
            Array.Copy(incoming, Poses, Capacity);
            MonsterMap = Poses[slot].map;
            MonsterCount = countBirds;
            remoteGuest = admitted;
            if (remoteGuest) Status = "친구 월드를 방문 중이에요.";
            ++lastWorld;
        }
    }
}
