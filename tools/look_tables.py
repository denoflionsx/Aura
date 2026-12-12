#!/usr/bin/env python3
"""Builds port/game/body_looks.inc and body_faces.inc: which CLUT entries of each cast body
palette and each menu portrait are skin and hair (the rest are clothes), from areas marked on
the textures in tools/look_regions.py.

    tools/look_tables.py ISO OUTDIR             write the two tables, and OUTDIR/bodies.png and
                                                OUTDIR/faces.png: every texture beside itself with
                                                skin in red and hair in green, to check them
    tools/look_tables.py ISO OUTDIR --grid b N  OUTDIR/grid_bN.png: body N's texture, 3x, with a
                                                32-texel grid (yellow) and its marked areas
    tools/look_tables.py ISO OUTDIR --grid f N  the same for portrait N (16-texel grid)
    tools/look_tables.py ISO OUTDIR --export-paint FILE  the data tools/look_paint.html edits
    tools/look_tables.py ISO OUTDIR --marks FILE  use painted marks from FILE (default
                                                tools/look_marks.json, if present)
    tools/look_tables.py ISO OUTDIR --check b N  OUTDIR/check_bN.png: the grid and areas beside
                                                the resulting marks, 2x (f N: a portrait)

Textures come straight from the disc (tools/ccs_extract.py). Portraits are stored upside down;
their areas and pictures here are upright.

How an entry is classed (per texture; areas are lists of (x0, y0, x1, y1), end exclusive):
  - "skin" and "hair" are areas that are only skin or only hair. An entry is a candidate for one
    if it has a real presence there (3 texels, and mostly used in the marked areas or 1% of the
    area) and its colour is near the area's average.
  - "face" is mixed (skin, hair, eyes): an entry used mostly there and in the pure areas goes to
    whichever of skin and hair has the nearest candidate colour (skin wins ties within 1.5x), or
    stays clothes if neither is close.
  - "clothes" areas are trim, fur and the like that share colours with hair: an entry used there
    at least a fifth as much as in the hair area is not hair. (Skin is left alone: trim often
    shares skin tones that the arms and legs need.) "outfit" areas are clothes that bare skin shows
    through.
  - then remap() moves each area's stray texels to its own group (see there).
  - an entry in both pure areas goes to the one it is used more in.
"""
import os
import sys
import base64
import collections
import json

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ccs_extract  # noqa: E402
import look_dump  # noqa: E402
import look_regions  # noqa: E402

ROOT = os.path.join(HERE, "..")
BODY_FILES = ["CTU1BODY", "CBU3BODY", "CBU4BODY", "CBU2BODY", "CHB2BODY", "CLA1BODY", "CBU1BODY", "CTU3BODY", "CHA1BODY",
              "CWM3BODY", "CWM1BODY", "CTU2BODY", "CBU5BODY", "CLA2BODY", "CHA2BODY", "CHB1BODY", "CWM4BODY", "CWM2BODY"]
CAST = ["Kite", "Mia", "Orca", "Marlo", "Sanjuro", "Nuke Usagimaru", "Balmung", "Moonstone", "Piros", "Wiseman", "Elk",
        "Natsume", "Rachel", "Gardenia", "Terajima Ryoko", "BlackRose", "Mistral", "Helba"]


def unstore(stored):
    """Colours by texture index from a 256-entry CLUT in stored (CSM1) order."""
    cols = []
    for i in range(256):
        j = (i & 0xE7) | ((i & 8) << 1) | ((i & 16) >> 1)
        cols.append(tuple(stored[j * 4 : j * 4 + 3]))
    return cols


class Tex:
    def __init__(self, name, clut_name, w, h, idx, cols):
        self.name, self.clut_name, self.w, self.h, self.idx, self.cols = name, clut_name, w, h, idx, cols

    def at(self, x, y):
        return self.idx[y * self.w + x]


def load(iso, cat, fn, flip=False):
    names, texes, cluts = ccs_extract.parse(ccs_extract.read_ccs(iso, cat, fn))
    out = []
    for tid, t in texes.items():
        c = cluts.get(t["clut"])
        if not c or t["psm"] != 0x13 or c["n"] != 256:
            continue
        idx = t["levels"][0][: t["w"] * t["h"]]
        if flip:  # stored upside down: make it upright
            w = t["w"]
            idx = b"".join(idx[(t["h"] - 1 - y) * w : (t["h"] - y) * w] for y in range(t["h"]))
        out.append(Tex(names[tid], names[t["clut"]], t["w"], t["h"], idx, unstore(c["data"])))
    return out


# Painted texels (tools/look_paint.html -> tools/look_marks.json): one byte per texel, upright.
PAINT_CLOTHES, PAINT_SKIN, PAINT_HAIR = 1, 2, 3
MARKS = os.path.join(HERE, "look_marks.json")


def load_marks(path=MARKS):
    """{key: bytes} of painted texels ("body<n>", "face<n>"), from look_paint.html's file."""
    if not os.path.exists(path):
        return {}
    data = json.load(open(path))
    return {k: base64.b64decode(v) for k, v in data.get("marks", {}).items()}


REMAP_DIST = 32  # RGB distance a remapped texel may move
CIRCLE = (43, 50, 42)  # the portraits' picture (centre x, y, radius)
SAME_DIST = 10  # ... and still look the same
MERGE_DIST = 12  # entries this close in one group can become one


def dist(a, b):
    return sum((p - q) ** 2 for p, q in zip(a, b)) ** 0.5


def classify(tex, reg, circle=None):
    """(skin set, hair set) of texture indices for areas reg (look_regions.py)."""
    ps_r, ph_r, f_r, c_r = reg.get("skin", []), reg.get("hair", []), reg.get("face", []), reg.get("clothes", [])
    inr = lambda rs, x, y: any(a <= x < c and b <= y < e for a, b, c, e in rs)
    paint = reg.get("paint")
    tot, ps, ph, pf, fo, pc = (collections.Counter() for _ in range(6))
    for y in range(tex.h):
        for x in range(tex.w):
            if circle and not (paint and paint[y * tex.w + x]) and (x - circle[0]) ** 2 + (y - circle[1]) ** 2 >= circle[2] ** 2:
                continue  # a portrait's background
            i = tex.at(x, y)
            tot[i] += 1
            p = paint[y * tex.w + x] if paint else 0
            if p:  # painted (look_marks.json): as a pure area of its group
                s, h, f, c = p == PAINT_SKIN, p == PAINT_HAIR, False, p == PAINT_CLOTHES
            else:
                s, h, f = inr(ps_r, x, y), inr(ph_r, x, y), inr(f_r, x, y)
                c = inr(c_r, x, y) or inr(reg.get("outfit", []), x, y)
            ps[i] += s
            ph[i] += h
            pf[i] += s or h or f
            fo[i] += f and not (s or h)
            pc[i] += c
    area = lambda rs: sum((c - a) * (e - b) for a, b, c, e in rs) or 1
    near = lambda i: pf[i] * 2 >= tot[i]

    def mean(c):
        n = sum(c.values()) or 1
        return tuple(sum(tex.cols[i][k] * c[i] for i in c) / n for k in range(3))

    ms, mh = mean(ps), mean(ph)
    clothes = lambda i, p: pc[i] * 5 >= max(p, 1)
    S = {i for i in tot if ps[i] >= 3 and (near(i) or ps[i] >= 0.01 * area(ps_r) and ps[i] >= 0.05 * tot[i])
         and dist(tex.cols[i], ms) < 110}
    H = {i for i in tot if ph[i] >= 3 and ph[i] * 2 >= fo[i] and (near(i) or ph[i] >= 0.01 * area(ph_r) and ph[i] >= 0.25 * tot[i])
         and dist(tex.cols[i], mh) < 130 and not clothes(i, ph[i])}
    for i in S & H:  # in both pure areas: where it is used more
        (H if ps[i] >= ph[i] else S).discard(i)
    for i in [i for i in tot if near(i) and i not in S and i not in H]:
        ds = min((dist(tex.cols[i], tex.cols[j]) for j in S), default=1e9)
        dh = min((dist(tex.cols[i], tex.cols[j]) for j in H), default=1e9)
        if ds < 60 and ds <= 1.5 * dh:
            S.add(i)
        elif dh < 60 and not clothes(i, pf[i]):
            H.add(i)
    S.discard(255)
    H.discard(255)
    return S, H


def nearest_in(tex, group):
    """For each index, the index in group (a set) with the nearest colour."""
    return [min(group, key=lambda j: dist(tex.cols[i], tex.cols[j])) if group else i for i in range(256)]


def remap(tex, reg, S, H, circle=None):
    """Moves stray texels to an entry of their area's group: (new Tex, S, H, copies), where copies
    lists (new entry, entry whose colour it copies). The game applies the result as data
    (body_looks.inc / body_faces.inc: the changed texels and the copies).

    Per area: in clothes areas everything goes to clothes; in outfit areas hair goes to clothes, and
    so does skin unless it is part of a patch (5 of its 8 neighbours skin: bare skin shows through
    an outfit, skin-toned shading lines don't);
    in hair areas everything goes to hair; in skin areas hair goes to skin. A texel goes to the
    group's nearest entry if that is within SAME_DIST (no visible change); else to a new entry
    holding an exact copy of its colour, made in an unused entry or one freed by merging two
    near-identical entries of the same group; else to the nearest within REMAP_DIST; else stays."""
    S, H = set(S), set(H)
    cols = list(tex.cols)
    src = tex.idx
    w, h = tex.w, tex.h
    inr = lambda rs, x, y: any(a <= x < c and b <= y < e for a, b, c, e in rs)
    group = lambda i: 1 if i in S else 2 if i in H else 0

    def skin_patch(x, y):
        n = 0
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                if (dx or dy) and 0 <= x + dx < w and 0 <= y + dy < h and src[(y + dy) * w + x + dx] in S:
                    n += 1
        return n >= 5

    paint = reg.get("paint")
    want = {}  # texel -> group it should be in
    for y in range(h):
        for x in range(w):
            p = paint[y * w + x] if paint else 0
            if circle and not p and (x - circle[0]) ** 2 + (y - circle[1]) ** 2 >= circle[2] ** 2:
                continue  # a portrait's background
            i = src[y * w + x]
            g = None
            if p:  # painted: that group, whatever the areas say
                g = {PAINT_CLOTHES: 0, PAINT_SKIN: 1, PAINT_HAIR: 2}[p]
            elif inr(reg.get("clothes", []), x, y) and (i in H or i in S):
                g = 0
            elif inr(reg.get("outfit", []), x, y) and (i in H or (i in S and not skin_patch(x, y))):
                g = 0
            elif i not in H and inr(reg.get("hair", []), x, y):
                g = 2
            elif i in H and inr(reg.get("skin", []), x, y):
                g = 1
            if g is not None and g != group(i):
                want[y * w + x] = g

    members = lambda g: [j for j in range(255) if group(j) == g]
    nearest = {}
    for (i, g) in {(src[t], g) for t, g in want.items()}:
        m = members(g)
        nearest[(i, g)] = min(m, key=lambda j: dist(cols[i], cols[j])) if m else None
    need = sorted({(i, g) for (i, g), j in nearest.items() if j is None or dist(cols[i], cols[j]) > SAME_DIST},
                  key=lambda k: -sum(1 for t, g in want.items() if src[t] == k[0] and g == k[1]))

    # Free entries: unused ones, then ones freed by merging near-identical entries of one group.
    idx = bytearray(src)
    used = collections.Counter(idx)
    free = [j for j in range(255) if not used[j]]
    merges = []
    if len(free) < len(need):
        pairs = sorted((dist(cols[a], cols[b]), a, b) for a in range(255) for b in range(255)
                       if a != b and used[a] and used[b] and group(a) == group(b) and dist(cols[a], cols[b]) <= MERGE_DIST)
        sources = {i for i, g in need} | {j for j in nearest.values() if j is not None}  # kept: copied, or a texel's target
        gone = set()
        for d, a, b in pairs:
            if len(free) >= len(need):
                break
            if a in gone or b in gone or a in sources:
                continue
            if used[a] > used[b]:  # keep the more used one
                continue
            for t in range(w * h):
                if idx[t] == a:
                    idx[t] = b
            gone.add(a)
            merges.append((a, b))
            free.append(a)
    copies = []
    made = {}
    for (i, g) in need:
        if not free:
            break
        f = free.pop(0)
        cols[f] = cols[i]
        (S if g == 1 else H if g == 2 else set()).add(f)
        S.discard(f) if g != 1 else None
        H.discard(f) if g != 2 else None
        copies.append((f, i))
        made[(i, g)] = f
    for t, g in want.items():
        i = src[t]
        if idx[t] != i:  # merged away meanwhile: follow the merge
            i2 = idx[t]
        else:
            i2 = i
        if (i, g) in made:
            idx[t] = made[(i, g)]
        else:
            j = nearest.get((i, g))
            if j is not None and dist(cols[i], cols[j]) < REMAP_DIST:
                idx[t] = j
            else:
                idx[t] = i2
    return Tex(tex.name, tex.clut_name, w, h, bytes(idx), cols), S, H, copies, merges


def unpainted(t, S, H, reg):
    """How many painted texels did not get their group (no free entry close enough)."""
    paint = reg.get("paint")
    if not paint:
        return 0
    want = {PAINT_CLOTHES: 0, PAINT_SKIN: 1, PAINT_HAIR: 2}
    return sum(1 for n, p in enumerate(paint) if p and want[p] != (1 if t.idx[n] in S else 2 if t.idx[n] in H else 0))


def diffs(tex, new, merges):
    """(texel, index) where new differs from tex with the merges applied."""
    base = bytearray(tex.idx)
    for a, b in merges:
        base = bytearray(b if v == a else v for v in base)
    return [(t, v) for t, (u, v) in enumerate(zip(base, new.idx)) if u != v]


def marked(tex, S, H):
    """Rows of the texture beside its marks (skin red, hair green, the rest dimmed)."""
    rows = []
    for y in range(tex.h):
        a, b = [], []
        for x in range(tex.w):
            i = tex.at(x, y)
            c = tex.cols[i]
            a += c
            b += (255, 80, 80) if i in S else (80, 255, 80) if i in H else tuple(v // 3 for v in c)
        rows.append(a + b)
    return rows


def sheet(path, items, per_row):
    """items: lists of rows, all the same size, laid out per_row across."""
    h, w = len(items[0]), len(items[0][0])
    out = []
    for r in range(0, len(items), per_row):
        group = items[r : r + per_row]
        for y in range(h):
            row = []
            for g in group:
                row += g[y]
            row += [0] * (w * (per_row - len(group)))
            out.append(row)
    look_dump.write_png(path, w // 3 * per_row, len(out), out)


def grid_rows(tex, reg, step, scale, marks=None):
    colours = {"skin": (255, 60, 60), "hair": (60, 255, 60), "face": (60, 160, 255), "clothes": (255, 255, 255), "outfit": (255, 160, 0)}
    out = []
    for Y in range(tex.h * scale):
        row = []
        y = Y // scale
        for X in range(tex.w * scale):
            x = X // scale
            i = tex.at(x, y)
            c = list(tex.cols[i])
            if marks:
                S, H = marks
                c = [255, 80, 80] if i in S else [80, 255, 80] if i in H else [v // 3 for v in c]
            if X % (step * scale) == 0 or Y % (step * scale) == 0:
                c = [255, 255, 0]
            for kind, rs in reg.items():
                for (a, b, e, f) in rs:
                    if a * scale <= X < e * scale and b * scale <= Y < f * scale and (X in (a * scale, e * scale - 1) or Y in (b * scale, f * scale - 1)):
                        c = list(colours[kind])
            row += c
        out.append(row)
    return out


def grid(path, tex, reg, step, scale=3):
    look_dump.write_png(path, tex.w * scale, tex.h * scale, grid_rows(tex, reg, step, scale))


def check(path, tex, reg, step, marks, scale=2):
    a, b = grid_rows(tex, reg, step, scale), grid_rows(tex, reg, step, scale, marks)
    look_dump.write_png(path, tex.w * scale * 2, tex.h * scale, [ra + rb for ra, rb in zip(a, b)])


def c_bytes(name, xs, sort=True, end=(0xFF,)):
    xs = (sorted(xs) if sort else list(xs)) + list(end)
    lines, cur = [], f"const unsigned char {name}[] = {{"
    for x in xs:
        t = f" {x},"
        if len(cur) + len(t) > 165:
            lines.append(cur)
            cur = "   "
        cur += t
    lines.append(cur[:-1] + " };")
    return "\n".join(lines)


def c_array(name, xs):
    return c_bytes(name, xs)


def edit_arrays(prefix, copies, merges, d):
    """The texture and palette edits as C arrays: <prefix>Merge (a, b pairs: texels a become b),
    <prefix>Copy (f, i pairs: entry f takes entry i's colour), both ended by 0xFF, and <prefix>Runs
    (runs of changed texels after the merges: offset low, offset high, count, indices...; ended by a
    zero count). Offsets are texel numbers in the stored texture."""
    runs = []
    k = 0
    while k < len(d):
        start = d[k][0]
        vals = [d[k][1]]
        while k + len(vals) < len(d) and d[k + len(vals)][0] == start + len(vals) and len(vals) < 255:
            vals.append(d[k + len(vals)][1])
        runs += [start & 0xFF, start >> 8, len(vals)] + vals
        k += len(vals)
    merge = [v for p in merges for v in p]
    copy = [v for p in copies for v in p]
    return [c_bytes(prefix + "Merge", merge, sort=False), c_bytes(prefix + "Copy", copy, sort=False),
            c_bytes(prefix + "Runs", runs, sort=False, end=(0, 0, 0))]


def export_paint(path, bodies, faces, body_reg, face_reg):
    """The data look_paint.html edits: for each portrait and cast body (not Kite's own: his lists
    are hand-made), its texels as the game will show them (palette, indices) and each texel's group
    now (0 clothes, 1 skin, 2 hair). Game data: keep it out of the repository."""
    out = []

    def add(key, title, tex, reg, circle=None):
        t, S, H, copies, merges = remap(tex, reg, *classify(tex, reg, circle), circle=circle)
        pal = bytes(v for c in t.cols for v in c)
        grp = bytes(1 if i in S else 2 if i in H else 0 for i in t.idx)
        out.append({"key": key, "title": title, "w": t.w, "h": t.h, "palette": base64.b64encode(pal).decode(),
                    "index": base64.b64encode(bytes(t.idx)).decode(), "group": base64.b64encode(grp).decode()})
        print(f"{key}: {title}")

    for f in range(19):
        add(f"face{f}", f"Portrait: {CAST[f] if f < 18 else 'Kite (other palette)'}", faces[f], face_reg(f), CIRCLE)
    for b in range(1, 18):
        add(f"body{b}", f"Body: {CAST[b]}", bodies[b], body_reg(b))
    json.dump({"version": 1, "textures": out}, open(path, "w"))


def main():
    args = sys.argv[1:]
    if len(args) < 2:
        raise SystemExit(__doc__)
    iso, out = args[0], args[1]
    os.makedirs(out, exist_ok=True)
    bodies = [load(iso, "spc", f + ".CCS")[0] for f in BODY_FILES]
    faces = load(iso, "menu", "XWIN_F00.CCS", flip=True)
    marks = load_marks(args[args.index("--marks") + 1] if "--marks" in args else MARKS)
    body_reg = lambda n: dict(look_regions.BODIES.get(n, {}), **({"paint": marks[f"body{n}"]} if f"body{n}" in marks else {}))
    face_reg = lambda n: dict(look_regions.FACES.get(n, {}), **({"paint": marks[f"face{n}"]} if f"face{n}" in marks else {}))
    if "--export-paint" in args:
        export_paint(args[args.index("--export-paint") + 1], bodies, faces, body_reg, face_reg)
        return
    if "--grid" in args:
        kind, n = args[args.index("--grid") + 1], int(args[args.index("--grid") + 2])
        if kind == "b":
            grid(os.path.join(out, f"grid_b{n}.png"), bodies[n], look_regions.BODIES.get(n, {}), 32)
        else:
            grid(os.path.join(out, f"grid_f{n}.png"), faces[n], look_regions.FACES.get(n, {}), 16)
        return
    if "--check" in args:
        kind, n = args[args.index("--check") + 1], int(args[args.index("--check") + 2])
        if kind == "b":
            reg = body_reg(n)
            t, S, H, copies, merges = remap(bodies[n], reg, *classify(bodies[n], reg))
            print(f"{len(copies)} copies, {len(merges)} merges, {len(diffs(bodies[n], t, merges))} texels changed besides")
            check(os.path.join(out, f"check_b{n}.png"), t, reg, 32, (S, H))
        else:
            reg = face_reg(n)
            t, S, H, copies, merges = remap(faces[n], reg, *classify(faces[n], reg, circle=CIRCLE), circle=CIRCLE)
            check(os.path.join(out, f"check_f{n}.png"), t, reg, 16, (S, H), scale=4)
        return

    # Bodies (Kite's own lists stay the hand-made ones in appearance.cpp)
    lines = ["// Generated by tools/look_tables.py from tools/look_regions.py: the skin and hair CLUT entries",
             "// of each cast member's body palette, by body id (port/game/body.cpp's kBodies). Entries are",
             "// CLUT indices as the textures store them.", ""]
    pics = []
    for b in range(18):
        if b:
            reg = body_reg(b)
            t, S, H, copies, merges = remap(bodies[b], reg, *classify(bodies[b], reg))
            d = diffs(bodies[b], t, merges)
            lines += [f"// {CAST[b]}", c_array(f"kBody{b}Skin", S), c_array(f"kBody{b}Hair", H)] + edit_arrays(f"kBody{b}", copies, merges, d)
        else:
            t, S, H, d = bodies[0], set(look_regions.KITE_SKIN), set(look_regions.KITE_HAIR), []
        pics.append(marked(t, S, H))
        miss = unpainted(t, S, H, body_reg(b)) if b else 0
        print(f"body {b:2} {CAST[b]:15} skin {len(S):3} hair {len(H):3}, {len(d)} texels changed" + (f", {miss} painted texel(s) not honoured" if miss else ""))
    lines += ["", "struct BodyLook {", "    const char* clut;          // the body palette's chunk name",
              "    const unsigned char* skin; // 0xFF-terminated", "    const unsigned char* hair;",
              "    const unsigned char* merge; // texture edits (tools/look_tables.py: edit_arrays); 0 for Kite",
              "    const unsigned char* copy;", "    const unsigned char* runs;", "};",
              "const BodyLook kBodyLooks[18] = {", '    { "CLT_ctu1body", kKiteSkin, kKiteHair, 0, 0, 0 },']
    lines += [f'    {{ "{bodies[b].clut_name}", kBody{b}Skin, kBody{b}Hair, kBody{b}Merge, kBody{b}Copy, kBody{b}Runs }},' for b in range(1, 18)]
    lines.append("};")
    open(os.path.join(ROOT, "port/game/body_looks.inc"), "w").write("\n".join(lines) + "\n")
    sheet(os.path.join(out, "bodies.png"), pics, 3)

    # Portraits
    lines = ["// Generated by tools/look_tables.py from tools/look_regions.py: the skin and hair CLUT entries",
             "// of each menu portrait (TEX_xwin_f<row> in xwin_f00; row 18 is Kite's other palette).",
             "// Indices as the textures store them.", ""]
    pics = []
    for f in range(19):
        reg = face_reg(f)
        t, S, H, copies, merges = remap(faces[f], reg, *classify(faces[f], reg, circle=CIRCLE), circle=CIRCLE)
        pics.append(marked(t, S, H))
        # Offsets in the stored (upside-down) texture
        d = [((faces[f].h - 1 - o // faces[f].w) * faces[f].w + o % faces[f].w, v) for o, v in diffs(faces[f], t, merges)]
        lines += [c_array(f"kFace{f}Skin", S), c_array(f"kFace{f}Hair", H)] + edit_arrays(f"kFace{f}", copies, merges, sorted(d))
        miss = unpainted(t, S, H, reg)
        print(f"face {f:2} skin {len(S):3} hair {len(H):3}, {len(d)} texels changed" + (f", {miss} painted texel(s) not honoured" if miss else ""))
    lines += ["", "struct FaceLook {", "    const unsigned char* skin;", "    const unsigned char* hair;", "    const unsigned char* merge;",
              "    const unsigned char* copy;", "    const unsigned char* runs;", "};", "const FaceLook kFaceLooks[19] = {"]
    lines += [f"    {{ kFace{f}Skin, kFace{f}Hair, kFace{f}Merge, kFace{f}Copy, kFace{f}Runs }}," for f in range(19)]
    lines.append("};")
    open(os.path.join(ROOT, "port/game/body_faces.inc"), "w").write("\n".join(lines) + "\n")
    sheet(os.path.join(out, "faces.png"), pics, 5)


if __name__ == "__main__":
    main()
