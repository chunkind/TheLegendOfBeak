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
        internal struct Monster
        {
            internal ulong id;
            internal Vector2Int cell;
            internal byte facing, state, hp;
        }

        internal const string AddressKey = "Beak.Friend.Server";
        internal const string ModeKey = "Beak.Friend.UseServer";
        internal string Address = "127.0.0.1:8989";
        internal bool UseServer = true;
        internal void LoadSettings()
        {
            Address = PlayerPrefs.GetString(AddressKey, Address);
            UseServer = PlayerPrefs.GetInt(ModeKey, 1) != 0;
        }
        internal bool Online => tcp != null && (Hosting || remoteGuest);
        internal readonly Monster[] Monsters = new Monster[100];
        internal int MonsterCount, MonsterMap;
        internal int Experience;
        internal bool Fighting, Dodging;
        internal Action<int, int, Vector2> CombatEvent;
        TcpClient tcp;
        Task connecting;
        NetworkStream wire;
        bool remoteGuest, admitted;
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
            tcp?.Close();
            tcp = null;
            wire = null;
            connecting = null;
            buffered = MonsterMap = MonsterCount = strikeNumber = 0;
            remoteGuest = admitted = false;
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
                Packet(43);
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

        void SendPosition(FriendPose pose)
        {
            Packet(61);
            WritePose(pose);
            writer.Write((byte)((Fighting ? 1 : 0) | (Dodging ? 2 : 0)));
            FlushPacket();
        }

        internal void Strike(FriendPose pose, Skill skill, int rank, int direction)
        {
            if (!Online) return;
            try
            {
                SendPosition(pose);
                Packet(62);
                writer.Write(++strikeNumber);
                writer.Write((byte)skill);
                writer.Write((byte)rank);
                writer.Write((byte)direction);
                FlushPacket();
            }
            catch (Exception e) when (NetworkError(e)) { Stop("서버 연결이 끊겼어요."); }
        }

        void TickServer(double now, FriendPose pose)
        {
            if (now - lastSeen > 8) { Stop("게임 서버에서 응답이 없어요."); return; }
            try
            {
                if (connecting != null)
                {
                    if (!connecting.IsCompleted) return;
                    connecting.GetAwaiter().GetResult();
                    connecting = null;
                    wire = tcp.GetStream();
                    Packet(60);
                    writer.Write(1);
                    WritePose(pose);
                    writer.Write(Experience);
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
                    if (id >= 63 && id <= 65)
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
                if (tcp != null && now >= nextSend)
                {
                    nextSend = now + .08;
                    SendPosition(pose);
                }
            }
            catch (Exception e) when (NetworkError(e)) { Stop("게임 서버와 주소를 확인해 주세요."); }
        }

        void ReadServer(int id, int size, double now)
        {
            if (id == 65)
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
            if (id == 64)
            {
                if (size != 7 || !Online) return;
                int kind = reader.ReadByte(), value = reader.ReadInt32();
                var cell = new Vector2Int(reader.ReadByte(), reader.ReadByte());
                if (value > 0) CombatEvent?.Invoke(kind, value, VillageMap.Center(cell));
                return;
            }
            if (size < 19 || (!Hosting && !admitted)) return;
            WorldTime = reader.ReadInt64();
            Summer = reader.ReadInt64();
            int slot = reader.ReadByte(), countPlayers = reader.ReadByte();
            if (countPlayers > Capacity || slot >= countPlayers || size < 19 + countPlayers * PoseBytes ||
                WorldTime <= 0 || WorldTime > 10000000000000L || Summer <= 0 || Summer > 4000000) throw new InvalidDataException();
            Array.Clear(incoming, 0, incoming.Length);
            for (int i = 0; i < countPlayers; i++)
            {
                incoming[i] = ReadPose();
                if (!incoming[i].Valid) throw new InvalidDataException();
            }
            int countBirds = reader.ReadByte();
            if (countBirds > Monsters.Length || size != 19 + countPlayers * PoseBytes + countBirds * 13)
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
