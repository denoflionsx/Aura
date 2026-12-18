#!/usr/bin/env python3
"""Writes the Aura APWorld's game data (aura/data.py) from an unpacked base.

    python3 archipelago/export_world.py BASE

BASE is a Studio-unpacked base (the folder holding DATA/ and TEXT/). The event
scripts are read with the data crate's dumper (cargo run -p imoq_data --example
event), the item names from TEXT/itemtbl.json and TEXT/equiptbl.json, and the
protected areas' virus cores from TEXT/world_man.json.

First version: Vol. 1 only, items only. Locations are the items Vol. 1's events
give the player; area unlocks and treasure stay where they are.

Ids are worked out from the game's own numbers so the game can find them without
a table, and so they stay the same when the data is exported again:
  item      category * 1000 + id + 1
  location  group * 100000 + category * 1000 + id + 1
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
FILLER_CATEGORIES = {10, 11, 14}  # recovery items, spell scrolls, Grunty items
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
            step = {"fields": [], "gifts": []}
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
    return ev


def item_names(base):
    text = os.path.join(base, "TEXT")
    items = json.load(open(os.path.join(text, "itemtbl.json"), encoding="utf-8"))
    equip = json.load(open(os.path.join(text, "equiptbl.json"), encoding="utf-8"))

    def name(category, id):
        table = equip[EQUIP_CATEGORY[category]] if category < 10 else items[ITEM_TABLES[category]]
        return table[id]["name"]
    return name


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

    locations = []
    gifted = {}
    for g in sorted(reachable):
        before = set()
        for a in ancestors(g):
            if a in events:
                before |= entered(a)
        seen = set()
        for step in events[g]["steps"]:
            before |= set(step["fields"])
            for cat, id in step["gifts"]:
                if (cat, id) in seen:
                    continue  # the same gift on another branch of the event
                seen.add((cat, id))
                gifted[(cat, id)] = gifted.get((cat, id), 0) + 1
                locations.append({"group": g, "label": events[g]["label"], "category": cat, "id": id,
                                  "areas": sorted(before)})

    # Virus cores events give out are the ones that can move; the rest come from Data Drain.
    shuffled_cores = {id for (cat, id) in gifted if cat == KEY_ITEMS and name(cat, id).startswith("Virus Core")}

    def needs(areas):
        out = set()
        for a in areas:
            for core, _ in gates.get(a, []):
                if core in shuffled_cores:
                    out.add(item_name(KEY_ITEMS, core))
        return sorted(out)

    names_used = {}

    def item_name(cat, id):
        n = name(cat, id)
        other = names_used.setdefault(n, (cat, id))
        return n if other == (cat, id) else f"{n} ({EQUIP_TABLES[cat][9:-3] if cat < 10 else ITEM_TABLES[cat][7:]})"

    # Only cores a check or the ending needs are progression: a core events give before
    # its own area (Virus Core T) moves the player on to nothing.
    goal_areas = set()
    for a in ancestors(ENDING) | {ENDING}:
        if a in events:
            goal_areas |= entered(a)
    needed = set(needs(goal_areas))
    for loc in locations:
        needed |= set(needs(loc["areas"]))
    shuffled_cores = {id for id in shuffled_cores if item_name(KEY_ITEMS, id) in needed}

    items = {}
    for (cat, id), count in sorted(gifted.items()):
        n = item_name(cat, id)
        if cat == KEY_ITEMS and id in shuffled_cores:
            kind = "progression"
        elif cat in FILLER_CATEGORIES:
            kind = "filler"
        else:
            kind = "useful"
        items[n] = {"id": cat * 1000 + id + 1, "category": cat, "item": id, "count": count, "kind": kind}

    loc_out = {}
    for loc in locations:
        n = f"{loc['label']} ({loc['group']}): {item_name(loc['category'], loc['id'])}"
        loc_out[n] = {"id": loc["group"] * 100000 + loc["category"] * 1000 + loc["id"] + 1,
                      "group": loc["group"], "needs": needs(loc["areas"])}

    filler = name(10, 0)

    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("# Generated by archipelago/export_world.py: don't edit by hand.\n\n")
        f.write(f"VOLUME = {VOLUME}\nENDING_GROUP = {ENDING}\n")
        f.write(f"FILLER = {filler!r}\n")
        f.write(f"FILLER_ID = {10 * 1000 + 0 + 1}\n")
        f.write(f"GOAL_NEEDS = {needs(goal_areas)!r}\n\n")
        f.write("# name: id, (category, id) in the save, how many the pool holds, classification\n")
        f.write("ITEMS = {\n")
        for n, v in items.items():
            f.write(f"    {n!r}: ({v['id']}, ({v['category']}, {v['item']}), {v['count']}, {v['kind']!r}),\n")
        f.write("}\n\n# name: id, event group, items it needs\nLOCATIONS = {\n")
        for n, v in loc_out.items():
            f.write(f"    {n!r}: ({v['id']}, {v['group']}, {v['needs']!r}),\n")
        f.write("}\n")
    print(f"{len(items)} items ({sum(v['count'] for v in items.values())} in the pool), "
          f"{len(loc_out)} locations -> {os.path.relpath(OUT, ROOT)}")


if __name__ == "__main__":
    main()
