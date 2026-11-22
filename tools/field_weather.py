#!/usr/bin/env python3
"""Which keyword combinations make a field with rain (or snow, etc.).

Re-implements WORLD_MAN::SimGenerateCode / CheckWeather / GetWeather and fieldrand from
game/src/source/world_man.cpp (the game's own tree on this branch), reading its keyword (WORDPARAM) and event-area tables
straight from that source.

    tools/field_weather.py [--weather rain|storm|snow|any] [--csv out.csv]

Field types 4 (dungeon), 7, 8, 9, 10 rain when the weather value (bgnum) is 4 or 5 (weather
2, rain) or 6 or 7 (weather 3: rain with the extra weather-3 effect). Field types 5 and 6 use
weathers 4/5 (bgnum 0-3 / 4-5). Event areas (story areas) override the field type and weather
for their exact keywords on their server (as numbered in the event-area table).
"""
import argparse
import os
import re
import sys

SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "game", "src", "source", "world_man.cpp")


def parse_table(src, name):
    m = re.search(r"\b(?:WORDPARAM|EVENTAREA_INFO) " + name + r"\[\d+\] = \{(.*?)\n\};", src, re.S)
    rows = []
    for line in m.group(1).splitlines():
        line = line.strip().rstrip(",")
        if not line.startswith("{"):
            continue
        body = line[1:line.rindex("}")]
        body = re.sub(r"\{[^}]*\}", "", body)  # EVENTAREA_INFO.protect[8]
        fields = [f.strip() for f in re.findall(r'"[^"]*"|[^,]+', body) if f.strip()]
        vals = []
        for f in fields:
            if f.startswith('"'):
                vals.append(f[1:-1])
            else:
                vals.append(int(f, 0))
        rows.append(vals)
    return rows


class Rand:
    def __init__(self, seed):
        self.seed = seed & 0xFFFFFFFF

    def __call__(self, rng):
        self.seed = ((self.seed * 109 + 1021) & 0xFFFFFFFF) % 0xFFFFFFFE
        return self.seed % rng


def check_weather(ft, w):
    if ft in (0, 1, 2, 3, 4):
        return 0 if w > 3 else w
    if ft in (7, 8, 9, 10):
        return 0 if w > 7 else w
    if ft in (5, 6):
        if w == 8:
            return 4
        if w == 9:
            return 5
        return 0 if w > 3 else w
    return w


def get_weather(ft, bg):
    if ft in (0, 1, 2, 3):
        return 1 if bg == 3 else 0
    if ft in (4, 7, 8, 9, 10):
        return {3: 1, 4: 2, 5: 2, 6: 3, 7: 3}.get(bg, 0)
    return 4 if bg <= 3 else 5


# WORDPARAM fields: word, ID, pri, fieldType, dungeonSize, weather, ground, object, areaLevel,
# enemyOfs, itemOfs, circleOfs. 0xFF (dungeonSize: 0) = unset.
def generate(a, b, c, events, server):
    r = Rand(a[1] * 1000000 + b[1] * 1000 + c[1])
    for _ in range(4):  # fieldSeed, dungeonSeed[3]
        r(0xFFFFFFFE)
    params = [a, b, c]
    for i in range(1, 3):  # the game's insertion sort by pri
        j = i - 1
        while j >= 0 and params[j][2] > params[j + 1][2]:
            params[j], params[j + 1] = params[j + 1], params[j]
            j -= 1
    ft = r(11)
    w = check_weather(ft, r(10))
    t = list(params[0])
    for p in params[1:]:
        if p[3] != 0xFF:
            t[3] = p[3]
        if p[5] != 0xFF:
            t[5] = p[5]
    if t[3] != 0xFF:
        ft = t[3]
    if t[5] != 0xFF:
        w = t[5]
    area = 0
    for e in events:  # code, wordA, wordB, wordC, server, circle, enemy, item, model, flag, type, bgnum, dungeonNum
        if e[1] and e[4] == server and e[1] == a[0] and e[2] == b[0] and e[3] == c[0]:
            area = e[0]
            if e[10] != 0xFF:
                ft = e[10]
            if e[11] != 0xFF:
                w = e[11]
            break
    bg = check_weather(ft, w)
    return ft, bg, get_weather(ft, bg), area


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--weather", default="rain", choices=["rain", "storm", "snow", "any"])
    ap.add_argument("--csv")
    args = ap.parse_args()
    src = open(SRC).read()
    A = parse_table(src, "word_a1") + parse_table(src, "word_a2")
    B = parse_table(src, "word_b1") + parse_table(src, "word_b2")
    C = parse_table(src, "word_c1") + parse_table(src, "word_c2")
    events = parse_table(src, "eventAreaInfo")
    want = {"rain": (2, 3), "storm": (3,), "snow": (4, 5), "any": tuple(range(6))}[args.weather]
    hits = []
    servers = sorted({e[4] for e in events if e[1]})  # as the event-area table numbers them
    for server in servers:
        for a in A:
            for b in B:
                for c in C:
                    ft, bg, weather, area = generate(a, b, c, events, server)
                    if weather in want and ft != 4:
                        hits.append((server, a[0], b[0], c[0], ft, bg, weather, area))
    out = open(args.csv, "w") if args.csv else None
    if out:
        out.write("server,word1,word2,word3,fieldType,bgnum,weather,eventArea\n")
        for h in hits:
            out.write("%d,%s,%s,%s,%d,%d,%d,%d\n" % h)
    total = len(A) * len(B) * len(C)
    print(f"{len(A)} x {len(B)} x {len(C)} = {total} combinations per server; {len(hits) // 2 if hits else 0} (approx. per server) give {args.weather}")
    return hits


if __name__ == "__main__":
    hits = main()
