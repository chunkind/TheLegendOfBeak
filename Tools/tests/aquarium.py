"""Run python -B Tools/tests/aquarium.py [path/to/Server.exe] with TCP port 8989 free."""
import os
from pathlib import Path
import socket
import sys
import time

from fishing import FOOD, ROD, SHOP, STORM_EEL, bag, journal, mature_fish, profile, shop_session, trade
from storms import CLEAR, set_weather
from world_visits import (ADDRESS, HOST_LEFT, JOIN, OPEN, RETURN, SERVER, action, decode, encode,
                          receive, run, send, take)

ADD, TAKE, FEED = 1, 2, 3
SNAPSHOT, ADDED, TAKEN, FED, ALREADY_FED, INVALID, SAVE_FAILED, NO_FOOD = range(8)
HOME, DAY_MS = 38, 2_880_000
CRUCIAN, CARP = 4, 5


def seed(path, stock, history):
    # A real v6 character has no aquarium field. Start at noon to keep the
    # actual day stable through a reconnect, before advancing the debug clock.
    data = encode({1: 6, 3: bytes([0, 1, 1, 1, 1, 0]), 4: bytes(6), 5: 500,
                   7: 0, 8: 0, 9: HOME, 10: 6, 11: 9, 12: 1, 13: 50, 14: 100, 16: 0})
    for item, count in stock.items():
        data += encode({6: encode({1: item, 2: count})})
    for item, (count, best, _) in history.items():
        data += encode({17: encode({1: item, 2: count, 3: best})})
    path.write_bytes(data)
    offset = 1_000_000 * DAY_MS + DAY_MS // 2 - time.time_ns() // 1_000_000
    path.with_suffix(".world").write_text(f"1 {offset} 1000000", encoding="ascii")


def contents(raw):
    state = decode(raw, repeated=(1,))
    fish = [decode(entry) for entry in state.get(1, [])]
    slots = {f.get(1, 0): (f[2], f.get(3, 0)) for f in fish}
    assert len(slots) == len(fish), fish
    return slots, state.get(2)


def expect(stream, result, slots, fed=None, *, visiting=False):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        op, body = receive(stream)
        # In particular a guest must never receive the host's inventory update.
        assert op != 47, "Unexpected private inventory update"
        if op == 49:
            reply = decode(body)
            assert reply.get(3, 0) == result and bool(reply.get(2)) == visiting, reply
            state = contents(reply[1])
            assert state == (slots, fed), (state, slots, fed)
            return
    raise TimeoutError("Missing aquarium state")


def login(stream, uid, hero, stock, history, slots, fed=None):
    assert take(stream, 2)[1]
    send(stream, 3, {1: uid, 2: hero})
    snap = take(stream, 4, repeated=(2, 11))
    info = decode(snap[1])
    assert (info[13], info[10], info[11]) == (HOME, 6, 9), info
    assert bag(snap, 2) == stock and journal(snap, 11) == history, snap
    expect(stream, SNAPSHOT, slots, fed)
    assert not take(stream, 35).get(5), "Profile did not open for saving"
    return info[1]


def stock_update(stream, stock, history, mature=None):
    packet = take(stream, 47, repeated=(1, 2))
    assert bag(packet, 1) == stock and journal(packet, 2) == history, packet
    assert mature_fish(packet, 1) == (mature or {}), packet


def request(stream, command, slot=0, item=0):
    send(stream, 48, {1: command, 2: slot, 3: item})


def exercise(folder, host, guest):
    uid = os.urandom(16)
    save = folder / f"{uid.hex()}.woodi.skills"
    history = {CRUCIAN: (3, 33, 0), STORM_EEL: (1, 59, 0)}
    stock = {ROD: 1, CRUCIAN: 3, STORM_EEL: 1}
    seed(save, stock, history)
    owner = login(host, uid, 0, stock, history, {})

    def step(y, expected):
        send(host, 10, {1: encode({1: owner, 4: 0 if y == 8 else 1, 10: 6, 11: y, 13: HOME})})
        moved = decode(take(host, 11)[1])
        assert (moved[10], moved[11]) == (6, expected), moved

    step(10, 9)  # The furniture blocks movement.
    step(8, 8)
    request(host, ADD, 0, STORM_EEL)
    expect(host, INVALID, {})
    step(9, 9)
    for bad in [(ADD, 0, ROD), (ADD, 0, CARP), (ADD, 3, CRUCIAN), (TAKE, 0, CRUCIAN), (FEED,)]:
        request(host, *bad)
        expect(host, INVALID, {})

    slots = {0: (STORM_EEL, 0)}
    request(host, ADD, 0, STORM_EEL)
    del stock[STORM_EEL]
    expect(host, ADDED, slots)
    stock_update(host, stock, history)
    for bad in [(ADD, 0, CRUCIAN), (ADD, 1, STORM_EEL), (TAKE, 0, CRUCIAN)]:
        request(host, *bad)
        expect(host, INVALID, slots)

    # A valid v7 tank cannot be fed for free. Buy four servings at a friend's
    # shop and make sure the original tank is restored on return.
    assert decode(save.read_bytes())[1] == 7
    request(host, FEED)
    expect(host, NO_FOOD, slots)
    shop_id = os.urandom(16)
    store = folder / f"{shop_id.hex()}.woodi.skills"
    profile(store, SHOP, 500)
    with shop_session(shop_id, store) as (merchant, _):
        action(host, JOIN, action(merchant, OPEN)[2])
        take(host, 4)
        for servings in range(1, 5):
            stock[FOOD] = servings
            trade(host, FOOD, True, 500 - servings * 10, stock)
        action(host, RETURN)
        back = take(host, 4, repeated=(2, 11))
        assert bag(back, 2) == stock and journal(back, 11) == history
        expect(host, SNAPSHOT, slots)
    request(host, ADD, 1, FOOD)
    expect(host, INVALID, slots)

    # The other hero has a different tank and bag on the same profile.
    friend_history = {CARP: (2, 71, 0)}
    seed(folder / f"{uid.hex()}.hari.skills", {CARP: 2}, friend_history)
    login(guest, uid, 1, {CARP: 2}, friend_history, {})
    request(guest, ADD, 2, CARP)
    expect(guest, ADDED, {2: (CARP, 0)})
    stock_update(guest, {CARP: 1}, friend_history)
    action(guest, JOIN, action(host, OPEN)[2])
    arrival = take(guest, 4, repeated=(2, 11))
    assert bag(arrival, 2) == {CARP: 1} and journal(arrival, 11) == friend_history
    expect(guest, SNAPSHOT, slots, visiting=True)
    for bad in [(TAKE, 0, STORM_EEL), (ADD, 1, CARP), (FEED,)]:
        request(guest, *bad)
        expect(guest, INVALID, slots, visiting=True)

    for slot in (1, 2):
        request(host, ADD, slot, CRUCIAN)
        slots[slot] = (CRUCIAN, 0)
        stock[CRUCIAN] -= 1
        expect(host, ADDED, slots)
        stock_update(host, stock, history)
        expect(guest, ADDED, slots, visiting=True)

    day = set_weather(host, CLEAR, guest, day=7)[1] // DAY_MS
    blocker = save.with_suffix(".skills.tmp")
    previous = save.read_bytes()
    blocker.mkdir()
    request(host, FEED)
    expect(host, SAVE_FAILED, slots)
    assert save.read_bytes() == previous
    blocker.rmdir()
    request(host, FEED)
    slots = {i: (item, 1) for i, (item, _) in slots.items()}
    expect(host, FED, slots, day)
    stock[FOOD] -= 1
    stock_update(host, stock, history)
    expect(guest, FED, slots, day, visiting=True)
    saved = decode(save.read_bytes(), repeated=(6, 17))
    assert saved[1] == 8 and contents(saved[18]) == (slots, day), saved
    assert bag(saved, 6) == stock and journal(saved, 17) == history, saved

    host.close()
    take(guest, 44, lambda f: f.get(4) == HOST_LEFT)
    home = take(guest, 4, repeated=(2, 11))
    assert bag(home, 2) == {CARP: 1} and journal(home, 11) == friend_history
    expect(guest, SNAPSHOT, {2: (CARP, 0)})

    with socket.create_connection(ADDRESS, 5) as player:
        login(player, uid, 0, stock, history, slots, day)
        request(player, FEED)
        expect(player, ALREADY_FED, slots, day)
        for date, growth in ((8, 2), (9, 3), (10, 3)):
            day = set_weather(player, CLEAR, day=date)[1] // DAY_MS
            request(player, FEED)
            slots = {i: (item, growth) for i, (item, _) in slots.items()}
            expect(player, FED, slots, day)
            stock[FOOD] -= 1
            if not stock[FOOD]:
                del stock[FOOD]
            stock_update(player, stock, history)

        request(player, TAKE, 0, STORM_EEL)
        del slots[0]
        stock[STORM_EEL] = 1
        expect(player, TAKEN, slots, day)
        stock_update(player, stock, history, {STORM_EEL: 1})
        request(player, TAKE, 0, STORM_EEL)
        expect(player, INVALID, slots, day)
        request(player, ADD, 0, STORM_EEL)
        del stock[STORM_EEL]
        slots[0] = (STORM_EEL, 3)  # A mature fish retains its value when returned.
        expect(player, ADDED, slots, day)
        stock_update(player, stock, history)
        request(player, FEED)
        expect(player, ALREADY_FED, slots, day)

        # Block the temporary write inside this disposable test profile.
        previous = save.read_bytes()
        blocker.mkdir()
        request(player, TAKE, 0, STORM_EEL)
        expect(player, SAVE_FAILED, slots, day)
        assert save.read_bytes() == previous
        # A retry must recover exactly one fish, without a duplicate in the bag.
        blocker.rmdir()
        request(player, TAKE, 0, STORM_EEL)
        del slots[0]
        stock[STORM_EEL] = 1
        expect(player, TAKEN, slots, day)
        mature = {STORM_EEL: 1}
        stock_update(player, stock, history, mature)

        # One young and one mature fish share a stack. Insertion takes the
        # young one first, leaving the grown one available for sale.
        request(player, TAKE, 1, CRUCIAN)
        del slots[1]
        stock[CRUCIAN] += 1
        mature[CRUCIAN] = 1
        expect(player, TAKEN, slots, day)
        stock_update(player, stock, history, mature)
        request(player, ADD, 1, CRUCIAN)
        stock[CRUCIAN] -= 1
        slots[1] = (CRUCIAN, 0)
        expect(player, ADDED, slots, day)
        stock_update(player, stock, history, mature)
        request(player, TAKE, 1, CRUCIAN)
        stock[CRUCIAN] += 1
        del slots[1]
        expect(player, TAKEN, slots, day)
        stock_update(player, stock, history, mature)
        saved = decode(save.read_bytes(), repeated=(6, 17))
        assert saved[1] == 8 and mature_fish(saved, 6) == mature, saved
        assert contents(saved[18]) == (slots, day) and journal(saved, 17) == history

    # Sell the actual fish we raised after reconnecting. A mixed stack pays
    # the premium exactly once, even when the first transaction fails.
    with shop_session(shop_id, store) as (merchant, _), shop_session(uid, save) as (player, snap):
        assert mature_fish(snap, 2) == mature and bag(snap, 2) == stock
        action(player, JOIN, action(merchant, OPEN)[2])
        take(player, 4)
        blocker.mkdir()
        failed = trade(player, CRUCIAN, False, 460, stock, sell=True)
        assert mature_fish(failed, 4) == mature
        blocker.rmdir()
        stock[CRUCIAN] -= 1
        sale = trade(player, CRUCIAN, True, 540, stock, sell=True, premium=True)
        assert mature_fish(sale, 4) == {STORM_EEL: 1}
        del stock[CRUCIAN]
        trade(player, CRUCIAN, True, 580, stock, sell=True)
        del stock[STORM_EEL]
        trade(player, STORM_EEL, True, 1580, stock, sell=True, premium=True)
        trade(player, STORM_EEL, False, 1580, stock, sell=True)
        action(player, RETURN)
        take(player, 4)
        expect(player, SNAPSHOT, slots, day)
    with shop_session(uid, save) as (_, snap):
        assert decode(snap[1])[12] == 1580 and bag(snap, 2) == stock
        assert not mature_fish(snap, 2) and journal(snap, 11) == history


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else SERVER, exercise)
    print("PASS rooftop aquarium, ownership, paid feed, growth, premium sales, saves and rollback")
