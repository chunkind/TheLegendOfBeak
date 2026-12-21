"""Windows loopback regression. Run python Tools/tests/world_visits.py [path/to/Server.exe]."""
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time

ADDRESS = ("127.0.0.1", 8989)
SERVER = Path(__file__).resolve().parents[2] / "Binaries/x64/Server.exe"
OPEN, CLOSE, JOIN, RETURN = 1, 2, 3, 4
OK, INVALID, HOST_LEFT = 0, 1, 4


def listeners():
    # Check ownership without connecting to any existing game.
    table = subprocess.check_output(["netstat.exe", "-ano", "-p", "tcp"])
    return {row[1]: int(row[-1]) for row in map(bytes.split, table.splitlines())
            if len(row) >= 5 and row[1].endswith(b":8989") and row[2] == b"0.0.0.0:0"}


# Minimal protobuf helpers for the varints and byte strings in these tests.
def number(n):
    return bytes([n]) if n < 128 else bytes([128 | (n & 127)]) + number(n >> 7)


def encode(fields):
    data = bytearray()
    for tag, value in fields.items():
        if isinstance(value, bytes):
            data.extend(number(8 * tag + 2) + number(len(value)) + value)
        else:
            data.extend(number(8 * tag) + number(value))
    return bytes(data)


def decode(data, repeated=()):
    source = iter(data)

    def read(byte):
        return (byte & 127) | (read(next(source)) << 7 if byte >= 128 else 0)

    result = {}
    for byte in source:
        tag, kind = divmod(read(byte), 8)
        assert kind in (0, 2), (tag, kind)
        value = read(next(source))
        if kind == 2:
            value = bytes(next(source) for _ in range(value))
        if tag in repeated:
            result.setdefault(tag, []).append(value)
        else:
            result[tag] = value
    return result


def send(sock, op, fields):
    body = encode(fields)
    sock.sendall(struct.pack("<HH", 4 + len(body), op) + body)


def receive(stream):
    def exact(n):
        data = bytearray()
        while len(data) < n:
            chunk = stream.recv(n - len(data))
            if not chunk:
                raise EOFError("Server disconnected during test")
            data.extend(chunk)
        return data

    size, op = struct.unpack("<HH", exact(4))
    return op, exact(size - 4)


def take(stream, expected, match=lambda fields: True, *, repeated=(), timeout=5):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        op, body = receive(stream)
        if op == expected:
            fields = decode(body, repeated)
            if match(fields):
                return fields
    raise TimeoutError(f"Missing packet {expected}")


def enter(stream, uid, hero):
    assert take(stream, 2)[1] == 1
    send(stream, 3, {1: uid, 2: hero})
    player = decode(take(stream, 4)[1])
    assert not take(stream, 35).get(5), "Profile did not open for saving"
    state = take(stream, 44)
    assert state[3] == 1 and not state.get(1) and not state.get(2), state
    return player


def action(stream, command, code=b"", result=OK):
    send(stream, 43, {1: command, 2: code})
    state = take(stream, 44, lambda f: f.get(7))
    assert state.get(4, OK) == result, (command, state)
    return state


def exercise(folder, host, guest):
    uid = os.urandom(16)
    # Woodi starts by the cliff village river. Hari starts in the rooftop room.
    woodi = {1: 6, 2: 0, 3: bytes([0, 1, 1, 1, 1, 0]), 4: bytes(6), 5: 900,
             7: 0, 8: 0, 9: 1, 10: 45, 11: 75, 12: 2, 13: 50, 14: 100, 16: 0}
    (folder / f"{uid.hex()}.woodi.skills").write_bytes(encode(woodi))
    owner = enter(host, uid, 0)
    visitor = enter(guest, uid, 1)
    send(guest, 10, {1: encode({1: visitor[1], 4: 1, 10: 4, 11: 9, 13: 38})})
    assert decode(take(guest, 11)[1])[11] == 9
    for stream, day, weather in [(host, 23, 3), (guest, 15, 1)]:
        send(stream, 38, {1: 720, 3: weather, 4: day})
        reply = take(stream, 39)
        assert (reply[4], reply[3]) == (day, weather), reply

    retired = action(host, OPEN)[2]
    code = action(host, OPEN)[2]
    assert code != retired and len(code) == 8 and code.isdigit()
    action(guest, JOIN, b"bad-code", INVALID)
    action(guest, JOIN, retired, INVALID)
    for forced in (False, True):
        state = action(guest, JOIN, code)
        assert state[1] and state[3] == 2 and not state.get(2), state
        snap = take(guest, 4)
        info = decode(snap[1])
        assert (info[13], snap[9], snap[8]) == (1, 23, 3)
        assert abs(info[10] - owner[10]) + abs(info[11] - owner[11]) == 1
        assert take(host, 44)[3] == 2
        if forced:
            host.close()
            back = take(guest, 44, lambda f: f.get(4) == HOST_LEFT)
        else:
            send(guest, 18, {1: 1})  # One HP potion costs 50.
            assert take(guest, 19)[1]
            send(guest, 32, {2: 11})
            assert take(guest, 33)[3] == take(host, 33)[3] == 11
            saved = decode((folder / f"{uid.hex()}.hari.skills").read_bytes())
            assert (saved[9], saved[10], saved[11], saved[5], saved[8]) == (38, 4, 9, 450, 11)
            assert action(host, CLOSE)[3] == 2
            back = action(guest, RETURN)
            assert take(host, 44)[3] == 1
        assert not back.get(1) and back[3] == 1
        snap = take(guest, 4)
        info = decode(snap[1])
        assert (info[13], info[10], info[11], snap[9], snap[8]) == (38, 4, 9, 15, 1)
        assert (info[12], info[16], decode(snap[2])) == (450, 11, {1: 1, 2: 1})
        action(guest, JOIN, code, INVALID)
        if not forced:
            code = action(host, OPEN)[2]


def run(exe, test):
    if not __debug__ or listeners():
        raise SystemExit("Run with assertions enabled and TCP port 8989 free.")
    with tempfile.TemporaryDirectory() as root:
        folder = Path(root) / "TheLegendOfBeak/Server"
        folder.mkdir(parents=True)
        proc = subprocess.Popen([str(exe)], cwd=exe.parent, env=dict(os.environ, LOCALAPPDATA=root),
                                creationflags=subprocess.CREATE_NO_WINDOW, stdout=subprocess.DEVNULL)
        try:
            deadline = time.monotonic() + 8
            while listeners().get(b"127.0.0.1:8989") != proc.pid:
                if proc.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError("Test server did not acquire the listener")
                time.sleep(.1)
            with socket.create_connection(ADDRESS, 5) as host, socket.create_connection(ADDRESS, 5) as guest:
                test(folder, host, guest)
        finally:
            if proc.poll() is None:
                proc.terminate()
            proc.wait(timeout=5)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else SERVER, exercise)
    print("PASS private worlds, invitations, return, host exit and saved progress")
