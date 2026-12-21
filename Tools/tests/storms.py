"""Run python -B Tools/tests/storms.py [path/to/Server.exe] with TCP port 8989 free."""
from pathlib import Path
import sys
import time

from world_visits import SERVER, OPEN, JOIN, RETURN, action, decode, enter, run, send, take

AUTO, CLEAR, RAIN, SNOW, STORM = range(5)


def check_sky(sky, expected):
    assert sky[1] > 0 and 0 <= sky.get(2, 0) <= 1000, sky
    strength = sky.get(3, 0)
    assert 0 <= strength <= 1000, sky
    if expected == STORM:
        assert sky[5] and sky[6] and strength >= 800 and not sky.get(4), sky
    else:
        assert not sky.get(5) and not sky.get(6), sky
        if expected == CLEAR:
            assert not strength and not sky.get(2) and not sky.get(4), sky
        else:
            assert expected in (RAIN, SNOW) and strength and bool(sky.get(4)) == (expected == SNOW), sky


def set_weather(host, mode, guest=None, *, day=7, hour=12, expected=None):
    send(host, 38, {1: hour * 60, 3: mode, 4: day})
    reply = take(host, 39)
    assert (reply.get(3, AUTO), reply[4]) == (mode, day), reply
    if guest:
        assert take(guest, 39) == reply, "The two players received different forecasts"
    sky = decode(reply[5])
    assert sky[1] == reply[1], reply
    check_sky(sky, mode if expected is None else expected)
    return sky


def exercise(folder, host, guest):
    # Fix both the profile seed and calendar in the test server's temporary
    # save folder so automatic forecasts are independent of today's date.
    uid = bytes(range(16))
    summer_start = 1_000_000
    offset = summer_start * 2_880_000 + 1_440_000 - time.time_ns() // 1_000_000
    (folder / f"{uid.hex()}.woodi.world").write_text(f"1 {offset} {summer_start}", encoding="ascii")
    enter(host, uid, 0)
    enter(guest, uid, 1)
    set_weather(guest, CLEAR)
    code = action(host, OPEN)[2]
    first = set_weather(host, STORM)
    strike = first[6]
    assert 1000 <= strike - first[1] <= 5000, first

    # A visitor joining this storm must inherit the scheduled flash.
    action(guest, JOIN, code)
    snap = take(guest, 4)
    arrival = decode(snap[10])
    check_sky(arrival, STORM)
    assert snap[8] == STORM and arrival[6] == strike, snap
    assert take(host, 44)[3] == 2

    # Compare actual S_Weather broadcasts as the server advances to a new strike.
    def next_strike(sky):
        check_sky(sky, STORM)
        return sky[6] != strike

    host.settimeout(12)
    update = take(host, 42, next_strike, timeout=12)
    assert strike < update[1] < update[6], update
    assert take(guest, 42, next_strike) == update

    for mode in (CLEAR, RAIN, SNOW):
        set_weather(host, mode, guest)
        set_weather(host, STORM, guest)

    # This profile gets ordinary rain on summer day 1 and a noon storm on
    # summer day 7. Rewinding within the day must not reroll its lightning.
    set_weather(host, AUTO, guest, day=7, expected=RAIN)
    noon = set_weather(host, AUTO, guest, day=13, expected=STORM)
    assert noon[1] < noon[6] <= noon[1] + 28_000, noon
    set_weather(host, AUTO, guest, day=13, hour=18, expected=CLEAR)
    replay = set_weather(host, AUTO, guest, day=13, expected=STORM)
    assert replay[6] == noon[6], (noon, replay)
    set_weather(host, AUTO, guest, day=22, expected=SNOW)
    set_weather(host, STORM, guest)

    action(guest, RETURN)
    back = take(guest, 4)
    assert back[8] == CLEAR
    check_sky(decode(back[10]), CLEAR)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else SERVER, exercise)
    print("PASS seasonal rain, repeatable storms, shared lightning, overrides and return to a clear world")
