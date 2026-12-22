#!/usr/bin/env python3
"""The holiday decorations: makes port/ps2/holiday_set.inc, CCS files of Aura's own.

    python3 tools/make_holiday_set.py IMOQ_EXECUTABLE

Nothing of the game's is in it. The models come from port/holiday/NAME.glb: one mesh, +Y up and
facing +Z, in the game's units, its texture coordinates on multiples of 1/256, with one square PNG
inside. The Vulkan renderer draws that PNG (the build puts the .glb files in the executable;
port/ps2/holiday_props.inc says where in them it is), the others a 256 x 256 copy of 256 colours.
The snowflakes are made here. It is all written as an unpacked CCS folder and packed by the
executable's --pack. game/src/source/holiday.cpp places the models. The towns' are one file, the hat of the
spirits of the Springs of Myst another (they are met in fields): red for Monsieur, green for Grandpa.
Aura's, in her cutscenes, is a third. Run it again after changing a .glb.
"""
import gzip
import json
import math
import os
import random
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WALL = 0xE00FEF  # a collision triangle's attribute: the town's own walls'


def wall(r, h, sides=8):
    """Something solid: an upright prism's sides."""
    p = [(r * math.cos(2 * math.pi * k / sides), r * math.sin(2 * math.pi * k / sides)) for k in range(sides)]
    out = []
    for k in range(sides):
        (x0, y0), (x1, y1) = p[k], p[(k + 1) % sides]
        a = 2 * math.pi * (k + 0.5) / sides
        n = [round(math.cos(a), 5), round(math.sin(a), 5), 0.0]
        for t in (((x0, y0, 0), (x1, y1, 0), (x1, y1, h)), ((x1, y1, h), (x0, y0, h), (x0, y0, 0))):
            out.append({"vertices": [[float(round(v, 3)) for v in q] for q in t], "extra": [n, n, n]})
    return out


class Prop:
    """port/holiday/NAME.glb; solid: the radius and height that stop the player; scale: the model's
    units per 4096 of the world's (fewer: a finer grid); size: the world's units in one of the .glb's."""
    def __init__(self, name, solid=None, second=None, scale=1024.0, size=1.0):
        self.scale = scale
        d = open(os.path.join(ROOT, "port/holiday", name + ".glb"), "rb").read()
        head = struct.unpack_from("<I", d, 12)[0]
        g, base = json.loads(d[20:20 + head]), 20 + head + 8
        views, (part,) = g["bufferViews"], g["meshes"][0]["primitives"]
        if len(g["meshes"]) != 1 or any(k in n for n in g["nodes"] for k in ("matrix", "translation", "rotation", "scale")):
            sys.exit(f"{name}.glb: one mesh, its node not moved")

        def read(i):
            a = g["accessors"][i]
            v = views[a["bufferView"]]
            kind, n = {5123: "H", 5125: "I", 5126: "f"}[a["componentType"]], {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
            step = v.get("byteStride") or n * struct.calcsize(kind)
            at = base + v.get("byteOffset", 0) + a.get("byteOffset", 0)
            return [struct.unpack_from(f"<{n}{kind}", d, at + k * step) for k in range(a["count"])]
        at = part["attributes"]
        pos, normal, uv = read(at["POSITION"]), read(at["NORMAL"]), read(at["TEXCOORD_0"])
        order = [i[0] for i in read(part["indices"])] if "indices" in part else range(len(pos))
        up = lambda p: (p[0], -p[2], p[1])
        self.tris = [[(tuple(size * c for c in up(pos[i])), up(normal[i]), uv[i]) for i in order[k:k + 3]] for k in range(0, len(order), 3)]
        view = views[g["images"][0]["bufferView"]]
        self.at, self.size = base + view.get("byteOffset", 0), view["byteLength"]
        px = reduced(d[self.at:self.at + self.size], name)
        self.small, self.second = indexed(px), indexed((second or corrupted)(px, name))
        self.walls = wall(*solid) if solid else []

    @staticmethod
    def key(small):
        """port/ps2/tex_dump.cpp's, of a small texture (uploaded bottom row first)."""
        m, idx = 2**64 - 1, b"".join(small[0][::-1])
        a, b = 0xCBF29CE484222325 ^ (8 << 40 | 256 << 20 | 256), 0x9E3779B97F4A7C15
        for (v,) in struct.iter_unpack("<Q", idx):
            a, b = ((a ^ v) * 0x100000001B3) & m, ((b + v) * 0xFF51AFD7ED558CCD) & m
            b ^= b >> 31
        return a ^ (b >> 17) ^ ((b << 9) & m)


def reduced(data, name):
    """A PNG's 256 x 256 pixels, top first."""
    at, idat = 8, b""
    while at < len(data):
        n, tag = struct.unpack_from(">I4s", data, at)
        if tag == b"IHDR":
            w, h, depth, kind, _, _, lace = struct.unpack_from(">IIBBBBB", data, at + 8)
        elif tag == b"IDAT":
            idat += data[at + 8:at + 8 + n]
        at += 12 + n
    if depth != 8 or kind not in (2, 6) or lace or w != h or w not in (256, 512, 1024, 2048):
        sys.exit(f"{name}.glb: its texture must be a square 8-bit RGB PNG of 256 to 2048, not interlaced")
    bpp, raw, rows, last = 3 if kind == 2 else 4, zlib.decompress(idat), [], bytearray(w * (3 if kind == 2 else 4))
    for y in range(h):
        f, row = raw[y * (w * bpp + 1)], bytearray(raw[y * (w * bpp + 1) + 1:(y + 1) * (w * bpp + 1)])
        for i in range(len(row)):
            a, b, c = row[i - bpp] if i >= bpp else 0, last[i], last[i - bpp] if i >= bpp else 0
            if f == 1:
                row[i] = (row[i] + a) & 255
            elif f == 2:
                row[i] = (row[i] + b) & 255
            elif f == 3:
                row[i] = (row[i] + (a + b) // 2) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                row[i] = (row[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(row)
        last = row
    s = w // 256
    return [tuple(sum(rows[y * s + j][(x * s + i) * bpp + k] for j in range(s) for i in range(s)) // (s * s) for k in range(3)) for y in range(256) for x in range(256)]


# 0 to F, 3 x 5.
GLYPHS = [0o75557, 0o26227, 0o71747, 0o71717, 0o55711, 0o74717, 0o74757, 0o71122, 0o75757, 0o75717, 0o25755, 0o65656, 0o34443, 0o65556, 0o74647, 0o74644]


def glyph(n, x, y):
    return GLYPHS[n] >> (3 * (4 - y)) >> (2 - x) & 1


def corrupted(px, name):
    """As the crisis towns are: turned blue-green, code burning through. (port/ps2/holiday_textures.cpp
    does the same to the full-size texture, and knows the burns by their colour: more than 170 red,
    little blue, which nothing else here has.)"""
    out = [(0.60 * r + 0.05 * g, 0.92 * g + 0.10 * b, 8 + 0.75 * b + 0.30 * g) for r, g, b in px]
    rnd = random.Random("burns of " + name)
    for n in range(15):
        cx, cy, size = rnd.randrange(256), rnd.randrange(256), rnd.choice((6, 7, 8, 9, 14, 17))
        turn, long, wave = rnd.random() * 3.14, 1 + 0.5 * rnd.random(), [rnd.random() * 6.28 for _ in range(3)]
        text = [[rnd.randrange(16) for _ in range(16)] for _ in range(12)]
        for dy in range(-32, 33):
            for dx in range(-32, 33):
                u, v = (dx * math.cos(turn) + dy * math.sin(turn)) / long, -dx * math.sin(turn) + dy * math.cos(turn)
                a = math.atan2(v, u)
                d = math.hypot(u, v) - size * (1 + 0.16 * math.sin(3 * a + wave[0]) + 0.10 * math.sin(5 * a + wave[1]) + 0.07 * math.sin(9 * a + wave[2]))
                if d > 3.5:
                    continue
                at = (cy + dy) % 256 * 256 + (cx + dx) % 256
                if d > -1.5:  # charred
                    k = min(1.0, (3.5 - d) / 3)
                    out[at] = tuple(p * (1 - k) + c * k for p, c in zip(out[at], (22, 9, 5)))
                    continue
                col, row = dx + 32, dy + 32
                if col % 4 < 3 and row % 6 < 5 and glyph(text[row // 6][col // 4 % 16], col % 4, row % 6):
                    out[at] = (255, 232, 64)
                else:
                    k = min(1.0, -d / size)
                    out[at] = (190 + 55 * k, 40 + 60 * k, 8 + 12 * k)
    return [tuple(min(255, round(c)) for c in p) for p in out]


def green(px, name):
    """Red cloth turned green, all else as it is. (port/ps2/holiday_textures.cpp does the same to the
    full-size texture.)"""
    out = []
    for r, g, b in px:
        k = min(1.0, max(0.0, (r - max(g, b)) / max(r, 1) * 3 - 0.6))
        out.append(tuple(round(p + (q - p) * k) for p, q in zip((r, g, b), (0.12 * r + 0.3 * g, 0.5 * r + 0.3 * g, 0.16 * r + 0.5 * b))))
    return out


def indexed(px):
    """256 x 256 pixels in 256 colours: rows of indices (top first), the palette."""
    count = {}
    for p in px:
        count[p] = count.get(p, 0) + 1
    boxes = [list(count)]  # (median cut)
    spread = lambda box: max((max(p[k] for p in box) - min(p[k] for p in box), k) for k in range(3))
    sized = [(spread(boxes[0]), boxes[0])]
    while len(sized) < 256 and max(sized, key=lambda q: q[0])[0][0] > 0:
        i = max(range(len(sized)), key=lambda q: sized[q][0])
        (_, k), box = sized.pop(i)
        box.sort(key=lambda p: p[k])
        half, n = sum(count[p] for p in box) / 2, 0
        cut = 1
        for cut in range(1, len(box)):
            n += count[box[cut - 1]]
            if n >= half:
                break
        sized += [(spread(b), b) for b in (box[:cut], box[cut:])]
    palette, of = [], {}
    for i, (_, box) in enumerate(sized):
        n = sum(count[p] for p in box)
        palette.append(tuple(round(sum(p[k] * count[p] for p in box) / n) for k in range(3)))
        of.update((p, i) for p in box)
    palette += [(0, 0, 0)] * (256 - len(palette))
    return [bytes(of[p] for p in px[y * 256:(y + 1) * 256]) for y in range(256)], palette


# Where each prop's small texture and palette go in texture memory: where every root town's own groups
# of textures take turns. (Each is uploaded just before its model is drawn: two can share a place.)
PLACES = {"snowman": (960, 0, 896, 480), "snowbeast": (960, 0, 896, 480), "tree": (960, 256, 912, 480), "bigtree": (960, 512, 896, 496), "wreath": (896, 768, 912, 496),
          "lights": (960, 256, 912, 480), "post": (896, 768, 912, 496),
          "hat": (896, 0, 896, 432),  # (where his own is)
          "aurahat": (896, 0, 896, 432)}  # (where every texture of her scenes takes turns)

MODELS = {
    "tree": Prop("tree", (62, 340)),
    "bigtree": Prop("bigtree", (136, 860)),
    "wreath": Prop("wreath"),
    "lights": Prop("lights"),
    "post": Prop("post", (46, 780)),
    "snowman": Prop("snowman", (46, 190)),
    "snowbeast": Prop("snowbeast", (80, 190)),
}
HAT = {"hat": Prop("hat", second=green)}
AURAHAT = {"aurahat": Prop("aurahat", scale=16.0, size=0.1)}
EVERY = MODELS | HAT | AURAHAT


def texture():
    """64 x 64: a soft white flake and a six-armed one above, glowing digits below (the crisis towns')."""
    rows = []
    for y in range(64):
        row = bytearray()
        for x in range(64):
            if y >= 32:
                gx, gy = x % 16 // 4, (y - 32) % 32 // 5 - 1
                lit = gx < 3 and 0 <= gy < 5 and glyph((0x0, 0x1, 0xE, 0x6)[x // 16], gx, gy)
                row.append(255 if lit else 128 + 14 * (gx < 4 and 0 <= gy < 5))
                continue
            dx, dy = (x % 32) - 15.5, y - 15.5
            d = math.hypot(dx, dy) / 15.5
            soft = max(0.0, 1 - d) ** 1.1
            if x >= 32:
                a = math.atan2(dy, dx)
                arm = abs(d * 15.5 * math.sin(((a + math.pi / 6) % (math.pi / 3)) - math.pi / 6))
                soft = max(max(0.0, 1 - arm / 2.2) * (d < 0.95), max(0.0, 1 - d * 2.2))
            row.append(int(127 * min(1.0, soft)))
        rows.append(bytes(row))
    return png(rows, [(255, 255, 255)] * 128 + [(255, 96, 12)] * 128, bytes(min(255, i % 128 * 255 // 127) for i in range(256)))


def png(rows, palette, alpha):
    c = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return (b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 3, 0, 0, 0)) + c(b"PLTE", b"".join(bytes(p) for p in palette))
            + c(b"tRNS", alpha) + c(b"IDAT", zlib.compress(b"".join(b"\0" + r for r in rows))) + c(b"IEND", b""))


def write(folder, models, second, snow):
    os.makedirs(folder + "/models")
    os.makedirs(folder + "/textures")
    os.makedirs(folder + "/collisions")
    names = [""]

    def obj(name):
        names.append({"name": name, "file": 1})
        return len(names) - 1
    body = []
    uploads = []
    if snow:
        open(folder + "/textures/TEX_holiday.png", "wb").write(texture())
        clut, tex = obj("CLT_holiday"), obj("TEX_holiday")
        uploads += [{"type": "Clut", "clut": clut, "blit": 0, "flag": 1, "cpsm": 0, "x": 928, "y": 496},
                    {"type": "Texture", "words": 1081, "texture": tex, "clut": clut, "blit": 0, "flag": 1, "psm": 19, "aref": 112, "x": 960, "y": 768, "images": [{"image": "textures/TEX_holiday.png"}]}]
    for name, m in models.items():
        node, model, palette, own, skin = (obj(kind + name) for kind in ("OBJ_", "MDL_", "CLT_", "TEX_", "MAT_"))
        part = obj(f"MDL_{name}_0")  # (as the game's files: reading the model empties this entry, so naming the object would lose its chunk)
        v = []
        k = 4096 / m.scale
        x, y, cx, cy = PLACES[name]
        open(f"{folder}/textures/TEX_{name}.png", "wb").write(png(*(m.second if second else m.small), b"\xff" * 256))
        uploads += [{"type": "Clut", "clut": palette, "blit": 0, "flag": 1, "cpsm": 0, "x": cx, "y": cy},
                    {"type": "Texture", "words": 16441, "texture": own, "clut": palette, "blit": 0, "flag": 1, "psm": 19, "aref": 112, "x": x, "y": y, "images": [{"image": f"textures/TEX_{name}.png"}]}]
        body.append({"type": "Material", "material": skin, "texture": own, "alpha": 1.0, "crop_u": 0, "crop_v": 0, "name": "MAT_" + name})
        for t in m.tris:
            for i, (p, n, uv) in enumerate(t):  # (each triangle its own strip, as the game's: the third ends it)
                v.append([round(x * k) for x in p] + [int(x * 63) for x in n] + [0 if i == 2 else 1, 128, 128, 128, 128, round(uv[0] * 256), round((1 - uv[1]) * 256)])
        json.dump({"model": model, "scale": m.scale, "kind": 0, "flags": 0, "depth_offset": 0, "reserved": 112,
                   "parts": [{"parent": part, "material": skin, "vertices": v}]}, open(f"{folder}/models/MDL_{name}.json", "w"))
        body += [{"type": "Obj", "object": node, "parent": 0, "model": model, "shadow": 0, "name": "OBJ_" + name}, {"type": "Model", "data": f"models/MDL_{name}.json"}]
        if m.walls:
            hit = obj("HIT_" + name)
            json.dump({"hit": hit, "parent": model, "padding": 0, "groups": [{"attribute": WALL, "triangles": m.walls}]}, open(f"{folder}/collisions/HIT_{name}.json", "w"))
            body.append({"type": "Hit", "data": f"collisions/HIT_{name}.json"})
        print(f"{name}: {len(m.tris)} triangles")
    for i in range(4 if snow else 0):
        e = obj(f"EFF_flake{i}")
        body.append({"type": "Eff", "fields": {"effect": e, "texture": tex, "flags": 1, "depth_offset": 0, "alpha_reference": 0, "padding": 0, "x0": -5.0, "y0": -5.0, "x1": 5.0, "y1": 5.0,
                                               "width": 2048, "height": 2048, "patterns": [{"u": 2048 * (i % 2), "v": 2048 if i < 2 else 0, "transparency": 4096, "padding": 0}]}})
    chunks = [{"type": "Header", "name": "holiday", "version": 256, "frames": 0, "scenes": [0]}, {"type": "Index", "files": ["", " holiday"], "objects": names}, {"type": "Setup", "tag": 0}] + body
    # In texture memory they go where the town's own groups of textures take turns.
    chunks += [*uploads, {"type": "Frame", "v": [1], "stream": [{"frame": 4294967295}]}]
    json.dump({"chunks": chunks}, open(folder + "/ccs.json", "w"))


def packed(models, second=False, snow=False):
    """The models' CCS file; second: with their other textures."""
    with tempfile.TemporaryDirectory() as t:
        write(t + "/src/DATA/DATA.BIN/town/HOLIDAY.CCS", models, second, snow)
        json.dump({"categories": [{"name": "town", "files": [{"name": "HOLIDAY.CCS"}]}]}, open(t + "/src/DATA/DATA.BIN.json", "w"))
        r = subprocess.run([os.path.abspath(sys.argv[1]), "--pack", t + "/src", t + "/out"], cwd=t, capture_output=True, text=True)
        found = [os.path.join(d, f) for d, _, fs in os.walk(t + "/out") for f in fs if f.lower() == "holiday.ccs"]
        if not found:
            sys.exit(f"--pack made no holiday.ccs:\n{r.stdout}{r.stderr}")
        data = open(found[0], "rb").read()
    if data[:2] == b"\x1f\x8b":
        data = gzip.decompress(data)
    return data


def patch(data, other):
    """What a set with its second textures differs in, in runs (where, how long, the bytes), read by
    port/ps2/holiday_set.cpp."""
    if len(data) != len(other):
        sys.exit("a set's second textures aren't laid out as its first")
    out, i = b"", 0
    while i < len(data):
        if data[i:i + 4096] == other[i:i + 4096]:
            i += 4096
            continue
        j = i
        while j < len(data) and data[j:j + 4096] != other[j:j + 4096]:
            j = min(j + 4096, len(data))
        out += struct.pack("<II", i, j - i) + other[i:j]
        i = j
    return out


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    data, hat = packed(MODELS, False, True), packed(HAT)
    lines = ["// Made by tools/make_holiday_set.py: the towns' holiday decorations, a CCS file (all Aura's own), zlib.",
             "// Then what the crisis towns' differs in: runs of where, how long (4 bytes each), and the bytes.",
             "// Then Monsieur's hat, a CCS file of its own, what Grandpa's differs in, and Aura's hat."]
    for name, what in (("Set", data), ("Crisis", patch(data, packed(MODELS, True, True))), ("Hat", hat), ("GreenHat", patch(hat, packed(HAT, True))), ("AuraHat", packed(AURAHAT))):
        z = zlib.compress(what, 9)
        lines += [f"constexpr unsigned int kHoliday{name}Size = {len(what)};", f"const unsigned char kHoliday{name}[{len(z)}] = {{"]
        lines += ["    " + ", ".join(f"{b}" for b in z[i:i + 32]) + "," for i in range(0, len(z), 32)] + ["};"]
        print(f"{name}: {len(what)} bytes, {len(z)} packed")
    with open(os.path.join(ROOT, "port/ps2/holiday_set.inc"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    lines = ["// Made by tools/make_holiday_set.py: each .glb in port/holiday, its texture's key (tex_dump.h),", "// the crisis towns' (the hat: Grandpa's), and where in the file its full-size PNG is."]
    lines += [f"extern const unsigned char imoq_holiday_{n}[]; // (the build's, from port/holiday/{n}.glb)" for n in EVERY]
    lines += ["constexpr struct {", "    unsigned long long key, second;", "    const unsigned char* glb;", "    unsigned int at, size;", "} kHolidayProps[] = {"]
    lines += [f"    {{ 0x{m.key(m.small):016x}ull, 0x{m.key(m.second):016x}ull, imoq_holiday_{n}, {m.at}, {m.size} }}," for n, m in EVERY.items()]
    with open(os.path.join(ROOT, "port/ps2/holiday_props.inc"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n};\n")


main()
