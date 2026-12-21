"""Run python -B Tools/tests/fishing.py [path/to/Server.exe] with TCP port 8989 free."""
import os
from pathlib import Path
import socket
import sys
import time

from world_visits import (ADDRESS, SERVER, OPEN, JOIN, RETURN, action, decode, encode, enter,
                          receive, run, send, take)

ROD = 3
PRICES = {4: 40, 5: 80, 6: 90, 7: 70, 8: 180}
RIVER, SHOP = (19, 75), (38, 62)
CAST, REEL, CANCEL = 1, 2, 3
WAIT, BITE, CAUGHT, MISSED, EARLY, NO_ROD, NO_WATER, FULL, STOPPED = range(1, 10)


def profile(path, xy, money):
    path.write_bytes(encode({1: 6, 3: bytes([0, 1, 1, 1, 1, 0]), 4: bytes(6),
                             5: money, 7: 0, 8: 0, 9: 3, 10: xy[0], 11: xy[1],
                             12: 3, 13: 50, 14: 100, 16: 0}))


def bag(packet, field):
    stacks = [decode(stack) for stack in packet.get(field, [])]
    counts = {item[1]: item[2] for item in stacks}
    assert len(counts) == len(stacks), stacks
    return counts


def journal(packet, field):
    records = [decode(raw) for raw in packet.get(field, [])]
    # count, best measured length, count imported with unknown length
    history = {r[1]: (r[2], r.get(3, 0), r.get(4, 0)) for r in records}
    assert len(history) == len(records), records
    return history


def trade(stream, item, success, balance, inventory, *, sell=False):
    send(stream, 18, {1: item, 2: sell})
    reply = take(stream, 19, repeated=(4,))
    assert (bool(reply.get(1)), reply[2], reply[3]) == (success, item, balance), reply
    assert bag(reply, 4) == inventory, reply


def check_line(event, phase, previous=None):
    assert event[3] == phase, (phase, event)
    if phase == CAUGHT:
        assert event[8] in PRICES and event[9] > 0, event
        assert event[12] == 1 + sum(event[9] > cm for cm in (16, 27, 41, 60)), event
    else:
        assert not event.get(8) and not event.get(9), event  # no species or exact size yet
    if phase in (NO_ROD, NO_WATER):
        return
    assert event[2] and 1 <= event[12] <= 5 and 2000 <= event[13] <= 5000, event
    if phase == WAIT:
        assert 0 < event[7] <= event[13], event
    if previous:
        # Same angler, cast, float, facing, ice and original approach duration.
        assert all(event.get(k) == previous.get(k) for k in (1, 2, 4, 5, 6, 11, 13)), (previous, event)
        if phase == WAIT:
            assert event[7] <= previous[7], (previous, event)
        # Only the first co-op upgrade may change a solo shadow's size.
        if not (phase == WAIT and event.get(10) and not previous.get(10)):
            assert (event.get(10), event[12]) == (previous.get(10), previous[12]), (previous, event)


def cast(stream, expected=WAIT):
    send(stream, 45, {1: CAST, 3: 3})  # face right
    reply = take(stream, 46)
    check_line(reply, expected)
    if expected == WAIT:
        assert reply[4] and reply[5] and reply[6] == 3, reply
    return reply


def move(stream, player, x, y, direction, *, stop_fishing=None):
    send(stream, 10, {1: encode({1: player, 4: direction, 10: x, 11: y, 13: 3})})
    if stop_fishing:
        check_line(take(stream, 46), STOPPED, stop_fishing)
    result = decode(take(stream, 11)[1])
    assert (result[1], result[10], result[11]) == (player, x, y), result


def observe(stream, own_id, casts, drivers=None):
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
            assert inventory == [bag(sale, 4)] == [{ROD: 1, caught[own_id][0]: 1}], inventory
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
    send(host, 38, {1: 720, 3: 1, 4: 7})  # summer, day, clear
    assert take(host, 39)[4] == 7
    cast(host, NO_ROD)
    trade(host, ROD, False, 800, {})

    # Visit the shop together, then return to the original river position.
    action(host, JOIN, action(guest, OPEN)[2])
    take(host, 4)
    trade(host, ROD, True, 500, {ROD: 1})
    trade(host, ROD, False, 500, {ROD: 1})  # still enough cash for a duplicate
    trade(guest, ROD, True, 200, {ROD: 1})
    trade(guest, 4, False, 200, {ROD: 1})  # fish are sale-only
    cast(guest, NO_WATER)
    action(host, RETURN)
    take(host, 4)
    send(host, 20, {1: 0})
    assert not take(host, 21).get(1), "Rod was consumed like a potion"

    early = cast(host)
    send(host, 45, {1: REEL, 2: early[2]})
    check_line(take(host, 46), EARLY, early)
    current = cast(host)
    assert current[2] != early[2]
    send(host, 45, {1: REEL, 2: early[2]})  # stale reel
    send(host, 45, {1: CANCEL, 2: current[2]})
    check_line(take(host, 46), STOPPED, current)
    move(host, owner, 19, 76, 1, stop_fishing=cast(host))
    move(host, owner, *RIVER, 0)
    trade(host, ROD, False, 500, {ROD: 1})

    code = action(host, OPEN)[2]
    first = cast(host)
    assert first[1] == owner and not first.get(10) and not first.get(11)
    action(guest, JOIN, code)
    arrival = take(guest, 4, repeated=(11,))
    assert not journal(arrival, 11)
    landing = decode(arrival[1])
    assert (landing[10], landing[11]) == (19, 74), landing
    snapshot = take(guest, 46)
    check_line(snapshot, WAIT, first)
    assert not snapshot.get(10)
    second = cast(guest)
    assert second[10] and second[1] == friend, second
    # Both clients see both shadows before either bite. The host receives
    # the new guest cast and a bonus refresh of its own line in either order.
    casts = {line[1]: line for line in (take(host, 46), take(host, 46))}
    check_line(casts[friend], WAIT, second)
    check_line(casts[owner], WAIT, first)
    assert casts[owner][10]
    check_line(take(guest, 46), WAIT, casts[owner])
    results = observe(host, owner, casts, {owner: host, friend: guest})
    assert observe(guest, friend, casts) == results
    item, length = results[friend]
    guest_history = {item: (1, length, 0)}
    saved = decode(guest_save.read_bytes(), repeated=(6, 17))
    assert journal(saved, 17) == guest_history
    assert (saved[10], saved[11]) == SHOP and saved[5] == 200
    assert bag(saved, 6) == {ROD: 1, item: 1}
    action(guest, RETURN)
    home = take(guest, 4, repeated=(2, 11))
    assert bag(home, 2) == {ROD: 1, item: 1}
    assert journal(home, 11) == guest_history
    proceeds = 200 + PRICES[item]
    trade(guest, item, True, proceeds, {ROD: 1}, sell=True)
    trade(guest, item, False, proceeds, {ROD: 1}, sell=True)
    saved = decode(guest_save.read_bytes(), repeated=(6, 17))
    assert journal(saved, 17) == guest_history
    assert saved[5] == proceeds and bag(saved, 6) == {ROD: 1}

    send(host, 38, {1: 720, 3: 3, 4: 23})  # winter
    assert take(host, 39)[4] == 23
    move(host, owner, 20, 75, 3)
    ice = cast(host)
    assert ice[11] and not ice.get(10)
    check_line(take(host, 46, timeout=7), BITE, ice)
    check_line(take(host, 46), MISSED, ice)
    send(host, 45, {1: REEL, 2: ice[2]})
    item, length = results[owner]
    trade(host, ROD, False, 500, {ROD: 1, item: 1})
    # Neither cancelled casts nor the expired bite may add a record.
    assert journal(decode(host_save.read_bytes(), repeated=(17,)), 17) == {item: (1, length, 0)}
    exercise_history(folder)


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
        with socket.create_connection(ADDRESS, 5) as stream:
            assert take(stream, 2)[1] == 1
            send(stream, 3, {1: uid, 2: 0})
            snap = take(stream, 4, repeated=(2, 11))
            assert not take(stream, 35).get(5), "Profile unavailable"
            assert bag(snap, 2) == {4: count, 5: 1}
            assert journal(snap, 11) == {4: (3, 0, 3), 5: (1, 0, 1)}
            if count == 3:
                trade(stream, 4, True, 540, {4: 2, 5: 1}, sell=True)
        # The server releases the exclusive profile lease asynchronously.
        deadline = time.monotonic() + 5
        while True:
            try:
                with legacy.with_suffix(".lock").open("rb"):
                    break
            except PermissionError:
                if time.monotonic() >= deadline:
                    raise
                time.sleep(.02)

    # Seed every species at its maximum to exercise the same record update
    # regardless of the randomly selected fish. The bag starts empty of fish.
    veteran = folder / f"{uid.hex()}.hari.skills"
    profile(veteran, RIVER, 500)
    maxima = {4: 40, 5: 90, 6: 80, 7: 16, 8: 55}
    expected = {species: (3, length, 1) for species, length in maxima.items()}
    with veteran.open("ab") as out:
        out.write(encode({6: encode({1: ROD, 2: 1})}))
        for species, length in maxima.items():
            out.write(encode({17: encode({1: species, 2: 3, 3: length, 4: 1})}))
    with socket.create_connection(ADDRESS, 8) as stream:
        enter(stream, uid, 1)
        send(stream, 38, {1: 720, 3: 1, 4: 7})
        assert take(stream, 39)[4] == 7
        solo = cast(stream)
        check_line(take(stream, 46, timeout=7), BITE, solo)
        send(stream, 45, {1: REEL, 2: solo[2]})
        catch = take(stream, 46)
        check_line(catch, CAUGHT, solo)
        species = catch[8]
        expected[species] = (4, maxima[species], 1)
        assert journal(take(stream, 47, repeated=(2,)), 2) == expected
        assert journal(decode(veteran.read_bytes(), repeated=(17,)), 17) == expected


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else SERVER, exercise)
    print("PASS rod shop, synchronized shadows, shared fishing, private catches, sales, guest saves, ice fishing and journal persistence")
