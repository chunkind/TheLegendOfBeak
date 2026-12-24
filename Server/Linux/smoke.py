"""Unity 6판 통신 규약으로 두 임시 캐릭터의 초대와 복귀를 확인한다."""
import socket
import struct
import sys
import time


def packet(kind, data):
    return struct.pack("<HH", len(data) + 4, kind) + data


def read_exact(sock, size):
    data = bytearray()
    while len(data) < size:
        chunk = sock.recv(size - len(data))
        if not chunk:
            raise EOFError("서버 연결 종료")
        data.extend(chunk)
    return bytes(data)


def wait_for(sock, kind, match=lambda data: True):
    end = time.monotonic() + 5
    while time.monotonic() < end:
        length, received = struct.unpack("<HH", read_exact(sock, 4))
        assert length >= 4
        data = read_exact(sock, length - 4)
        if received == kind and match(data):
            return data
    raise TimeoutError(f"패킷 {kind} 대기 시간 초과")


def hello(woodi):
    pose = struct.pack("<BBff5B", 38, woodi, 4.5, -8.5, 0, 0, 0, 0, 0)
    bag = struct.pack("<58iq", 1, *([0] * 52), *([1] * 5), -1)
    return packet(60, struct.pack("<I", 6) + pose + bytes(4) + bag)


def check(sock, slot):
    data = wait_for(sock, 63, lambda p: p[16:18] == bytes([slot, 2]))
    # 15바이트 자세, 17바이트 낚시 정보, 24바이트 전투 및 문 상태
    actors = [struct.unpack_from("<BBff", data, 18 + i * 56) for i in range(2)]
    assert [a[:2] for a in actors] == [(38, 0), (38, 1)], actors
    assert actors[0][2:] != actors[1][2:], actors
    return actors


def check_collision(host, guest):
    def send_move(sock, slot, x, y, area=38):
        body = struct.pack("<BBff5BBIIBB", area, slot, x, y, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0)
        sock.sendall(packet(61, body))
        return body

    def move(sock, slot, x, y, area=38):
        body = send_move(sock, slot, x, y, area)
        offset = 18 + slot * 56
        wait_for(sock, 63, lambda p: p[offset:offset + 10] == body[:10])

    # 가로 30px, 세로 32px 경계에서는 옆으로 지나갈 수 있다.
    move(guest, 1, 5.4375, -7.5)
    move(guest, 1, 5.4375, -8.5)
    for x in (5.40625, 4.5, 3.5):
        send_move(guest, 1, x, -8.5)
        assert struct.unpack("<Bff", wait_for(guest, 71)) == (38, 5.4375, -8.5)
    wait_for(host, 63, lambda p: struct.unpack_from("<ff", p, 76) == (5.4375, -8.5))
    move(guest, 1, 6.5, -8.5)
    move(host, 0, 5.5, -8.5)
    print("충돌 경계, 겹침과 관통 차단, 이동 재개 확인")

    move(host, 0, 4.5, -8.5)
    wait_for(guest, 63, lambda p: struct.unpack_from("<ff", p, 20) == (4.5, -8.5))
    send_move(host, 0, 5.5, -8.5)
    send_move(guest, 1, 5.5, -8.5)

    def positions(data):
        return tuple(struct.unpack_from("<ff", data, 20 + 56 * i) for i in range(2))

    # 두 요청 뒤에도 한 명만 가운데 칸을 차지하고 양쪽 화면의 결과가 같아야 한다.
    middle = (5.5, -8.5)
    result = positions(wait_for(host, 63, lambda p: middle in positions(p)))
    assert result in (((4.5, -8.5), middle), (middle, (6.5, -8.5))), result
    wait_for(guest, 63, lambda p: positions(p) == result)
    assert positions(wait_for(host, 63)) == result
    print("동시 진입 시 한 명만 이동 확인")

    # 같은 출입구로 뒤따라갈 때는 먼저 도착한 캐릭터를 밀지 않는다.
    move(guest, 1, 17.5, -8.5, 37)
    send_move(host, 0, 17.5, -8.5, 37)
    area, x, y = struct.unpack("<Bff", wait_for(host, 71))
    assert area == 37 and (x, y) != (17.5, -8.5)
    print("출입구 도착 위치 분리 확인")


def main():
    address = (sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1", 8989)
    with socket.create_connection(address, 5) as guest:
        with socket.create_connection(address, 5) as host:
            wait_for(host, 2)
            wait_for(guest, 2)
            request = hello(0) + packet(43, b"\x08\x01")
            host.sendall(request[:3])
            time.sleep(0.03)
            host.sendall(request[3:])
            code = wait_for(host, 65, lambda p: len(p) == 11)[3:]
            assert code.isdigit()
            guest.sendall(hello(1) + packet(43, b"\x08\x03\x12\x08" + code))
            wait_for(guest, 65, lambda p: p == bytes([0, 1, 2]))
            actors = check(host, 0)
            assert actors == check(guest, 1)
            move = struct.pack("<BBff5BBIIBB", 38, 1, 5.5, -7.5, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0)
            guest.sendall(packet(61, move))
            wait_for(host, 63, lambda p: p[74:84] == move[:10])
            print("방문자 이동 동기화 확인")
            print("동일 월드에서 하리와 우디 확인", actors)
            check_collision(host, guest)
        wait_for(guest, 65, lambda p: p == bytes([4, 0, 1]))
        wait_for(guest, 63, lambda p: p[16:18] == bytes([0, 1]))
        print("방장 종료 후 방문자 복귀 확인")


if __name__ == "__main__":
    main()
