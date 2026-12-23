#!/usr/bin/env python3
"""Writes the Aura APWorld's game data (aura/data.py) from an unpacked base.

    python3 archipelago/export_world.py BASE

BASE is a Studio-unpacked base (the folder holding DATA/ and TEXT/). The event
scripts are read with the data crate's dumper (cargo run -p imoq_data --example
event), the item names from TEXT/itemtbl.json and TEXT/equiptbl.json, and the
protected areas' virus cores from TEXT/world_man.json.

All four volumes, in the sets a player picks from (SETS: one volume, or several in a row).
Locations: the items the volumes' events give the player, the area keywords
they give (event ops 0x5a), and the Gott Statue of each event area's dungeon. The
keywords of Vol. 1's Delta server event areas and of the later volumes' are items too (the tutorial's stay put),
and so is each statue's fixed treasure (its dungeon's statue room's itemID, from
EditDungeon in game/src/source/dungeon.cpp). Each chest an event area's dungeon
places (its EditDungeon gimmicks of type 0) is a location too, its fixed item (if it
has one) an item; except Putrid Hot-blooded Scaffold's, whose remedies Vol. 1's event
22 needs there (menu.cpp ItemBoxMenu). The member addresses events give (op 0x50) are
items too, their gifts locations (the tutorial's, Orca's, stays): a step after an
event checks a member is in the party (if 0x17, 0x19) needs that member's address (as do an
area's statue and chests, when its gate refuses Kite without the member), as
does a step after an event checks the player holds an item (if 0x21) need the item.
Milestones are locations too: chests and Gott Statues opened anywhere (ordinary areas'
too), Data Drains, magic portals sealed and areas gated to, counted from when the save
joins the room (itemBoxCount, itemIdolCount, drainCount, circleCount, areaCount).

Some things stay where the game puts them, or a quest could stop for good (see "stays"):
what an event gives, checks for and takes back itself (Vol. 2's Spark Sword, Rachel's
trades), and the statues whose treasure a quest wants (FIXED_STATUE_AREAS). Events a player may
never get to play hold nothing (SKIPPED).

An area can only be reached once an event has opened its server (OPENERS), and a gate uses
up the virus cores it takes: an area needs as many of a core as events have given by then.

Ids are worked out from the game's own numbers so the game can find them without
a table, and so they stay the same when the data is exported again:
  item      category * 1000 + id + 1          (keywords: category 16, id = area code;
                                              member addresses: category 17, id = member)
  location  group * 100000 + category * 1000 + id + 1, + 10000000 for Vol. 4's (groups 300 and
            up: past the ids below)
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

# The sets of volumes a player can pick (the world's Volumes option), the volumes in each.
SETS = {"vol_1": (1,), "vol_1_and_2": (1, 2), "vol_2": (2,), "vol_1_to_3": (1, 2, 3), "vol_2_and_3": (2, 3), "vol_3": (3,),
        "vol_1_to_4": (1, 2, 3, 4), "vol_2_to_4": (2, 3, 4), "vol_3_and_4": (3, 4), "vol_4": (4,)}
# A volume's events: main 100 * (volume - 1) + 0-49, run only in it, and side events 50-99, which
# run in it and later ones.
ENDING = {1: 31, 2: 116, 3: 219, 4: 314}
# The servers whose keywords (and statues and chests) each volume's events add to the world.
SERVERS = {1: (0,), 2: (1, 2), 3: (2, 3), 4: (0, 3, 4)}
# (volume, server) -> the event that has opened the server for the volume (op 0x7d; Vol. 2's
# Theta areas wait for its first event). Vol. 4's one Delta area (Reincarnated Purgatorial Altar)
# takes the Virus Cores W to Z, which only event 311's four Data Bugs drop.
OPENERS = {(2, 1): 101, (2, 2): 103, (3, 2): 103, (3, 3): 203, (4, 0): 311, (4, 3): 203, (4, 4): 301}
# Prerequisites a script checks in another way than "event complete": Moonstone's quest opens once
# he was seen in three others (header 0xa: status 3 is 3). SIGN-7's dungeon and the last meetings
# of the SEARCH chain are on the Sigma server, which event 203 opens.
EXTRA_NEEDS = {162: (155, 157, 159), 265: (203,), 267: (203,)}
# Events that hold no location, and whose area holds none: RYOKO-3 waits for the highest friendship
# with two members (header 0x22), and gives one of two items, by the way taken through its dungeon.
SKIPPED = {359}
VOL4_IDS = 10000000     # added to the locations of the groups from 300 on

KEY_ITEMS = 15
KEYWORDS = 16           # the area keywords' item category (not the game's: the client applies them)
MEMBERS = 17            # the member addresses' item category (the same)
STATUE_BASE = 30000000
CHEST_BASE = 31000000
FIXED_CHEST_AREAS = {31}  # areas whose chests stay as they are (event 22's remedies)
# Areas whose statue stays as it is: a quest wants its treasure (157's Love Archery, which its
# trades start from; 160's Demonic Sword; 260's Tonosama Sword; 261's Moon Knife; 355's Marine
# Spear).
FIXED_STATUE_AREAS = {60, 63, 88, 89, 114}
# Milestones: (id base, name, the counts that are locations); the client's table matches.
MILESTONES = [
    (32000000, "Open {} Chests", [5, 10, 15, 20, 30, 40, 50]),
    (33000000, "Open {} Gott Statues", [1, 2, 3, 5, 8, 12]),
    (34000000, "Data Drain {} Times", [1, 3, 5, 10, 15, 20]),
    (35000000, "Seal {} Magic Portals", [10, 25, 50, 75, 100]),
    (36000000, "Gate to {} Areas", [5, 10, 20, 30, 40]),
]
DRAIN_MILESTONES = 34000000
TUTORIAL_GROUPS = range(0, 5)  # keywords given here stay where they are (the player can't act yet)
STATUE_ROOM = 14        # ROOMDATA.type of a dungeon's statue room (dungeon.cpp, symroom)
EDIT_PREFIX = {"1": 0, "2": 1, "3": 2, "4": 3, "5": 4, "6": 5, "H": 6, "A": 7, "G": 8, "B": 9,
               "R": 10, "D": 11, "U": 12, "X": 13, "T": 14, "E": 15}  # sdmng.cpp kItemEditCodeMap
FILLER_CATEGORIES = {10, 11, 14}  # recovery items, spell scrolls, Grunty items
FOODS = range(26, 42)  # the Grunty foods among the key items: filler too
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
            step = {"fields": [], "gifts": [], "keywords": [], "holds": [], "party": [], "absent": [], "members": [],
                    "takes": [], "checks": [], "drain": False, "at": None}
            ev["steps"].append(step)
        elif m := LINE_TAG.match(line):
            kind, tag, _, rest = m.groups()
            tag = int(tag, 16)
            f = fields(rest)
            if kind == "header" and tag == 0x1 and step is None:
                ev["needs"].append(f["grp"])
            elif kind == "header" and tag == 0x27 and step is None and f["comp"] == 1 and f["num"] > 1:
                ev["needs"].append(100 * (f["num"] - 1))  # (from volume num on: after its start)
            elif step is None:
                continue
            elif kind == "context" and tag in (0x8, 0x9) and f.get("field", 0) > 0:
                step["fields"].append(f["field"])
            elif kind == "do" and tag in (0x5d, 0x5e) and f["code"] == 0 and f["num"] > 0:
                # 0x5d adds an item, 0x5e adds it with the "got item" window. A code other
                # than 0 is a gift to a party member, not the player.
                step["gifts"].append((f["category"], f["id"]))
            elif kind == "do" and tag == 0x5f and f["code"] == 0:
                step["takes"].append((f["category"], f["id"]))
            elif kind == "if" and tag == 0x21 and f["code"] == 0:
                step["checks"].append((f["category"], f["id"]))
                if f["comp"] == 1 and f["num"] >= 1:
                    # The player holds an item (at least num): a quest's "bring me this".
                    step["holds"].append((f["category"], f["id"]))
            elif kind == "if" and tag == 0x18:
                step["absent"].append(f["code"])
            elif kind == "if" and tag == 0xc:
                # The Chaos Gate's words are this area's (with 0x18: refused without the member).
                step["at"] = f["code"]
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
    """Member code -> its name (TEXT/chartbl.json; the same in every volume)."""
    rows = json.load(open(os.path.join(base, "TEXT", "chartbl.json"), encoding="utf-8"))["charTblVol"][0]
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


def volume_of(group):
    return group // 100 + 1


def event_location(group, category, id):
    return group * 100000 + category * 1000 + id + 1 + (VOL4_IDS if volume_of(group) >= 4 else 0)


def build(base, volumes, every, names_used):
    """One set's pool and locations. every: all the volumes' events; names_used: item name ->
    (category, id), shared by the sets so an item has one name."""
    name = item_names(base)
    gates = protected(base)
    area = areas(base)
    ending = ENDING[volumes[-1]]

    def area_name(code):
        a = area[code]
        return f"{a['wordA']} {a['wordB']} {a['wordC']}"

    events = {g: ev for g, ev in every.items() if volume_of(g) in volumes}

    def ancestors(g, seen=None):
        seen = set() if seen is None else seen
        for n in events.get(g, {"needs": []})["needs"]:
            if n not in seen:
                seen.add(n)
                ancestors(n, seen)
        return seen

    # Events after the last volume's ending can't be reached: it is the goal. Nor can those that
    # wait for the event before it: the ending plays as that one is over.
    last = {ending} | set(events[ending]["needs"])
    reachable = {g for g in events if g != ending and g not in SKIPPED and not last & ancestors(g)}

    # Areas an event (or anything before it) enters, for the gates' virus cores.
    def entered(g):
        return {f for s in events[g]["steps"] for f in s["fields"]}

    # Keywords that move: those of the volume's servers, given with the window by an event the
    # player plays, not in the tutorial. opener: a Vol. 2 area -> the event its server waits for.
    shown = set()
    opener = {}
    for g in sorted(reachable):
        v = volume_of(g)
        for code in (c for st in events[g]["steps"] for c, window in st["keywords"] if window and c in area):
            if area[code]["server"] in SERVERS[v]:
                shown.add(code)
                opener.setdefault(code, OPENERS.get((v, area[code]["server"])))
    tutorial = {code for g in TUTORIAL_GROUPS if g in events for st in events[g]["steps"] for code, _ in st["keywords"]}
    keywords = sorted(shown - tutorial)
    known = sorted(shown | {c for c in tutorial if c in area and area[c]["server"] == 0})

    # Member addresses that move: those the volume's events give, but the tutorial's.
    member = member_names(base)
    tutorial_members = {c for g in TUTORIAL_GROUPS if g in events for st in events[g]["steps"] for c in st["members"]}
    members = sorted({c for g in reachable for st in events[g]["steps"] for c in st["members"]} - tutorial_members)

    # Members an event waits for in the party (a later event needs them too): it also has a step
    # for when they're absent (if 0x18). Without one, the check only picks who speaks.
    def waits(g, step):
        absent = {c for st in events[g]["steps"] for c in st["absent"]}
        return {c for c in step["party"] if c in absent}

    def checked(g):
        return {c for st in events[g]["steps"] for c in waits(g, st)}

    # The items an event checks the player holds: those after it need them too.
    def wanted(g):
        return {i for st in events[g]["steps"] for i in st["holds"]} - stays(g)

    # What an event gives, checks for and takes back itself stays: with it away, or here early,
    # the event could stop for good.
    def stays(g):
        gives, takes, checks = ({i for st in events[g]["steps"] for i in st[k]} for k in ("gifts", "takes", "checks"))
        return gives & takes & checks

    locations = []
    gifted = {}
    keyword_locations = []
    member_locations = []
    for g in sorted(reachable):
        before = set()
        party = set()
        held = set()  # items the story has checked the player holds by now
        for a in ancestors(g):
            if a in events:
                before |= entered(a)
                party |= checked(a)
                held |= wanted(a)
        seen = set()
        seen_kw = set()
        seen_m = set()
        for step in events[g]["steps"]:
            before |= set(step["fields"])
            held |= set(step["holds"])
            party |= waits(g, step)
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
                if (cat, id) in seen or (cat, id) in stays(g):
                    continue  # (seen: the same gift on another branch of the event)
                seen.add((cat, id))
                gifted[(cat, id)] = gifted.get((cat, id), 0) + 1
                locations.append({"group": g, "label": events[g]["label"], "category": cat, "id": id,
                                  "areas": sorted(before), "holds": sorted(held), "party": sorted(party)})

    # Virus cores events give out are the ones that can move; the rest come from Data Drain.
    shuffled_cores = {id for (cat, id) in gifted if cat == KEY_ITEMS and name(cat, id).startswith("Virus Core")}

    # Area -> {core: how many of it events have given by the time the story enters the area}: gates
    # use cores up, so a later area needs the later gifts too (the rest come from Data Drain).
    given = {}
    for loc in locations:
        if loc["category"] == KEY_ITEMS and loc["id"] in shuffled_cores:
            given.setdefault(loc["id"], []).append(loc["group"])
    area_cores = {}
    for g in reachable:
        so_far = ancestors(g) | {g}
        for a in entered(g) | {c for st in events[g]["steps"] for c, _ in st["keywords"]}:
            for core, _ in gates.get(a, []):
                n = sum(1 for by in given.get(core, []) if by in so_far)
                cores = area_cores.setdefault(a, {})
                cores[core] = max(cores.get(core, 0), n)

    def keyword_name(code):
        return f"Keyword: {area_name(code)}"

    def member_name(code):
        return f"Member Address: {member[code]}"

    def needs(areas, holds=(), party=()):
        # (a held item or a member the world moves is needed too; one it doesn't is where the game puts it)
        # An item needed more than once is there as many times.
        out = {item_name(cat, id): 1 for cat, id in holds if (cat, id) in gifted}
        out |= {member_name(c): 1 for c in party if c in members}
        for a in areas:
            for core, n in area_cores.get(a, {}).items():
                if n:
                    core = item_name(KEY_ITEMS, core)
                    out[core] = max(out.get(core, 0), n)
            if a in keywords:
                out[keyword_name(a)] = 1
        return sorted(n for n, count in out.items() for _ in range(count))

    def area_needs(code):
        """An area's needs for its statue and chests: its own, and its server's opening."""
        g = opener.get(code)
        done = (ancestors(g) | {g}) & set(events) if g is not None else set()
        # (and the members its gate refuses Kite without, while an event that says so is on)
        locks = {c for ev in events.values() for st in ev["steps"] if st["at"] == code for c in st["absent"]}
        return needs({code} | {a for e in done for a in entered(e)}, {i for e in done for i in wanted(e)},
                     {c for e in done for c in checked(e)} | locks)

    # The statues of the areas the volume knows: each a location, its fixed treasure an item.
    rooms = statue_rooms()
    statues = []
    for code in known:
        if not area[code]["dungeonNum"] or code in FIXED_STATUE_AREAS:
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

    def item_name(cat, id):
        n = name(cat, id)
        other = names_used.setdefault(n, (cat, id))
        return n if other == (cat, id) else f"{n} ({EQUIP_TABLES[cat][9:-3] if cat < 10 else ITEM_TABLES[cat][7:]})"

    # Only cores a check or the ending needs are progression: a core events give before
    # its own area (Virus Core T) moves the player on to nothing.
    goal_areas = set()
    goal_party = set()
    goal_holds = set()
    for a in ancestors(ending) | {ending}:
        if a in events:
            goal_areas |= entered(a)
            goal_party |= checked(a)
            goal_holds |= wanted(a)
    goal_needs = needs(goal_areas, goal_holds, goal_party)
    needed = set(goal_needs)
    for loc in locations + keyword_locations + member_locations:
        needed |= set(needs(loc["areas"], loc["holds"], loc["party"]))
    for st in statues + boxes:
        needed |= set(area_needs(st["code"]))
    shuffled_cores = {id for id in shuffled_cores if item_name(KEY_ITEMS, id) in needed}

    items = {}
    for (cat, id), count in sorted(gifted.items()):
        n = item_name(cat, id)
        if id in shuffled_cores if name(cat, id).startswith("Virus Core") else n in needed:
            kind = "progression"  # (a core a gate needs, or an item a quest checks for)
        elif cat in FILLER_CATEGORIES or cat == KEY_ITEMS and id in FOODS:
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

    # The events after the bracelet's: with Data Drain shuffled, they need it (their bosses
    # are data bugs).
    drain_event = next((g for g, ev in sorted(events.items()) if any(s["drain"] for s in ev["steps"])), None)

    def drains(g):
        return drain_event is not None and g is not None and drain_event in ancestors(g)

    loc_out = {}
    for loc in locations:
        n = f"{loc['label']} ({loc['group']}): {item_name(loc['category'], loc['id'])}"
        loc_out[n] = {"id": event_location(loc["group"], loc["category"], loc["id"]),
                      "drain": drains(loc["group"]), "needs": needs(loc["areas"], loc["holds"], loc["party"])}
    for loc in keyword_locations:
        n = f"{loc['label']} ({loc['group']}): {keyword_name(loc['code'])}"
        loc_out[n] = {"id": event_location(loc["group"], KEYWORDS, loc["code"]),
                      "drain": drains(loc["group"]), "needs": needs(loc["areas"], loc["holds"], loc["party"])}
    for loc in member_locations:
        n = f"{loc['label']} ({loc['group']}): {member_name(loc['code'])}"
        loc_out[n] = {"id": event_location(loc["group"], MEMBERS, loc["code"]),
                      "drain": drains(loc["group"]), "needs": needs(loc["areas"], loc["holds"], loc["party"])}
    for st in statues:
        n = f"Gott Statue: {area_name(st['code'])}" + (f" (dungeon {st['index'] + 1})" if st["index"] else "")
        loc_out[n] = {"id": STATUE_BASE + st["code"] * 10 + st["index"], "drain": drains(opener.get(st["code"])),
                      "needs": area_needs(st["code"])}

    for b in boxes:
        n = f"Chest {b['n'] + 1}: {area_name(b['code'])}" + (f" (dungeon {b['index'] + 1})" if b["index"] else "")
        loc_out[n] = {"id": CHEST_BASE + b["code"] * 1000 + b["index"] * 100 + b["n"], "drain": drains(opener.get(b["code"])),
                      "needs": area_needs(b["code"])}

    # (no needs: ordinary areas are open from the Chaos Gate)
    milestones = 0
    for base_id, label, counts in MILESTONES:
        for n in counts:
            text = label.format(n)
            if n == 1:  # ("Open 1 Gott Statue", "Data Drain 1 Time")
                text = text.replace("Statues", "Statue").replace("Times", "Time")
            loc_out[text] = {"id": base_id + n, "drain": drain_event is not None and base_id == DRAIN_MILESTONES,
                             "needs": []}
            milestones += 1

    # Filler drawn by weight: (category, id, weight), from the shops' common stock.
    fillers = {item_name(cat, id): (cat * 1000 + id + 1, weight) for cat, id, weight in FILLER_WEIGHTS}

    print(f"Volumes {volumes}: {len(items)} items ({sum(v['count'] for v in items.values())} in the pool), "
          f"{len(loc_out)} locations ({len(keyword_locations)} keywords, {len(member_locations)} members, "
          f"{len(statues)} statues, {len(boxes)} chests, {milestones} milestones)")
    return {"ending": ending, "drain": drain_event is not None, "goal_needs": goal_needs, "keywords": keywords,
            "members": members, "items": items, "locations": loc_out, "fillers": fillers}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    base = sys.argv[1]
    every = {}
    for g in range(100 * max(v for volumes in SETS.values() for v in volumes)):
        text = dump(base, g)
        if text:
            every[g] = parse(text)
    for g, more in EXTRA_NEEDS.items():
        every[g]["needs"] += more
    for v in ENDING:  # (a volume's event 0 has no script: the game marks it done as the volume starts)
        if v > 1 and any(volume_of(g) == v for g in every):
            every[100 * (v - 1)] = {"label": "", "needs": [ENDING[v - 1]], "steps": []}

    names_used = {}
    sets = {key: build(base, volumes, every, names_used) for key, volumes in SETS.items()}
    items, locations = {}, {}
    for st in sets.values():
        for n, v in st["items"].items():
            items[n] = (v["id"], (v["category"], v["item"]))
        for n, v in st["locations"].items():
            if locations.setdefault(n, v["id"]) != v["id"]:
                sys.exit(f"two locations are called {n}")
    for table in (items, locations):
        ids = [v[0] if isinstance(v, tuple) else v for v in table.values()]
        if len(set(ids)) != len(ids):
            sys.exit("two names have one id")
    filler = item_names(base)(10, 0)

    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("# Generated by archipelago/export_world.py: don't edit by hand.\n\n")
        f.write(f"FILLER = {filler!r}\n")
        f.write(f"FILLER_ID = {10 * 1000 + 0 + 1}\n")
        f.write("# filler: name: (id, weight)\nFILLERS = {\n")
        for n, v in next(iter(sets.values()))["fillers"].items():
            f.write(f"    {n!r}: {v!r},\n")
        f.write("}\n\n# name: id, (category, id) in the save\nITEMS = {\n")
        for n, v in items.items():
            f.write(f"    {n!r}: {v!r},\n")
        f.write("}\n\n# name: id\nLOCATIONS = {\n")
        for n, v in locations.items():
            f.write(f"    {n!r}: {v},\n")
        f.write("}\n\n# What each choice of volumes holds:\n"
                "#   ending      the goal's event group\n"
                "#   drain       whether the bracelet's event (Data Drain) is in it\n"
                "#   goal_needs  the items the ending needs (one needed twice is there twice)\n"
                "#   keywords, members  the area and member codes whose keyword or address is an item\n"
                "#   items       name: (how many the pool holds, classification)\n"
                "#   locations   name: (whether it comes after Data Drain's event, the items it needs)\n"
                "SETS = {\n")
        for key, st in sets.items():
            f.write(f"    {key!r}: {{\n        'ending': {st['ending']},\n        'drain': {st['drain']},\n")
            for k in ("goal_needs", "keywords", "members"):
                f.write(f"        {k!r}: {st[k]!r},\n")
            f.write("        'items': {\n")
            for n, v in st["items"].items():
                f.write(f"            {n!r}: ({v['count']}, {v['kind']!r}),\n")
            f.write("        },\n        'locations': {\n")
            for n, v in st["locations"].items():
                f.write(f"            {n!r}: ({v['drain']}, {v['needs']!r}),\n")
            f.write("        },\n    },\n")
        f.write("}\n")
    print(f"{len(items)} items, {len(locations)} locations in all -> {os.path.relpath(OUT, ROOT)}")


if __name__ == "__main__":
    main()
