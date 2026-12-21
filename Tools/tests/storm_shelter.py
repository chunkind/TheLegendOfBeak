"""Run python -B Tools/tests/storm_shelter.py [path/to/Server.exe] on a free port 8989."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import sys
import time

from storms import CLEAR, RAIN, STORM, check_sky, set_weather
from world_visits import SERVER, OPEN, JOIN, action, decode, encode, enter, run, send, take

BALL = 4
NEUTI, HILL = 3, 1
# Outdoor placement IDs and their assigned houses. The arcade resident stays indoors.
HOMES = {
    NEUTI: {i: h for i, h in enumerate((15, 16, 13, 19, 0, 12, 12, 13, 18, 0, 20, 18, 19, 20, 19, 16, 17, 17, 14)) if h},
    HILL: dict(enumerate((21, 21, 22, 23, 29, 28, 25, 26, 35, 24, 26, 27, 28, 30, 35, 4), 47)),
}


def steps(stream, town):
    packet = take(stream, 24, repeated=(2,))
    assert packet[1] == town, packet
    return {s.get(1, 0): s for s in map(decode, packet[2])}


def weather(stream, mode):
    # Change only the weather, never fast-forward the commute.
    send(stream, 38, {3: mode})
    reply = take(stream, 39)
    assert reply[3] == mode, reply
    check_sky(decode(reply[5]), mode)


def profile(folder, uid, town, x, y, day, hour):
    key = uid.hex() + ".woodi"
    (folder / (key + ".skills")).write_bytes(encode({
        1: 6, 3: bytes([0, 1, 1, 1, 1, 0]), 4: bytes(6), 5: 900, 7: 0, 8: 0,
        9: town, 10: x, 11: y, 12: 2, 13: 50, 14: 100, 16: 0}))
    offset = day * 2_880_000 + hour * 120_000 - time.time_ns() // 1_000_000
    (folder / (key + ".world")).write_text(f"1 {offset} 1000000", encoding="ascii")


def check_town(folder, stream, town, x, y, after):
    # Summer at 10:00, between showers, well before evening.
    uid = bytes(range(town, town+16))
    profile(folder, uid, town, x, y, 1_000_000, 10)
    assert take(stream, 2)[1]
    send(stream, 3, {1: uid, 2: 0})
    assert decode(take(stream, 4)[1])[13] == town
    initial = steps(stream, town)
    ids = set(HOMES[town])
    assert set(initial) == ids | ({BALL} if town == NEUTI else set()), initial
    assert not any(s.get(9) for s in initial.values()), initial

    doors = {}
    portals = Path(__file__).resolve().parents[2] / "Resources/Data/Portals.txt"
    for row in portals.read_text(encoding="utf-8-sig").splitlines():
        parts = row.split()
        if parts and parts[0] == str(town) and parts[3] == "U":
            doors[int(parts[4])] = (int(parts[1]), int(parts[2])+1)

    for mode in (STORM, after):
        weather(stream, mode)
        shelter = mode == STORM
        complete, walked = set(), set()
        deadline = time.monotonic() + 80
        while complete != set(initial):
            assert time.monotonic() < deadline, (town, mode, "missing", set(initial) - complete)
            for who, step in steps(stream, town).items():
                hidden = bool(step.get(9))
                moving = bool(step.get(7))
                if who == BALL:
                    # Check a real kick on return, not just a visible stationary ball.
                    if hidden == shelter and moving != shelter:
                        complete.add(who)
                    continue
                assert who in ids and not step.get(11), step
                if moving:
                    assert not hidden and abs(step[2]-step[4]) + abs(step[3]-step[5]) == 1, step
                    walked.add(who)
                if shelter and hidden:
                    assert (step[2], step[3]) == doors[HOMES[town][who]], step
                    complete.add(who)
                if not shelter and not hidden:
                    if (step[4], step[5]) == (initial[who][2], initial[who][3]):
                        complete.add(who)
        assert walked == ids, (town, mode, "missing walks", ids - walked)
        print(f"Town {town} mode {mode} verified {len(walked)} walkers", flush=True)


def check_home(folder, host, guest):
    # The same noon storm on summer day 7 as in storms.py. Open the
    # world in the middle of it, then have a friend join the household.
    uid = bytes(range(16))
    profile(folder, uid, 19, 2, 5, 1_000_006, 12)
    assert take(host, 2)[1]
    send(host, 3, {1: uid})
    family = {3, 12, 14}

    def snapshot(stream):
        snap = take(stream, 4)
        assert decode(snap[1])[13] == 19 and decode(snap[10])[5], snap
        group = steps(stream, 19)
        assert all(not group[i].get(9) and not group[i].get(11) for i in family), group
        return [(group[i][2], group[i][3]) for i in sorted(family)]

    def changed(expected, *, hidden=False, asleep=False):
        pending = set(expected)
        deadline = time.monotonic() + 5
        while pending:
            assert time.monotonic() < deadline, pending
            for i, step in steps(host, 19).items():
                if i in family:
                    # A guest may first face forward after ending a conversation.
                    assert i in pending and bool(step.get(11)) == asleep, step
                    if bool(step.get(9)) == hidden:
                        pending.remove(i)

    original = snapshot(host)
    enter(guest, uid, 1)
    action(guest, JOIN, action(host, OPEN)[2])
    assert snapshot(guest) == original

    set_weather(host, STORM, guest, day=13, hour=23)
    changed(family, asleep=True)
    set_weather(host, CLEAR, guest, day=13, hour=23)
    set_weather(host, STORM, guest, day=13, hour=12)
    changed(family)

    # Wait for a conversation to finish even if the weather clears.
    send(host, 25, {1: 3})
    assert take(host, 26)[2]
    weather(host, CLEAR)
    changed({12, 14}, hidden=True)
    send(host, 25, {1: 3, 2: 1})
    changed({3}, hidden=True)


def exercise(folder, neuti, hill):
    # Both personal worlds run in parallel on the same isolated server.
    with ThreadPoolExecutor(max_workers=2) as pool:
        a = pool.submit(check_town, folder, neuti, NEUTI, 19, 75, RAIN)
        b = pool.submit(check_town, folder, hill, HILL, 45, 75, CLEAR)
        a.result()
        b.result()


if __name__ == "__main__":
    exe = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else SERVER
    run(exe, check_home)
    print("PASS storm at startup, visiting, sleep, waking and conversation")
    run(exe, exercise)
    print("PASS 33 outdoor residents sheltered and returned, football resumed")
