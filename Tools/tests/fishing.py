"""Run python -B Tools/tests/fishing.py [path/to/Server.exe] with TCP port 8989 free."""
from contextlib import contextmanager
import os
from pathlib import Path
import socket
import sys
import time

from storms import CLEAR, RAIN, check_sky, set_weather
from world_visits import (ADDRESS, SERVER, OPEN, JOIN, RETURN, action, decode, encode, enter,
                          receive, run, send, take)

ROD, STORM_EEL, FOOD, DOUGH, WORM, SHRIMP = 3, 9, 10, 11, 12, 13
PRICES = {4: 40, 5: 80, 6: 90, 7: 70, 8: 180, STORM_EEL: 500}
RIVER, SHOP = (19, 75), (38, 62)
CAST, REEL, CANCEL, REEL_EARLY = 1, 2, 3, 4
WAIT, BITE, CAUGHT, MISSED, EARLY, NO_ROD, NO_WATER, FULL, STOPPED = range(1, 10)
NO_BAIT, SAVE_FAILED = 10, 11


def profile(path, xy, money, version=6):
    path.write_bytes(encode({1: version, 3: bytes([0, 1, 1, 1, 1, 0]), 4: bytes(6),
                             5: money, 7: 0, 8: 0, 9: 3, 10: xy[0], 11: xy[1],
                             12: 3, 13: 50, 14: 100, 16: 0}))


def bag(packet, field):
    stacks = [decode(stack) for stack in packet.get(field, [])]
    counts = {item[1]: item[2] for item in stacks}
    assert len(counts) == len(stacks), stacks
    assert all(0 <= s.get(3, 0) <= s[2] and (not s.get(3) or s[1] in PRICES) for s in stacks), stacks
    return counts


def mature_fish(packet, field):
    stacks = (decode(stack) for stack in packet.get(field, []))
    return {s[1]: s[3] for s in stacks if s.get(3)}


def journal(packet, field):
    records = [decode(raw) for raw in packet.get(field, [])]
    # count, best measured length, count imported with unknown length
    history = {r[1]: (r[2], r.get(3, 0), r.get(4, 0)) for r in records}
    assert len(history) == len(records), records
    return history


def trade(stream, item, success, balance, inventory, *, sell=False, premium=False):
    send(stream, 18, {1: item, 2: sell})
    reply = take(stream, 19, repeated=(4,))
    assert (bool(reply.get(1)), reply[2], reply.get(3, 0)) == (success, item, balance), reply
    assert bag(reply, 4) == inventory, reply
    price = PRICES[item] * (2 if premium else 1) if success and sell else 0
    assert reply.get(5, 0) == price, reply
    return reply


def check_line(event, phase, previous=None):
    assert event[3] == phase, (phase, event)
    if phase == CAUGHT:
        # These casts all use clear skies or ordinary rain. Check the allowed
        # species for each bait without depending on a particular random roll.
        ordinary = {DOUGH: (4, 5), WORM: (4, 7 if event.get(11) else 6),
                    SHRIMP: (5, 7 if event.get(11) else 6)}
        assert event[8] in (*ordinary[event[14]], 8) and event[9] > 0, event
        assert event[12] == 1 + sum(event[9] > cm for cm in (16, 27, 41, 60)), event
    else:
        assert not event.get(8) and not event.get(9), event  # no species or exact size yet
    if phase in (NO_ROD, NO_WATER, NO_BAIT, SAVE_FAILED) and not previous:
        return
    assert event[2] and 1 <= event[12] <= 5 and 2000 <= event[13] <= 5000, event
    rise = event.get(15, 0)  # Protobuf omits a zero-duration rise.
    assert 0 <= rise <= 1000, event
    if phase == WAIT:
        assert 0 < event[7] <= event[13] + rise, event
        if not previous:
            assert event[7] == event[13] + rise, event
    if previous:
        # Late joins and co-op upgrades preserve both timers for this cast.
        assert all(event.get(k) == previous.get(k) for k in (1, 2, 4, 5, 6, 11, 13, 14, 15)), (previous, event)
        if phase == WAIT:
            assert event[7] <= previous[7], (previous, event)
        # Only the first co-op upgrade may change a solo shadow's size.
        if not (phase == WAIT and event.get(10) and not previous.get(10)):
            assert (event.get(10), event[12]) == (previous.get(10), previous[12]), (previous, event)


def cast(stream, expected=WAIT, *, bait=DOUGH, remaining=None):
    send(stream, 45, {1: CAST, 3: 3, 4: bait})  # face right
    # A valid cast spends exactly one bait before the public line appears.
    # A rejected cast must not publish an inventory update at all.
    deadline = time.monotonic() + 5
    updated = False
    while time.monotonic() < deadline:
        op, data = receive(stream)
        if op == 47:
            assert expected == WAIT and not updated
            stock = bag(decode(data, repeated=(1,)), 1)
            assert stock.get(bait, 0) == remaining, stock
            updated = True
        elif op == 46:
            reply = decode(data)
            check_line(reply, expected)
            if expected == WAIT:
                assert updated and reply[14] == bait, reply
                assert reply[4] and reply[5] and reply[6] == 3, reply
            return reply
    raise TimeoutError("Missing cast response")


def move(stream, player, x, y, direction, *, stop_fishing=None):
    send(stream, 10, {1: encode({1: player, 4: direction, 10: x, 11: y, 13: 3})})
    if stop_fishing:
        check_line(take(stream, 46), STOPPED, stop_fishing)
    result = decode(take(stream, 11)[1])
    assert (result[1], result[10], result[11]) == (player, x, y), result


def observe(stream, own_id, casts, supplies, drivers=None):
    # Reply in bite order rather than waiting for a particular angler. Either
    # can get a bite first, including while the other's 2s window is open.
    bites, caught, inventory = set(), {}, []
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        op, body = receive(stream)
        if op == 46:
            event = decode(body)
            player, cast_id, phase = event[1], event[2], event[3]
            assert phase in (BITE, CAUGHT) and event[10], event
            check_line(event, phase, casts[player])
            if phase == BITE:
                assert 0 < event[7] <= 2000 and player not in bites, event
                bites.add(player)
                if drivers:
                    send(drivers[player], 45, {1: REEL, 2: cast_id})
            else:
                assert player in bites and player not in caught, event
                caught[player] = event[8], event[9]
                if len(caught) == 2:
                    # The attempted second reel and out-of-range sale must
                    # leave one fish and one private inventory update.
                    send(stream, 45, {1: REEL, 2: casts[own_id][2]})
                    send(stream, 18, {1: caught[own_id][0], 2: True})
        elif op == 47:
            update = decode(body, repeated=(1, 2))
            item, length = caught[own_id]
            assert journal(update, 2) == {item: (1, length, 0)}, update
            inventory.append(bag(update, 1))
        elif op == 19:
            sale = decode(body, repeated=(4,))
            assert not sale.get(1), sale
            assert inventory == [bag(sale, 4)] == [{**supplies, caught[own_id][0]: 1}], inventory
            return caught
    raise TimeoutError(f"Incomplete catches for {own_id}: {caught}")


def exercise(folder, host, guest):
    host.settimeout(8)  # longer than the maximum bite delay
    uid = os.urandom(16)
    guest_save = folder / f"{uid.hex()}.hari.skills"
    host_save = folder / f"{uid.hex()}.woodi.skills"
    profile(host_save, RIVER, 800)
    profile(guest_save, SHOP, 500)
    owner = enter(host, uid, 0)[1]
    friend = enter(guest, uid, 1)[1]
    set_weather(host, CLEAR)
    cast(host, NO_ROD)
    trade(host, ROD, False, 800, {})

    # Visit the shop together, then return to the original river position.
    action(host, JOIN, action(guest, OPEN)[2])
    take(host, 4)
    trade(host, ROD, True, 500, {ROD: 1})
    trade(host, ROD, False, 500, {ROD: 1})  # still enough cash for a duplicate
    trade(guest, ROD, True, 200, {ROD: 1})
    trade(guest, 4, False, 200, {ROD: 1})  # fish are sale-only
    trade(host, DOUGH, True, 475, {ROD: 1, DOUGH: 5})
    trade(guest, WORM, True, 160, {ROD: 1, WORM: 5})
    cast(guest, NO_WATER, bait=WORM)
    trade(guest, WORM, False, 160, {ROD: 1, WORM: 5}, sell=True)
    action(host, RETURN)
    check_sky(decode(take(host, 4)[10]), CLEAR)
    send(host, 20, {1: 0})
    assert not take(host, 21).get(1), "Rod was consumed like a potion"

    for bait in (0, ROD, FOOD, WORM, SHRIMP, STORM_EEL):
        cast(host, NO_BAIT, bait=bait)
    for item in (FOOD, DOUGH, WORM, SHRIMP):
        trade(host, item, False, 475, {ROD: 1, DOUGH: 5})
    # Simulate a failed save in the temporary profile. No line or bait loss.
    blocker = host_save.with_suffix(".skills.tmp")
    blocker.mkdir()
    cast(host, SAVE_FAILED)
    blocker.rmdir()
    early = cast(host, remaining=4)
    send(host, 45, {1: REEL, 2: early[2]})
    check_line(take(host, 46), EARLY, early)
    current = cast(host, remaining=3)
    assert current[2] != early[2]
    send(host, 45, {1: REEL, 2: early[2]})  # stale reel
    send(host, 45, {1: CAST, 3: 3, 4: DOUGH})  # duplicate cast must not consume bait
    send(host, 45, {1: CANCEL, 2: current[2]})
    check_line(take(host, 46), STOPPED, current)
    move(host, owner, 19, 76, 1, stop_fishing=cast(host, remaining=2))
    move(host, owner, *RIVER, 0)
    trade(host, ROD, False, 475, {ROD: 1, DOUGH: 2})

    code = action(host, OPEN)[2]
    first = cast(host, remaining=1)
    assert first[1] == owner and not first.get(10) and not first.get(11)
    action(guest, JOIN, code)
    arrival = take(guest, 4, repeated=(11,))
    assert not journal(arrival, 11)
    landing = decode(arrival[1])
    assert (landing[10], landing[11]) == (19, 74), landing
    snapshot = take(guest, 46)
    check_line(snapshot, WAIT, first)
    assert not snapshot.get(10)
    second = cast(guest, bait=WORM, remaining=4)
    assert second[10] and second[1] == friend, second
    # Both clients see both shadows before either bite. The host receives
    # the new guest cast and a bonus refresh of its own line in either order.
    casts = {line[1]: line for line in (take(host, 46), take(host, 46))}
    check_line(casts[friend], WAIT, second)
    check_line(casts[owner], WAIT, first)
    assert casts[owner][10]
    check_line(take(guest, 46), WAIT, casts[owner])
    guest_stock = {ROD: 1, WORM: 4}
    results = observe(host, owner, casts, {ROD: 1, DOUGH: 1}, {owner: host, friend: guest})
    assert observe(guest, friend, casts, guest_stock) == results
    assert all(item != STORM_EEL for item, _ in results.values()), results
    item, length = results[friend]
    guest_history = {item: (1, length, 0)}
    saved = decode(guest_save.read_bytes(), repeated=(6, 17))
    assert journal(saved, 17) == guest_history
    assert (saved[10], saved[11]) == SHOP and saved[5] == 160 and saved[1] == 8
    assert bag(saved, 6) == {**guest_stock, item: 1}
    action(guest, RETURN)
    home = take(guest, 4, repeated=(2, 11))
    assert bag(home, 2) == {**guest_stock, item: 1}
    assert journal(home, 11) == guest_history
    proceeds = 160 + PRICES[item]
    trade(guest, item, True, proceeds, guest_stock, sell=True)
    trade(guest, item, False, proceeds, guest_stock, sell=True)
    saved = decode(guest_save.read_bytes(), repeated=(6, 17))
    assert journal(saved, 17) == guest_history
    assert saved[5] == proceeds and bag(saved, 6) == guest_stock

    send(host, 38, {1: 720, 3: 3, 4: 23})  # winter
    assert take(host, 39)[4] == 23
    move(host, owner, 20, 75, 3)
    ice = cast(host, remaining=0)
    assert ice[11] and not ice.get(10)
    check_line(take(host, 46, timeout=7), BITE, ice)
    check_line(take(host, 46), MISSED, ice)
    send(host, 45, {1: REEL, 2: ice[2]})
    item, length = results[owner]
    cast(host, NO_BAIT)
    trade(host, ROD, False, 475, {ROD: 1, item: 1})
    # Neither cancelled casts nor the expired bite may add a record.
    assert journal(decode(host_save.read_bytes(), repeated=(17,)), 17) == {item: (1, length, 0)}
    exercise_history(folder)
    exercise_eel_trade(folder)
    exercise_supplies(folder)


@contextmanager
def shop_session(uid, save):
    with socket.create_connection(ADDRESS, 5) as stream:
        assert take(stream, 2)[1] == 1
        send(stream, 3, {1: uid, 2: 0})
        snap = take(stream, 4, repeated=(2, 11))
        assert not take(stream, 35).get(5), "Profile unavailable"
        yield stream, snap
    # The server releases the exclusive profile lease asynchronously.
    deadline = time.monotonic() + 5
    while True:
        try:
            with save.with_suffix(".lock").open("rb"):
                break
        except PermissionError:
            if time.monotonic() >= deadline:
                raise
            time.sleep(.02)


def exercise_supplies(folder):
    uid = os.urandom(16)
    save = folder / f"{uid.hex()}.woodi.skills"
    profile(save, SHOP, 160)
    stock = {}
    with shop_session(uid, save) as (stream, _):
        blocker = save.with_suffix(".skills.tmp")
        blocker.mkdir()
        trade(stream, FOOD, False, 160, stock)
        blocker.rmdir()
        for item, left in [(SHRIMP, 100), (WORM, 60), (DOUGH, 35), (DOUGH, 10), (FOOD, 0)]:
            stock[item] = stock.get(item, 0) + (1 if item == FOOD else 5)
            trade(stream, item, True, left, stock)
        trade(stream, FOOD, False, 0, stock)
        for slot, item in enumerate(stock):
            trade(stream, item, False, 0, stock, sell=True)
            send(stream, 20, {1: slot})
            assert not take(stream, 21).get(1), "Supply was consumed like a potion"
    with shop_session(uid, save) as (_, snap):
        assert bag(snap, 2) == stock and not journal(snap, 11), snap


def exercise_eel_trade(folder):
    # A completed journal and a single storm eel in the bag do not require
    # the server to randomly roll a rare catch during this test.
    uid = os.urandom(16)
    save = folder / f"{uid.hex()}.woodi.skills"
    profile(save, SHOP, 700)
    records = {4: (12, 35, 0), 5: (8, 78, 0), 6: (6, 57, 0),
               7: (3, 14, 0), 8: (2, 45, 0), STORM_EEL: (1, 85, 0)}
    inventory = {ROD: 1, 4: 2, STORM_EEL: 1}
    with save.open("ab") as out:
        for item, count in inventory.items():
            out.write(encode({6: encode({1: item, 2: count})}))
        for item, (count, best, _) in records.items():
            out.write(encode({17: encode({1: item, 2: count, 3: best})}))

    with shop_session(uid, save) as (stream, snap):
        assert bag(snap, 2) == inventory and journal(snap, 11) == records
        set_weather(stream, CLEAR)
        trade(stream, STORM_EEL, False, 700, inventory)
        del inventory[STORM_EEL]
        trade(stream, STORM_EEL, True, 700 + PRICES[STORM_EEL], inventory, sell=True)
    with shop_session(uid, save) as (stream, snap):
        assert decode(snap[1])[12] == 1200
        assert bag(snap, 2) == inventory and journal(snap, 11) == records
        trade(stream, STORM_EEL, False, 1200, inventory, sell=True)


def exercise_history(folder):
    uid = os.urandom(16)
    legacy = folder / f"{uid.hex()}.woodi.skills"
    profile(legacy, SHOP, 500)
    with legacy.open("ab") as out:
        for species, count in [(4, 3), (5, 1)]:
            out.write(encode({6: encode({1: species, 2: count})}))

    # One sold fish must survive reconnect in the journal, and two left
    # in the bag must not be counted a second time.
    for count in (3, 2):
        with shop_session(uid, legacy) as (stream, snap):
            assert bag(snap, 2) == {4: count, 5: 1}
            assert journal(snap, 11) == {4: (3, 0, 3), 5: (1, 0, 1)}
            if count == 3:
                trade(stream, 4, True, 540, {4: 2, 5: 1}, sell=True)

    # Seed every non-storm species at its maximum for the same record update
    # regardless of the randomly selected fish. The bag starts empty of fish.
    veteran = folder / f"{uid.hex()}.hari.skills"
    profile(veteran, RIVER, 500, version=8)
    maxima = {4: 40, 5: 90, 6: 80, 7: 16, 8: 55}
    expected = {species: (3, length, 1) for species, length in maxima.items()}
    with veteran.open("ab") as out:
        out.write(encode({6: encode({1: ROD, 2: 1})}))
        out.write(encode({6: encode({1: SHRIMP, 2: 3})}))
        for species, length in maxima.items():
            out.write(encode({17: encode({1: species, 2: 3, 3: length, 4: 1})}))
    with socket.create_connection(ADDRESS, 8) as stream:
        enter(stream, uid, 1)
        set_weather(stream, RAIN)  # Ordinary rain is not a storm.
        # Cross the server's ready announcement with an input made during the rise.
        # It still costs just one bait and may not land a fish.
        rising = cast(stream, bait=SHRIMP, remaining=2)
        check_line(take(stream, 46, timeout=7), BITE, rising)
        send(stream, 45, {1: REEL_EARLY, 2: rising[2]})
        check_line(take(stream, 46), EARLY, rising)
        # A failed catch write cannot award a fish, increment the journal or
        # refund bait already spent on the accepted cast.
        first = cast(stream, bait=SHRIMP, remaining=1)
        check_line(take(stream, 46, timeout=7), BITE, first)
        blocker = veteran.with_suffix(".skills.tmp")
        blocker.mkdir()
        send(stream, 45, {1: REEL, 2: first[2]})
        check_line(take(stream, 46), SAVE_FAILED, first)
        blocker.rmdir()
        saved = decode(veteran.read_bytes(), repeated=(6, 17))
        assert bag(saved, 6) == {ROD: 1, SHRIMP: 1} and journal(saved, 17) == expected
        solo = cast(stream, bait=SHRIMP, remaining=0)
        check_line(take(stream, 46, timeout=7), BITE, solo)
        send(stream, 45, {1: REEL, 2: solo[2]})
        catch = take(stream, 46)
        check_line(catch, CAUGHT, solo)
        species = catch[8]
        assert species != STORM_EEL, catch
        expected[species] = (4, maxima[species], 1)
        update = take(stream, 47, repeated=(1, 2))
        assert journal(update, 2) == expected and bag(update, 1) == {ROD: 1, species: 1}
        assert journal(decode(veteran.read_bytes(), repeated=(17,)), 17) == expected


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else SERVER, exercise)
    print("PASS rod, supplies, bait consumption, synchronized shadows, float rise, early reels, shared fishing, sales, guest saves, "
          "ice fishing, journal persistence and storm eel trading")
