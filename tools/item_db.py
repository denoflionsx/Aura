#!/usr/bin/env python3
"""Builds the item lookup page from the decomp's tables: every item and piece of equipment, its
stats and abilities, and where it comes from (shops, treasure, goddess statues, Data Drain,
trades, time-trial prizes).

    python3 tools/item_db.py [out.html]      (default: build/item_lookup.html)

Everything comes from the decomp's C tables (IMOQ_Decomp/include/source/*_text.inc and
src/source/*.cpp), read with a small parser for C initializers; nothing from the disc.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DECOMP = os.path.join(ROOT, "IMOQ_Decomp")
INC = os.path.join(DECOMP, "include", "source")
SRC = os.path.join(DECOMP, "src", "source")

# ---- a reader for C initializers ----

TOKEN = re.compile(
    r"""\s+|//[^\n]*|/\*.*?\*/|\#[^\n]*
    |(?P<str>"(?:\\.|[^"\\])*")
    |(?P<chr>'(?:\\.|[^'\\])*')
    |(?P<num>-?(?:0[xX][0-9a-fA-F]+|\d+\.\d*(?:[eE][-+]?\d+)?f?|\d*\.\d+f?|\d+)[uUlL]*)
    |(?P<id>[A-Za-z_]\w*)
    |(?P<p>[{}\[\]=,;()&*+\-])""",
    re.S | re.X,
)


def unescape(body):
    out = bytearray()
    i = 0
    while i < len(body):
        c = body[i]
        if c != "\\":
            out += c.encode("latin-1")
            i += 1
            continue
        n = body[i + 1]
        if n == "x":
            j = i + 2
            while j < len(body) and j < i + 4 and body[j] in "0123456789abcdefABCDEF":
                j += 1
            out.append(int(body[i + 2 : j], 16))
            i = j
        elif n in "01234567":
            j = i + 1
            while j < len(body) and j < i + 4 and body[j] in "01234567":
                j += 1
            out.append(int(body[i + 1 : j], 8))
            i = j
        else:
            out += {"n": b"\n", "t": b"\t", "r": b"\r", '"': b'"', "'": b"'", "\\": b"\\"}.get(n, n.encode("latin-1"))
            i += 2
    return bytes(out)


def tokens(text):
    for m in TOKEN.finditer(text):
        k = m.lastgroup
        if k:
            yield k, m.group(k)


def parse_value(toks, i):
    k, v = toks[i]
    if v == "{":
        items = []
        i += 1
        while toks[i][1] != "}":
            val, i = parse_value(toks, i)
            items.append(val)
            if toks[i][1] == ",":
                i += 1
        return items, i + 1
    if k == "str":
        b = b""
        while i < len(toks) and toks[i][0] == "str":
            b += unescape(toks[i][1][1:-1])
            i += 1
        return b, i
    if k == "chr":
        return unescape(v[1:-1]).decode("latin-1"), i + 1
    if k == "num":
        s = v.rstrip("uUlLf")
        return (float(s) if ("." in s and not s.lower().startswith(("0x", "-0x"))) else int(s, 0)), i + 1
    if v == "-" and toks[i + 1][0] == "num":
        val, j = parse_value(toks, i + 1)
        return -val, j
    if v == "&":
        return parse_value(toks, i + 1)
    if k == "id":
        return v, i + 1
    raise ValueError(f"unexpected {v!r}")


def tables(path):
    """Every `name[...] = { ... };` in a file, by name."""
    with open(path, encoding="latin-1") as f:
        toks = list(tokens(f.read()))
    out = {}
    for i in range(len(toks) - 3):
        if toks[i][0] == "id" and toks[i + 1][1] == "[":
            j = i + 1
            while toks[j][1] != "]":
                j += 1
            while toks[j + 1][1] == "[":  # more dimensions
                j += 1
                while toks[j][1] != "]":
                    j += 1
            if toks[j + 1][1] == "=" and toks[j + 2][1] == "{":
                out[toks[i][1]], _ = parse_value(toks, j + 2)
    return out


def text(b):
    """Game text: Shift-JIS, '\\0' between lines, #Y/#W colour codes."""
    if not isinstance(b, bytes):
        return ""
    s = b.decode("cp932", errors="replace")
    s = re.sub(r"#[A-Z]", "", s)
    lines = [l.strip() for l in s.split("\0")]
    while lines and not lines[-1]:
        lines.pop()
    return "\n".join(lines)


# ---- the game's data ----

SERVERS = ["Δ Mac Anu", "Θ Dun Loireag", "Λ Carmina Gadelica", "Σ Fort Ouph", "Ω Lia Fail"]
ELEMENTS = ["Earth", "Water", "Fire", "Wind", "Thunder", "Darkness"]  # ccAttribute's order
EQUIP_KIND = ["Head", "Body", "Arms", "Legs", "Twin Blade", "Blademaster", "Heavy Blade", "Heavy Axe", "Long Arm", "Wavemaster"]
EQUIP_TABLE = ["equipmentHeadTbl", "equipmentBodyTbl", "equipmentArmTbl", "equipmentLegTbl"] + [f"equipmentWeapon{i}Tbl" for i in range(1, 7)]
ITEM_KIND = {10: "Recovery", 11: "Scroll", 12: "Book and charm", 13: "Field tool", 14: "Rare item", 15: "Key item"}
ITEM_TABLE = {10: "itemTblR", 11: "itemTblD", 12: "itemTblU", 13: "itemTblX", 14: "itemTblT", 15: "itemTblE"}
WEIGHT = {1: "Light", 2: "Medium", 3: "Heavy"}  # armor (equiptbl: row[6])
# The heaviest armor each class wears (menu.cpp: the equip check, by job).
WEAR = {"Twin Blade": 2, "Blademaster": 3, "Heavy Blade": 3, "Heavy Axe": 3, "Long Arm": 2, "Wavemaster": 1}
STATS = ["Phys Atk", "Phys Def", "Phys Hit", "Phys Eva", "Mag Atk", "Mag Def", "Mag Hit", "Mag Eva"]


def main():
    out_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "item_lookup.html")
    t = {}
    for path in [os.path.join(INC, f) for f in ("itemtbl_text.inc", "equiptbl_text.inc", "skilltbl_text.inc", "enemytbl_text.inc", "bosstbl_text.inc", "npctbl_text.inc", "chartbl_text.inc")] + [
        os.path.join(SRC, f) for f in ("shoplist.cpp", "itemlist.cpp", "trapitemlist.cpp", "tradelst.cpp")
    ]:
        t.update(tables(path))
    with open(os.path.join(SRC, "menu.cpp"), encoding="latin-1") as f:
        m = re.search(r"timeIdolItem\[5\] = \{([^}]*)\}", f.read())
        time_prizes = [int(x, 0) for x in m.group(1).split(",")]

    skills = [text(s[0]) if isinstance(s, list) else "" for s in t["skillTbl"]]

    def skill_name(i):
        return skills[i] if 0 < i < len(skills) and skills[i] and skills[i] not in ("NOTHING", "ATTACK") else None

    items = {}  # code (category << 16 | id) -> record

    for cat, name in enumerate(EQUIP_TABLE):
        for i, row in enumerate(t[name]):
            nm = text(row[0])
            if not nm:
                continue
            elm = row[3]
            items[(cat << 16) | i] = dict(
                id=(cat << 16) | i, name=nm, kind=EQUIP_KIND[cat], group="Weapon" if cat >= 4 else "Armor",
                # The level is the description's "Lv. N"; row[6] is the armor's weight (menu.cpp: the classes
                # that can wear it), 0 for weapons.
                level=int(re.match(r"Lv\. ?(\d+)", text(row[9])).group(1)) if re.match(r"Lv\. ?\d+", text(row[9])) else None,
                weight=WEIGHT.get(row[6]) if cat < 4 else None,
                wear=[c for c, most in WEAR.items() if row[6] <= most] if cat < 4 else None,
                price=row[8], desc=text(row[9]),
                stats=dict(zip(STATS, elm[0])), res=dict(zip(ELEMENTS, elm[1])),
                tol={"Spirit": elm[2][0], "Body": elm[2][1]},
                effects={k: v for k, v in zip(["HP drain", "SP drain", "Critical", "Dying", "Invincible"], row[4]) if v},
                skills=[s for s in (skill_name(x) for x in row[7]) if s], src=[],
            )
    for cat, name in ITEM_TABLE.items():
        for i, row in enumerate(t[name]):
            nm = text(row[0])
            if not nm:
                continue
            items[(cat << 16) | i] = dict(
                id=(cat << 16) | i, name=nm, kind=ITEM_KIND[cat], group="Item", price=row[3], desc=text(row[4]),
                skills=[s for s in [skill_name(row[2])] if s], src=[],
            )

    def add(code, how, where):
        it = items.get(code)
        if it is None or code < 0:
            return
        entry = [how, where, ""]
        if entry not in it["src"]:
            it["src"].append(entry)

    def ilist(entry):  # ccItemList: { id, category, num }
        return (entry[1] << 16) | (entry[0] & 0xFFFF) if entry[1] >= 0 and entry[0] >= 0 and entry[2] > 0 else -1  # a count of 0: an empty slot

    # Shops, by server.
    for kind, table in (("Item shop", "itemShopItemList"), ("Weapon shop", "equipShopItemList"), ("Magic shop", "magicShopItemList")):
        for s in range(5):
            for code in t[f"{table}_0{s + 1}"]:
                add(code, kind, SERVERS[s])

    # Treasure: lists by server and the field's element (server * 6 + element), each 130 long
    # and read at an offset that grows with the area's level and the dungeon's floor
    # (menu.cpp: AreaItem): five bands of about 25.
    band_src = {}  # (code, how, server) -> {element or None: set of depths}

    def bands(table, how, by_element=True):
        for s in range(5):
            for e in range(6 if by_element else 1):
                lst = t.get(f"{table}{s}{e}" if by_element else f"{table}{s}")
                if not lst:
                    continue
                for pos, code in enumerate(lst):
                    if code in items:
                        depth = min(pos // 25 + 1, 5)
                        band_src.setdefault((code, how, s), {}).setdefault(ELEMENTS[e] if by_element else None, set()).add(depth)

    def span(depths):
        d = sorted(depths)
        return f"{d[0]}" if len(d) == 1 else f"{d[0]}–{d[-1]}" if d[-1] - d[0] == len(d) - 1 else ", ".join(map(str, d))

    bands("ItemBoxList", "Treasure chest")
    bands("DangerItemBoxList", "Treasure chest (rare roll)")
    bands("SukaItemBoxList", "Trap chest", by_element=False)
    bands("areaItemList", "Breakable object")
    bands("idolItemList", "Goddess statue")
    bands("idolSubItemList", "Goddess statue", by_element=False)
    # One line per server: the fields' elements and their depths (1 shallow to 5 deep), or "any
    # field" when all six read the same.
    for (code, how, sv), by_elm in sorted(band_src.items(), key=lambda kv: (kv[0][1], kv[0][2])):
        if None in by_elm and len(by_elm) == 1:
            where = f"depth {span(by_elm[None])}"
        elif len(by_elm) == 6 and len({frozenset(v) for v in by_elm.values()}) == 1:
            where = f"any field, depth {span(next(iter(by_elm.values())))}"
        else:
            where = ", ".join(f"{e} {span(d)}" for e, d in sorted(by_elm.items(), key=lambda kv: ELEMENTS.index(kv[0]) if kv[0] else -1))
        items[code]["src"].append([how, SERVERS[sv], where])

    # Data Drain: an enemy's three results, by how far the infection has gone (menu.cpp).
    for row in t["enemyTbl"]:
        p = row[0]
        nm, lv = text(p[0][0]), p[0][4]
        for k, code in enumerate(p[8]):  # item[3], after the base, HP, SP, elements, effects and PP
            if code:
                add(code, "Data Drain", f"{nm} (Lv {lv}), {['common', 'uncommon', 'rare'][k]}")
    for p in t.get("bossTbl", []):
        nm = text(p[0][0])
        if p[8][0]:
            add(p[8][0], "Data Drain", f"{nm} (boss)")

    # Trades: party members (chartbl's names), town characters (npctbl), and the town players'
    # trades (tradelst.cpp: tpcTradeList, the item and what they ask for it).
    cast = [text(r[0][0]) if isinstance(r, list) and isinstance(r[0], list) else "" for r in t.get("charTbl", [])] or []
    for pid, lst in enumerate(t["spcDefTradeList"]):
        who = cast[pid + 1] if pid + 1 < len(cast) and cast[pid + 1] else f"party member {pid + 1}"
        for e in lst:
            add(ilist(e[0]), "Trade", who)
    npcs = t["npcTbl"]

    def npc_name(i):
        return text(npcs[i][0][0][0]) if i < len(npcs) else f"NPC {i}"

    for n, lst in enumerate(t["npcDefTradeList"]):
        npc_id = n + 30 if n < 36 else n + 109  # menu.cpp (TradeMenu): ids 30-65, then 145-153
        who = npc_name(npc_id) or f"town character {n}"
        for e in lst:
            add(ilist(e[0]), "Trade", f"{who} (town)")
    for n, trades in enumerate(t["tpcTradeList"][:14]):  # town players 66-79 (menu.cpp: TradeMenu)
        who = npc_name(66 + n)
        for tr in trades:
            give, want = ilist(tr[0]), ilist(tr[1])
            if give >= 0:
                wanted = items.get(want, {}).get("name", "?")
                add(give, "Trade", f"{who}: for {tr[1][2]} × {wanted}")

    for place, code in enumerate(time_prizes):
        add(code, "Time-trial prize", f"Dungeon clear time, rank {place + 1}")

    for it in items.values():
        if not it["src"]:
            it["src"].append(["Story or event", "", "Given by an event: not in the shop, treasure, drain or trade tables"] if it["kind"] == "Key item" else ["Not found", "", "In none of the shop, treasure, drain or trade tables: an event, or unused"])

    data = sorted(items.values(), key=lambda r: r["id"])
    with open(os.path.join(ROOT, "tools", "item_lookup.template.html"), encoding="utf-8") as f:
        page = f.read()
    page = page.replace("/*@DATA@*/null", json.dumps(data, ensure_ascii=False, separators=(",", ":")))
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as f:
        f.write(page)
    counts = {}
    for r in data:
        counts[r["group"]] = counts.get(r["group"], 0) + 1
    print(f"{out_path}: {len(data)} entries ({', '.join(f'{v} {k.lower()}s' for k, v in counts.items())}), {os.path.getsize(out_path) // 1024} KiB")


if __name__ == "__main__":
    main()
