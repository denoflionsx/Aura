#!/usr/bin/env python3
"""Compare the game's keyword dungeon layouts (IMOQ_TEST_DUNGEONTOUR's [dungeon] lines in a game
log) with the mmo server's (mmo/world/examples/dungeon_dump.rs's output), tour by tour: the type
and floor count, each floor's way up and down and stair starts, each room's model, place and turn,
and what the rooms place (boxes, circles, the statue). Positions within 1 unit, turns within 0.01
(modulo a full turn).

Usage: python3 tools/mmo_dungeon_check.py GAME_LOG MMO_DUMP
"""
import math
import re
import sys


def tours(path):
    out, cur, key = {}, None, None
    for line in open(path, encoding="utf-8", errors="replace"):
        m = re.search(r"\[dungeon\] (.*)", line)
        if not m:
            continue
        s = m.group(1).strip()
        t = re.match(r"tour (\d+): keywords (\d+) (\d+) (\d+)", s)
        if t:
            key = (t.group(2), t.group(3), t.group(4))
            cur = out.setdefault(key, [])
            continue
        if cur is None or s.startswith("made done"):
            continue
        if s.startswith("made type"):
            f = s.split()
            cur.append(("made", f[2], f[f.index("floors") + 1]))
        elif s.startswith(("floor", "room", "gim")):
            cur.append(tuple(s.split()))
    return out


def same(a, b):
    if len(a) != len(b):
        return False
    for x, y in zip(a, b):
        if x == y:
            continue
        try:
            fx, fy = float(x), float(y)
        except ValueError:
            return False
        if "." in x and len(x.split(".")[1]) == 4:
            # a turn: pi and -pi are the same way
            d = abs(fx - fy) % (2 * math.pi)
            if min(d, 2 * math.pi - d) > 0.01:
                return False
        elif abs(fx - fy) > 1.0:
            return False
    return True


def main():
    game, mmo = tours(sys.argv[1]), tours(sys.argv[2])
    bad = 0
    for key, g in game.items():
        m = mmo.get(key)
        if m is None:
            print(f"{' '.join(key)}: not in the mmo dump")
            bad += 1
            continue
        # a floor with no way down: the game's start for it is whatever was there
        def norm(rows):
            r = []
            for x in rows:
                if x[0] == "floor" and x[4] == "15":
                    x = x[:x.index("/")]
                r.append(x)
            return r
        g, m = norm(g), norm(m)
        diffs = [(i, a, b) for i, (a, b) in enumerate(zip(g, m)) if not same(a, b)]
        if len(g) != len(m):
            diffs.append((min(len(g), len(m)), f"{len(g)} lines", f"{len(m)} lines"))
        if diffs:
            bad += 1
            print(f"{' '.join(key)}: {len(diffs)} difference(s); first:")
            for i, a, b in diffs[:4]:
                print(f"  game: {' '.join(a) if isinstance(a, tuple) else a}\n  mmo:  {' '.join(b) if isinstance(b, tuple) else b}")
        else:
            print(f"{' '.join(key)}: same ({len(g)} lines)")
    print(f"{len(game)} dungeon(s), {bad} differ")
    sys.exit(1 if bad else 0)


main()
