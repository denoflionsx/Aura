#!/usr/bin/env python3
"""Makes mmo/data/src/disc/tables.txt: where each table the server reads lies on the retail
Quarantine disc (SLUS_205.64 and DATA/GCMN.PRG), with the layout of its rows.

    python3 -I mmo/tools/gen_disc_tables.py QUARANTINE.iso UNPACKED_BASE > mmo/data/src/disc/tables.txt

UNPACKED_BASE is a whole base as the game unpacks it (`imoq --unpack DIR`): its TEXT/*.json say
what each table holds, and this finds the place on the disc that holds the same. Only addresses,
row layouts and counts are written; `imoq_mmo --build-base` reads the contents from the admin's
disc. Run it again only when the server starts reading another table or field (add it below).
"""
import json
import re
import struct
import sys

# A row's fields the server reads: name:offset:kind[*count], kind h (s16), i (s32), f (float),
# s (text), c (an item's edit code), ? ("?" where the pointer isn't null) or another type.
TYPES = """
ccBattleAbility 16 pAtk:0:h pDef:2:h pHit:4:h pEva:6:h mAtk:8:h mDef:10:h mHit:12:h mEva:14:h
ccAttribute 12 soil:0:h water:2:h fire:4:h wind:6:h thunder:8:h dark:10:h
ccTolerance 4 spirit:0:h body:2:h
ccCharParamElement 32 battleAbility:0:ccBattleAbility attribute:16:ccAttribute tolerance:28:ccTolerance
ccBattleEffect 10 drainHP:0:h drainSP:2:h critical:4:h dying:6:h invincible:8:h
ccSkillParam 56 name:0:s filename:4:s atk:8:h hit:10:h attribute:12:ccAttribute condition:24:i triggerRange:28:f targetRange:32:f targetType:36:i cost:40:i type:44:i level:48:h dmgRate:50:h
ccEquipmentParam 72 name:0:s ccsname:4:s elm:10:ccCharParamElement beff:42:ccBattleEffect code:52:c level:56:h skillID:58:h*3 price:64:i
ccItemParam 20 name:0:s code:4:c skillID:8:i price:12:i
ccCharBaseParam 36 name:0:s ccsname:4:s type:8:i id:12:h level:14:h exp:16:h gold:20:i height:24:f width:28:f
ccEnemyParamData 104 base:0:ccCharBaseParam maxHP:36:h maxSP:38:h elm:40:ccCharParamElement beff:72:ccBattleEffect maxPP:82:h pDefPP:84:h mDefPP:86:h item:88:i*3 Exdefense:100:h
ccFileList 8 category:0:i name:4:s
ccEntry 72 esize:8:i anm:24:? fileList:64:ccFileList
ccEnemyThinkParam 40 area:0:f territory:4:f viewRange:8:f atkRangeA:12:f atkRangeB:16:f atkRangeC:20:f attackDelay:24:i maxSpd:28:f anmSpd:32:f targetType:36:i
ccEnemySkillParam 232 atc0:0:ccSkillParam atc1:56:ccSkillParam mag0:112:i mag1:116:i ski0:120:ccSkillParam ski1:176:ccSkillParam
ccEnemyTable 448 param:0:ccEnemyParamData entry:104:ccEntry think:176:ccEnemyThinkParam skill:216:ccEnemySkillParam
ccEntryRace 12 raceNum:4:i
ccLevelUpTbl 36 maxHP:0:h maxSP:2:h battleAbility:4:ccBattleAbility attribute:20:ccAttribute tolerance:32:ccTolerance
WORDPARAM 48 word:0:s ID:4:i pri:8:i fieldType:12:i dungeonSize:16:i weather:20:i ground:24:i object:28:i areaLevel:32:i enemyOfs:36:i itemOfs:40:i circleOfs:44:i
EVENTAREA_INFO 84 code:0:i wordA:4:s wordB:8:s wordC:12:s server:16:i circle:20:i enemy:24:i item:28:i model:32:i flag:36:i type:40:i bgnum:44:i dungeonNum:48:i protect:52:i*8
FOBJECT_INFO_TABLE 28 anmname:0:s clumpname:4:s w:12:i h:16:i flat:24:i
"""

# The tables by unit: a row's type, or short (a script), num (an enemy list), item (a box list),
# text, names (a table of pointers to lists), scripts (pointers to scripts, with names) and
# lists (ccEnemyListInfo: pointers to lists by server).
UNITS = [
    ("skilltbl", "skillTbl", "ccSkillParam"),
    ("BossSkilltbl", "BossSkillTbl", "ccSkillParam"),
    ("enemytbl", "enemyTbl", "ccEnemyTable"),
    ("enemytbl", "ccEntryRaceTbl", "ccEntryRace"),
    ("bosstbl", "bossTbl", "ccEnemyParamData"),
    ("equiptbl", r"equipment(Head|Body|Arm|Leg|Weapon\d)Tbl", "ccEquipmentParam"),
    ("itemtbl", "itemTbl[RDUXTE]", "ccItemParam"),
    ("LvUpPar", "LevelUpParamTbl", "ccLevelUpTbl"),
    ("menumsg", "timeIdolRankDefStr", "text"),
    ("world_man", "word_[abc][1-4]", "WORDPARAM"),
    ("world_man", "eventAreaInfo", "EVENTAREA_INFO"),
    ("enelist", r"enemyList\d\d", "num"),
    ("enelist", "ccEnemyListInfo", "lists"),
    ("world", "(Enter|Key|Sub|Base|Tree|Lake)ObjTBL_.", "FOBJECT_INFO_TABLE"),
    ("world", "SmallCoverMesh_.", "text"),
    ("dungeon", ".*", "text"),
    ("evtbl", r"eventTbl(M|S|ML)\d\d\d", "short"),
    ("evtbl", r"eventTbl(M|[MS]\d)", "scripts"),
    ("itemlist", r"(ItemBoxList|idolItemList)\d\d|idolSubItemList\d", "item"),
    ("itemlist", "ItemBoxList|idolItemList|idolSubItemList", "names"),
    ("trapitemlist", r"(DangerItemBoxList|areaItemList)\d\d|SukaItemBoxList\d", "item"),
    ("trapitemlist", "DangerItemBoxList|areaItemList|SukaItemBoxList", "names"),
]

SECTOR = 2048
PROGRAM = ("SLUS_205.64", 0x100000, 0x100, 0x179480)
OVERLAY = ("DATA/GCMN.PRG", 0x301B00, 0, None)


def iso_files(f):
    """Every file's (first sector, size) by path."""
    def read(at, n):
        f.seek(at * SECTOR)
        return f.read(n)
    out = {}

    def walk(at, n, prefix):
        d = read(at, n)
        p = 0
        while p < len(d):
            if not d[p]:
                p = (p // SECTOR + 1) * SECTOR
                continue
            lba, size = struct.unpack_from("<I", d, p + 2)[0], struct.unpack_from("<I", d, p + 10)[0]
            name = d[p + 33:p + 33 + d[p + 32]]
            if name not in (b"\0", b"\1"):
                path = prefix + name.decode("ascii", "replace").split(";")[0]
                if d[p + 25] & 2:
                    walk(lba, size, path + "/")
                else:
                    out[path] = (lba, size)
            p += d[p]
    pvd = read(16, SECTOR)
    walk(*struct.unpack_from("<I4xI", pvd, 158), "")
    return out


def main():
    iso, base = sys.argv[1:3]
    types = {}
    for line in TYPES.strip().splitlines():
        name, size, *fields = line.split()
        rows = []
        for x in fields:
            n, o, k = x.split(":")
            k, _, c = k.partition("*")
            rows.append((n, int(o), k, int(c or 0)))
        types[name] = (int(size), rows)

    mem = []
    with open(iso, "rb") as f:
        files = iso_files(f)
        for path, at, skip, n in (PROGRAM, OVERLAY):
            lba, size = files[path]
            f.seek(lba * SECTOR + skip)
            mem.append((at, f.read(n or size)))
    words = {}
    for at, b in mem:
        for i, w in enumerate(struct.unpack("<%dI" % (len(b) // 4), b[:len(b) // 4 * 4])):
            words.setdefault(w, []).append(at + i * 4)

    def rd(a, n):
        for at, b in mem:
            if at <= a and a + n <= at + len(b):
                return b[a - at:a - at + n]
        return None

    def text(a):
        if not a:
            return None
        for at, b in mem:
            if at <= a < at + len(b):
                return b[a - at:b.index(b"\0", a - at)].decode("cp932", "replace")
        return "\0bad"

    def find(pat):
        for at, b in mem:
            p = b.find(pat)
            while p >= 0:
                yield at + p
                p = b.find(pat, p + 1)

    def texts(s):
        for a in find(s.encode("cp932") + b"\0"):
            yield a

    def flat(ty, row, at=0):
        """A row's (offset, kind, value)s."""
        for n, o, k, c in types[ty][1]:
            v = row[n]
            for i, x in enumerate(v if c else [v]):
                if k in types:
                    yield from flat(k, x, at + o)
                else:
                    yield at + o + i * (2 if k == "h" else 4), k, x

    def pack(k, x):
        if k == "h":
            return struct.pack("<h", x)
        if k == "i":
            return struct.pack("<i", x)
        if k == "f":
            return struct.pack("<f", x)
        if k == "c":
            return x.encode()[::-1] if isinstance(x, str) else struct.pack("<I", x)
        return None

    def same(a, k, x):
        if k == "s":
            p = rd(a, 4)
            return p is not None and text(struct.unpack("<I", p)[0]) == x
        if k == "?":
            p = rd(a, 4)
            return p is not None and (p != b"\0\0\0\0") == (x is not None)
        want = pack(k, x)
        return rd(a, len(want)) == want

    def rows_at(size, cells):
        """Every place the cells (offset, kind, value) all match."""
        runs, run = [], None
        for o, k, x in sorted(cells, key=lambda c: c[0]):
            b = pack(k, x)
            if b is None:
                continue
            if run and run[0] + len(run[1]) == o:
                run[1] += b
            else:
                run = [o, bytearray(b)]
                runs.append(run)
        runs.sort(key=lambda r: -min(len(set(r[1])), 24) * 1000 - len(r[1]))
        starts = set()
        named = next((c for c in cells if c[1] == "s" and c[2]), None)
        if runs and (len(set(runs[0][1])) > 4 or not named):
            starts = {a - runs[0][0] for a in find(bytes(runs[0][1]))}
        else:
            o, _, x = named
            for t in texts(x):
                starts |= {a - o for a in words.get(t, ())}
        return [a for a in sorted(starts) if a % 2 == 0 and all(same(a + o, k, x) for o, k, x in cells)]

    item_cats = "123456HAGBRDUXTE"
    out, places, bad = [], {}, []
    units = {}
    for unit, pattern, ty in UNITS:
        u = units.setdefault(unit, json.load(open(f"{base}/TEXT/{unit}.json", encoding="utf-8")))
        for name, v in u.items():
            if not re.fullmatch(pattern, name):
                continue
            count = len(v)
            if ty in types:
                size = types[ty][0]
                cells = [(i * size + o, k, x) for i, r in enumerate(v) for o, k, x in flat(ty, r)]
                at = rows_at(size * count, cells)
            elif ty == "text":
                at = rows_at(4 * count, [(i * 4, "s", x) for i, x in enumerate(v)])
            elif ty == "short":
                at = list(find(struct.pack("<%dh" % count, *v)))
            elif ty == "num":
                at = list(find(struct.pack("<%di" % count, *(int(str(x).split()[0]) for x in v))))
            elif ty == "item":
                at = list(find(struct.pack("<%di" % count, *(-1 if x is None else item_cats.index(x[0]) << 16 | int(x[1:4]) for x in v))))
            else:  # pointers: by the places their lists can be
                if ty == "names":
                    refs, step = v, 4
                elif ty == "scripts":
                    refs, step = [r["tbl"] for r in v], 8
                else:
                    refs, step = [r["list"] for s in v for r in s], 8
                def offsets(r):
                    n, _, k = (r or "").partition("[")
                    return [0] if not r else [p + 2 * int(k.rstrip("]") or 0) if k else p for p in places[(unit, n)]]
                wants = [set(offsets(r)) for r in refs]
                first = next(i for i, r in enumerate(refs) if r)
                at = []
                for w in wants[first]:
                    for a in words.get(w, ()):
                        a -= first * step
                        got = rd(a, step * len(refs))
                        if got and all(struct.unpack_from("<I", got, i * step)[0] in w2 for i, w2 in enumerate(wants)):
                            at.append(a)
                if len(at) == 1:  # ... which settles where those lists are
                    got = rd(at[0], step * len(refs))
                    for i, r in enumerate(refs):
                        if r and "[" not in r:
                            places[(unit, r)] = [struct.unpack_from("<I", got, i * step)[0]]
                if ty == "lists":
                    count = len(refs)
            places[(unit, name)] = at
            out.append((unit, name, ty, count))
    print("# Made by mmo/tools/gen_disc_tables.py: where the server's tables lie on the Quarantine disc")
    print("# (SLUS_205.64), and their rows' layouts. No contents: those are read from the admin's disc.")
    print("program %s %#x %#x %#x" % PROGRAM)
    print("overlay %s %#x" % OVERLAY[:2])
    for line in TYPES.strip().splitlines():
        print("type " + line)
    for unit, name, ty, count in out:
        at = places[(unit, name)]
        if len(at) != 1:
            if not at:
                bad.append(f"{unit}/{name} ({ty}, {count})")
                continue
            # (several places hold just the same: any of them will do)
        print(f"table {unit} {name} {ty} {at[0]:#x} {count}")
    if bad:
        sys.exit("not found: " + ", ".join(bad))


if __name__ == "__main__":
    main()
