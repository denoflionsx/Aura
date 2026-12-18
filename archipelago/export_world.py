#!/usr/bin/env python3
"""Writes the Aura APWorld's game data (aura/data.py) from an unpacked base.

    python3 archipelago/export_world.py BASE

BASE is a Studio-unpacked base (the folder holding DATA/ and TEXT/). The event
scripts are read with the data crate's dumper (cargo run -p imoq_data --example
event), the item names from TEXT/itemtbl.json and TEXT/equiptbl.json, and the
protected areas' virus cores from TEXT/world_man.json.

Vol. 1. Locations: the items Vol. 1's events give the player, the area keywords
they give (event ops 0x5a), and the Gott Statue of each event area's dungeon. The
keywords of the Delta server's event areas are items too (the tutorial's stay put),
and so is each statue's fixed treasure (its dungeon's statue room's itemID, from
EditDungeon in game/src/source/dungeon.cpp). Each chest an event area's dungeon
places (its EditDungeon gimmicks of type 0) is a location too, its fixed item (if it
has one) an item; except Putrid Hot-blooded Scaffold's, whose remedies Vol. 1's event
22 needs there (menu.cpp ItemBoxMenu). The member addresses events give (op 0x50) are
items too, their gifts locations (the tutorial's, Orca's, stays): a step after an
event checks a member is in the party (if 0x17, 0x19) needs that member's address, as
does a step after an event checks the player holds an item (if 0x21) need the item.
Milestones are locations too: chests and Gott Statues opened anywhere (ordinary areas'
too), Data Drains, magic portals sealed and areas gated to, counted from when the save
joins the room (itemBoxCount, itemIdolCount, drainCount, circleCount, areaCount).

Ids are worked out from the game's own numbers so the game can find them without
a table, and so they stay the same when the data is exported again:
  item      category * 1000 + id + 1          (keywords: category 16, id = area code;
                                              member addresses: category 17, id = member)
  location  group * 100000 + category * 1000 + id + 1
  statue    30000000 + area code * 10 + dungeon
  chest     31000000 + area code * 1000 + dungeon * 100 + its place among the dungeon's chests
  milestone 32000000 + chests opened, 33000000 + statues opened, 34000000 + Data Drains,
            35000000 + magic portals sealed, 36000000 + areas gated to
"""

import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(HERE, "aura", "data.py")

VOLUME = 1
# Vol. 1's banks: main events 0-49 run only in Vol. 1, side events 50-99 always run.
GROUPS = range(0, 100)
ENDING = {1: 31, 2: 116, 3: 219, 4: 314}[VOLUME]

KEY_ITEMS = 15
KEYWORDS = 16           # the area keywords' item category (not the game's: the client applies them)
MEMBERS = 17            # the member addresses' item category (the same)
STATUE_BASE = 30000000
CHEST_BASE = 31000000
FIXED_CHEST_AREAS = {31}  # areas whose chests stay as they are (event 22's remedies)
# Milestones: (id base, name, the counts that are locations); the client's table matches.
MILESTONES = [
    (32000000, "Open {} Chests", [5, 10, 15, 20, 30, 40, 50]),
    (33000000, "Open {} Gott Statues", [1, 2, 3, 5, 8, 12]),
    (34000000, "Data Drain {} Times", [1, 3, 5, 10, 15, 20]),
    (35000000, "Seal {} Magic Portals", [10, 25, 50, 75, 100]),
    (36000000, "Gate to {} Areas", [5, 10, 20, 30, 40]),
]
TUTORIAL_GROUPS = range(0, 5)  # keywords given here stay where they are (the player can't act yet)
STATUE_ROOM = 14        # ROOMDATA.type of a dungeon's statue room (dungeon.cpp, symroom)
EDIT_PREFIX = {"1": 0, "2": 1, "3": 2, "4": 3, "5": 4, "6": 5, "H": 6, "A": 7, "G": 8, "B": 9,
               "R": 10, "D": 11, "U": 12, "X": 13, "T": 14, "E": 15}  # sdmng.cpp kItemEditCodeMap
FILLER_CATEGORIES = {10, 11, 14}  # recovery items, spell scrolls, Grunty items
# Filler by weight (category, id, weight): Health Drink, Healing Potion, Healing Elixir,
# Antidote, Restorative, Resurrect, Mage's Soul, Artisan's Soul, the first scroll of each
# element, Health Charm, Speed Charm.
FILLER_WEIGHTS = [(10, 0, 30), (10, 1, 14), (10, 2, 3), (10, 3, 6), (10, 4, 6), (10, 5, 8), (10, 18, 8),
                  (10, 19, 2), (11, 0, 2), (11, 6, 2), (11, 12, 2), (11, 18, 2), (11, 24, 2), (11, 30, 2),
                  (11, 54, 2), (11, 56, 4)]
ITEM_TABLES = {10: "itemTblR", 11: "itemTblD", 12: "itemTblU", 13: "itemTblX", 14: "itemTblT", 15: "itemTblE"}
# Equipment categories 0-9, in game/src/source/equiptbl.cpp's order.
EQUIP_TABLES = ["equipmentWeapon1Tbl", "equipmentWeapon2Tbl", "equipmentWeapon3Tbl",
                "equipmentWeapon4Tbl", "equipmentWeapon5Tbl", "equipmentWeapon6Tbl",
                "equipmentHeadTbl", "equipmentBodyTbl", "equipmentArmTbl", "equipmentLegTbl"]
EQUIP_CATEGORY = {i: t for i, t in enumerate(EQUIP_TABLES)}

LINE_EVENT = re.compile(r"^event (\d+) \(([^)]*)\)")
LINE_STEP = re.compile(r"^\s+step (\d+)")
LINE_TAG = re.compile(r"^\s+(header|context|do|if)\s+tag (0x[0-9a-f]+) \(([^)]*)\): ?(.*)$")


def fields(text):
    return {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)", text)}


def dump(base, group):
    r = subprocess.run(["cargo", "run", "-q", "-p", "imoq_data", "--example", "event", "--", base, str(group)],
                       cwd=os.path.join(ROOT, "mmo"), capture_output=True, text=True)
    if r.returncode != 0:
        if "no event" in r.stderr:
            return None
        sys.exit(f"event dump {group} failed:\n{r.stderr}")
    return r.stdout


def parse(text):
    ev = {"label": "", "needs": [], "steps": []}
    step = None
    for line in text.splitlines():
        if m := LINE_EVENT.match(line):
            ev["label"] = m.group(2)
        elif m := LINE_STEP.match(line):
            step = {"fields": [], "gifts": [], "keywords": [], "holds": [], "party": [], "members": [], "drain": False}
            ev["steps"].append(step)
        elif m := LINE_TAG.match(line):
            kind, tag, _, rest = m.groups()
            tag = int(tag, 16)
            f = fields(rest)
            if kind == "header" and tag == 0x1 and step is None:
                ev["needs"].append(f["grp"])
            elif step is None:
                continue
            elif kind == "context" and tag in (0x8, 0x9) and f.get("field", 0) > 0:
                step["fields"].append(f["field"])
            elif kind == "do" and tag in (0x5d, 0x5e) and f["code"] == 0 and f["num"] > 0:
                # 0x5d adds an item, 0x5e adds it with the "got item" window. A code other
                # than 0 is a gift to a party member, not the player.
                step["gifts"].append((f["category"], f["id"]))
            elif kind == "if" and tag == 0x21 and f["code"] == 0 and f["comp"] == 1 and f["num"] >= 1:
                # The player holds an item (at least num): a quest's "bring me this".
                step["holds"].append((f["category"], f["id"]))
            elif kind == "if" and tag in (0x17, 0x19) and f["code"] >= 0:
                # A member is in the party (0x19: the party is Kite and that member).
                step["party"].append(f["code"])
            elif kind == "do" and tag == 0x50:
                # A member's address (partyMemberFlag: the player can invite them).
                step["members"].append(f["code"])
            elif kind == "do" and tag == 0x7e:
                # The bracelet: Data Drain (evmng.cpp; an Archipelago room may hold it back).
                step["drain"] = True
            elif kind == "do" and tag in (0x59, 0x5a):
                # 0x59 adds an area's keyword quietly, 0x5a with the "got keyword" window.
                step["keywords"].append((f["code"], tag == 0x5a))
    return ev


def tables(base):
    text = os.path.join(base, "TEXT")
    items = json.load(open(os.path.join(text, "itemtbl.json"), encoding="utf-8"))
    equip = json.load(open(os.path.join(text, "equiptbl.json"), encoding="utf-8"))
    return lambda category: equip[EQUIP_CATEGORY[category]] if category < 10 else items[ITEM_TABLES[category]]


def item_names(base):
    table = tables(base)
    return lambda category, id: table(category)[id]["name"]


def edit_item(base, item_id):
    """A dungeon room's itemID (dungeon.cpp ItemCodeFromEditID) -> (category, id), or None."""
    if not item_id:
        return None
    prefix, num = chr(item_id >> 16), item_id & 0xFFFF
    category = EDIT_PREFIX.get(prefix)
    if category is None:
        return None
    code = f"{prefix}{num:03d}"
    for i, entry in enumerate(tables(base)(category)):
        if entry.get("code") == code:
            return (category, i)
    return None


def statue_rooms():
    """(area code, dungeon) -> its statue room's itemID, from EditDungeon in dungeon.cpp."""
    src = open(os.path.join(ROOT, "game", "src", "source", "dungeon.cpp"), encoding="utf-8").read()
    rooms = {}
    for m in re.finditer(r"ROOMDATA (\w+)_room\[\d+\] = \{(.*?)\n\};", src, re.S):
        rooms[m.group(1)] = [[int(v) for v in r.split(",")] for r in re.findall(r"\{([^{}]*)\}", m.group(2))]
    table = re.search(r"EDITDUNGEON EditDungeon\[\d+\] = \{(.*?)\n\};", src, re.S).group(1)
    out = {}
    for code, index, name in re.findall(r"\{ (\d+), (\d+), \(ROOMDATA\*\)(\w+)_room,", table):
        for r in rooms.get(name, []):
            if r[4] == STATUE_ROOM:  # (floor, index, x, y, type, ..., itemID)
                out[(int(code), int(index))] = r[18]
    return out


def chests():
    """(area code, dungeon) -> [(floor, room, fixed itemID or 0)] of its chests, in table order,
    from EditDungeon's gimmicks in dungeon.cpp (type 0 is a chest: DUNGEON::SetEventGimmick)."""
    src = open(os.path.join(ROOT, "game", "src", "source", "dungeon.cpp"), encoding="utf-8").read()
    gims = {}
    for m in re.finditer(r"GIMMICKDATA (\w+)_gim\[\d+\] = \{(.*?)\};", src, re.S):
        gims[m.group(1)] = [[int(v) for v in r.split(",")] for r in re.findall(r"\{([^{}]*)\}", m.group(2))]
    table = re.search(r"EDITDUNGEON EditDungeon\[\d+\] = \{(.*?)\n\};", src, re.S).group(1)
    out = {}
    for code, index, name in re.findall(r"\{ (\d+), (\d+), \(ROOMDATA\*\)\w+_room, \d+, \(GIMMICKDATA\*\)(\w+)_gim,", table):
        # (floor, room, x, y, type, kind, flag, direc); flag: a fixed item, prefix << 16 | number
        boxes = [(g[0], g[1], g[6]) for g in gims.get(name, []) if g[4] == 0]
        if boxes:
            out[(int(code), int(index))] = boxes
    return out


def member_names(base):
    """Member code -> its name (TEXT/chartbl.json, the volume's table)."""
    rows = json.load(open(os.path.join(base, "TEXT", "chartbl.json"), encoding="utf-8"))["charTblVol"][VOLUME - 1]
    return [r["base"]["name"] for r in rows]


def areas(base):
    """Event area code -> its row of world_man.json's eventAreaInfo."""
    rows = json.load(open(os.path.join(base, "TEXT", "world_man.json"), encoding="utf-8"))["eventAreaInfo"]
    return {a["code"]: a for a in rows if a["wordA"]}


def protected(base):
    """Event area code -> [(virus core id, count)] its gate needs."""
    areas = json.load(open(os.path.join(base, "TEXT", "world_man.json"), encoding="utf-8"))["eventAreaInfo"]
    out = {}
    for a in areas:
        p = a["protect"]
        cores = [(p[i], p[i + 1]) for i in range(0, 8, 2) if p[i + 1]]
        if cores:
            out[a["code"]] = cores
    return out


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    base = sys.argv[1]
    name = item_names(base)
    gates = protected(base)
    area = areas(base)

    def area_name(code):
        a = area[code]
        return f"{a['wordA']} {a['wordB']} {a['wordC']}"

    events = {}
    for g in GROUPS:
        text = dump(base, g)
        if text:
            events[g] = parse(text)

    def ancestors(g, seen=None):
        seen = set() if seen is None else seen
        for n in events.get(g, {"needs": []})["needs"]:
            if n not in seen:
                seen.add(n)
                ancestors(n, seen)
        return seen

    # Events after the ending can't be reached in this volume: the game moves on to the next.
    reachable = {g for g in events if ENDING not in ancestors(g) and g != ENDING}

    # Areas an event (or anything before it) enters, for the gates' virus cores.
    def entered(g):
        return {f for s in events[g]["steps"] for f in s["fields"]}

    # Keywords that move: the Delta server's (the volume's own), given with the window by an
    # event the player plays, not in the tutorial.
    shown = {code for g in reachable for st in events[g]["steps"] for code, window in st["keywords"] if window}
    tutorial = {code for g in TUTORIAL_GROUPS if g in events for st in events[g]["steps"] for code, _ in st["keywords"]}
    keywords = sorted(c for c in shown - tutorial if c in area and area[c]["server"] == 0)
    known = sorted((shown | tutorial) & {c for c in area if area[c]["server"] == 0})

    # Member addresses that move: those the volume's events give, but the tutorial's.
    member = member_names(base)
    tutorial_members = {c for g in TUTORIAL_GROUPS if g in events for st in events[g]["steps"] for c in st["members"]}
    members = sorted({c for g in reachable for st in events[g]["steps"] for c in st["members"]} - tutorial_members)

    def checked(g):  # members an event checks are in the party (a later event needs them too)
        return {c for st in events[g]["steps"] for c in st["party"]}

    locations = []
    gifted = {}
    keyword_locations = []
    member_locations = []
    for g in sorted(reachable):
        before = set()
        party = set()
        for a in ancestors(g):
            if a in events:
                before |= entered(a)
                party |= checked(a)
        seen = set()
        seen_kw = set()
        held = set()  # items the event has checked the player holds by now
        seen_m = set()
        for step in events[g]["steps"]:
            before |= set(step["fields"])
            held |= set(step["holds"])
            party |= set(step["party"])
            for code in step["members"]:
                if code in members and code not in seen_m:
                    seen_m.add(code)
                    member_locations.append({"group": g, "label": events[g]["label"], "code": code,
                                             "areas": sorted(before), "holds": sorted(held), "party": sorted(party)})
            for code, window in step["keywords"]:
                if window and code in keywords and code not in seen_kw:
                    seen_kw.add(code)
                    keyword_locations.append({"group": g, "label": events[g]["label"], "code": code,
                                              "areas": sorted(before), "holds": sorted(held), "party": sorted(party)})
            for cat, id in step["gifts"]:
                if (cat, id) in seen:
                    continue  # the same gift on another branch of the event
                seen.add((cat, id))
                gifted[(cat, id)] = gifted.get((cat, id), 0) + 1
                locations.append({"group": g, "label": events[g]["label"], "category": cat, "id": id,
                                  "areas": sorted(before), "holds": sorted(held), "party": sorted(party)})

    # Virus cores events give out are the ones that can move; the rest come from Data Drain.
    shuffled_cores = {id for (cat, id) in gifted if cat == KEY_ITEMS and name(cat, id).startswith("Virus Core")}

    def keyword_name(code):
        return f"Keyword: {area_name(code)}"

    def member_name(code):
        return f"Member Address: {member[code]}"

    def needs(areas, holds=(), party=()):
        # (a held item or a member the world moves is needed too; one it doesn't is where the game puts it)
        out = {item_name(cat, id) for cat, id in holds if (cat, id) in gifted}
        out |= {member_name(c) for c in party if c in members}
        for a in areas:
            for core, _ in gates.get(a, []):
                if core in shuffled_cores:
                    out.add(item_name(KEY_ITEMS, core))
            if a in keywords:
                out.add(keyword_name(a))
        return sorted(out)

    # The statues of the areas the volume knows: each a location, its fixed treasure an item.
    rooms = statue_rooms()
    statues = []
    for code in known:
        if not area[code]["dungeonNum"]:
            continue
        for (c, index), item_id in sorted(rooms.items()):
            if c == code:
                treasure = edit_item(base, item_id)
                statues.append({"code": code, "index": index, "treasure": treasure})
                if treasure:
                    gifted[treasure] = gifted.get(treasure, 0) + 1

    # The chests of the areas the volume knows: each a location, a fixed item an item.
    boxes = []
    for (code, index), placed in sorted(chests().items()):
        if code not in known or code in FIXED_CHEST_AREAS:
            continue
        for n, (floor, room, item_id) in enumerate(placed):
            item = edit_item(base, (item_id >> 16) << 16 | (item_id & 0xFF)) if item_id else None
            boxes.append({"code": code, "index": index, "n": n, "floor": floor, "room": room, "item": item})
            if item:
                gifted[item] = gifted.get(item, 0) + 1

    names_used = {}

    def item_name(cat, id):
        n = name(cat, id)
        other = names_used.setdefault(n, (cat, id))
        return n if other == (cat, id) else f"{n} ({EQUIP_TABLES[cat][9:-3] if cat < 10 else ITEM_TABLES[cat][7:]})"

    # Only cores a check or the ending needs are progression: a core events give before
    # its own area (Virus Core T) moves the player on to nothing.
    goal_areas = set()
    goal_party = set()
    for a in ancestors(ENDING) | {ENDING}:
        if a in events:
            goal_areas |= entered(a)
            goal_party |= checked(a)
    goal_needs = needs(goal_areas, (), goal_party)
    needed = set(goal_needs)
    for loc in locations + keyword_locations + member_locations:
        needed |= set(needs(loc["areas"], loc["holds"], loc["party"]))
    for st in statues + boxes:
        needed |= set(needs([st["code"]]))
    shuffled_cores = {id for id in shuffled_cores if item_name(KEY_ITEMS, id) in needed}

    items = {}
    for (cat, id), count in sorted(gifted.items()):
        n = item_name(cat, id)
        if cat == KEY_ITEMS and id in shuffled_cores or cat != KEY_ITEMS and n in needed:
            kind = "progression"  # (a core a gate needs, or an item a quest checks for)
        elif cat in FILLER_CATEGORIES:
            kind = "filler"
        else:
            kind = "useful"
        items[n] = {"id": cat * 1000 + id + 1, "category": cat, "item": id, "count": count, "kind": kind}
    for code in members:
        n = member_name(code)
        items[n] = {"id": MEMBERS * 1000 + code + 1, "category": MEMBERS, "item": code, "count": 1,
                    "kind": "progression" if n in needed else "useful"}
    for code in keywords:
        items[keyword_name(code)] = {"id": KEYWORDS * 1000 + code + 1, "category": KEYWORDS, "item": code,
                                     "count": 1, "kind": "progression"}

    loc_out = {}
    for loc in locations:
        n = f"{loc['label']} ({loc['group']}): {item_name(loc['category'], loc['id'])}"
        loc_out[n] = {"id": loc["group"] * 100000 + loc["category"] * 1000 + loc["id"] + 1,
                      "group": loc["group"], "needs": needs(loc["areas"], loc["holds"], loc["party"])}
    for loc in keyword_locations:
        n = f"{loc['label']} ({loc['group']}): {keyword_name(loc['code'])}"
        loc_out[n] = {"id": loc["group"] * 100000 + KEYWORDS * 1000 + loc["code"] + 1,
                      "group": loc["group"], "needs": needs(loc["areas"], loc["holds"], loc["party"])}
    for loc in member_locations:
        n = f"{loc['label']} ({loc['group']}): {member_name(loc['code'])}"
        loc_out[n] = {"id": loc["group"] * 100000 + MEMBERS * 1000 + loc["code"] + 1,
                      "group": loc["group"], "needs": needs(loc["areas"], loc["holds"], loc["party"])}
    for st in statues:
        n = f"Gott Statue: {area_name(st['code'])}" + (f" (dungeon {st['index'] + 1})" if st["index"] else "")
        loc_out[n] = {"id": STATUE_BASE + st["code"] * 10 + st["index"], "group": -1, "needs": needs([st["code"]])}

    for b in boxes:
        n = f"Chest {b['n'] + 1}: {area_name(b['code'])}" + (f" (dungeon {b['index'] + 1})" if b["index"] else "")
        loc_out[n] = {"id": CHEST_BASE + b["code"] * 1000 + b["index"] * 100 + b["n"], "group": -1,
                      "needs": needs([b["code"]])}

    # (no needs: ordinary areas are open from the Chaos Gate)
    milestones = 0
    for base_id, label, counts in MILESTONES:
        for n in counts:
            text = label.format(n)
            if n == 1:  # ("Open 1 Gott Statue", "Data Drain 1 Time")
                text = text.replace("Statues", "Statue").replace("Times", "Time")
            loc_out[text] = {"id": base_id + n, "group": -1, "needs": []}
            milestones += 1

    filler = name(10, 0)
    # Filler drawn by weight: (category, id, weight), from the shops' common stock.
    fillers = {}
    for cat, id, weight in FILLER_WEIGHTS:
        fillers[item_name(cat, id)] = (cat * 1000 + id + 1, weight)

    # The events after the bracelet's: with Data Drain shuffled, they need it (their bosses
    # are data bugs).
    drain_event = next(g for g, ev in sorted(events.items()) if any(s["drain"] for s in ev["steps"]))
    drain_groups = sorted(g for g in events if drain_event in ancestors(g))

    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("# Generated by archipelago/export_world.py: don't edit by hand.\n\n")
        f.write(f"VOLUME = {VOLUME}\nENDING_GROUP = {ENDING}\n")
        f.write(f"FILLER = {filler!r}\n")
        f.write(f"FILLER_ID = {10 * 1000 + 0 + 1}\n")
        f.write(f"GOAL_NEEDS = {goal_needs!r}\n")
        f.write(f"# the area codes whose keywords are items (the client holds the game's own back)\n")
        f.write(f"KEYWORD_CODES = {keywords!r}\n")
        f.write(f"# the members whose addresses are items\n")
        f.write(f"MEMBER_CODES = {members!r}\n")
        f.write(f"# the event that gives Data Drain, and the events after it\n")
        f.write(f"DRAIN_EVENT = {drain_event}\nDRAIN_GROUPS = {drain_groups!r}\n")
        f.write("# filler: name: (id, weight)\nFILLERS = {\n")
        for n, v in fillers.items():
            f.write(f"    {n!r}: {v!r},\n")
        f.write("}\n\n")
        f.write("# name: id, (category, id) in the save, how many the pool holds, classification\n")
        f.write("ITEMS = {\n")
        for n, v in items.items():
            f.write(f"    {n!r}: ({v['id']}, ({v['category']}, {v['item']}), {v['count']}, {v['kind']!r}),\n")
        f.write("}\n\n# name: id, event group, items it needs\nLOCATIONS = {\n")
        for n, v in loc_out.items():
            f.write(f"    {n!r}: ({v['id']}, {v['group']}, {v['needs']!r}),\n")
        f.write("}\n")
    print(f"{len(items)} items ({sum(v['count'] for v in items.values())} in the pool), "
          f"{len(loc_out)} locations ({len(keyword_locations)} keywords, {len(member_locations)} members, {len(statues)} statues, {len(boxes)} chests, {milestones} milestones) "
          f"-> {os.path.relpath(OUT, ROOT)}")


if __name__ == "__main__":
    main()
