#!/usr/bin/env python3
"""Obsidian's graphics: every PNG in ../ui/icons, drawn here (pure Python, no libraries).

    python3 tools/make_icons.py            (from the mod's folder)

Shapes are drawn on a canvas four times the icon's size and averaged down, for smooth edges.
Change a colour or a shape here and run it again: the mod reads whatever is in ui/icons.
"""
import math
import os
import struct
import zlib

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ui", "icons")
SS = 4  # supersampling


def hexc(v, a=1.0):
    return ((v >> 16 & 255) / 255, (v >> 8 & 255) / 255, (v & 255) / 255, a)


def mix(c1, c2, t):
    return tuple(c1[i] + (c2[i] - c1[i]) * t for i in range(4))


class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.W, self.H = w * SS, h * SS
        self.px = [[0.0, 0.0, 0.0, 0.0] for _ in range(self.W * self.H)]

    # Shapes take coordinates in icon units (0..w); paint is a colour or a function (u, v) -> colour
    # of the point in 0..1 of the icon.
    def _blend(self, i, c):
        d = self.px[i]
        a = c[3]
        if a <= 0:
            return
        oa = a + d[3] * (1 - a)
        if oa <= 0:
            return
        for k in range(3):
            d[k] = (c[k] * a + d[k] * d[3] * (1 - a)) / oa
        d[3] = oa

    def _fill(self, inside, box, paint):
        x0, y0, x1, y1 = box
        X0 = max(0, int(x0 * SS)); Y0 = max(0, int(y0 * SS))
        X1 = min(self.W, int(math.ceil(x1 * SS)) + 1); Y1 = min(self.H, int(math.ceil(y1 * SS)) + 1)
        fn = callable(paint)
        for Y in range(Y0, Y1):
            y = (Y + 0.5) / SS
            for X in range(X0, X1):
                x = (X + 0.5) / SS
                if inside(x, y):
                    self._blend(Y * self.W + X, paint(x / self.w, y / self.h) if fn else paint)

    def poly(self, pts, paint):
        xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
        n = len(pts)

        def inside(x, y):
            c = False
            j = n - 1
            for i in range(n):
                xi, yi = pts[i]; xj, yj = pts[j]
                if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi + 1e-12) + xi:
                    c = not c
                j = i
            return c
        self._fill(inside, (min(xs), min(ys), max(xs), max(ys)), paint)

    def circle(self, cx, cy, r, paint):
        self._fill(lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r, (cx - r, cy - r, cx + r, cy + r), paint)

    def ring(self, cx, cy, r0, r1, paint):
        self._fill(lambda x, y: r0 * r0 <= (x - cx) ** 2 + (y - cy) ** 2 <= r1 * r1, (cx - r1, cy - r1, cx + r1, cy + r1), paint)

    def rrect(self, x0, y0, x1, y1, r, paint):
        def inside(x, y):
            if x < x0 or x > x1 or y < y0 or y > y1:
                return False
            cx = min(max(x, x0 + r), x1 - r); cy = min(max(y, y0 + r), y1 - r)
            return (x - cx) ** 2 + (y - cy) ** 2 <= r * r
        self._fill(inside, (x0, y0, x1, y1), paint)

    def line(self, x0, y0, x1, y1, width, paint):
        dx, dy = x1 - x0, y1 - y0
        L = math.hypot(dx, dy) or 1
        nx, ny = -dy / L * width / 2, dx / L * width / 2
        self.poly([(x0 + nx, y0 + ny), (x1 + nx, y1 + ny), (x1 - nx, y1 - ny), (x0 - nx, y0 - ny)], paint)
        self.circle(x0, y0, width / 2, paint)
        self.circle(x1, y1, width / 2, paint)

    def polyline(self, pts, width, paint):
        for a, b in zip(pts, pts[1:]):
            self.line(a[0], a[1], b[0], b[1], width, paint)

    def rgba(self):
        """The picture, averaged down from the supersampled canvas: rows of RGBA bytes."""
        rows = []
        for y in range(self.h):
            row = bytearray()
            for x in range(self.w):
                acc = [0.0, 0.0, 0.0, 0.0]
                for sy in range(SS):
                    for sx in range(SS):
                        p = self.px[(y * SS + sy) * self.W + x * SS + sx]
                        acc[0] += p[0] * p[3]; acc[1] += p[1] * p[3]; acc[2] += p[2] * p[3]; acc[3] += p[3]
                a = acc[3] / (SS * SS)
                rgb = [acc[k] / acc[3] for k in range(3)] if acc[3] > 0 else [0, 0, 0]
                row += bytes(int(max(0, min(1, v)) * 255 + 0.5) for v in (*rgb, a))
            rows.append(bytes(row))
        return rows

    def save(self, name):
        write_png(name, self.w, self.h, self.rgba())


def write_png(name, w, h, rows):
    raw = b"".join(b"\0" + r for r in rows)

    def chunk(t, b):
        return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    path = os.path.join(OUT, name + ".png")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)
    print("wrote", os.path.relpath(path, os.path.join(OUT, "..")))


# The icons go into one atlas (ui/icons/atlas.png) and a table of where each is (ui/00_atlas.lua):
# each image a mod draws takes one of the overlay's texture slots, and there are 128 for everyone.
ATLAS = []


def write_atlas():
    pad = 2
    W = 512
    x = y = shelf = 0
    places = []
    for name, cv in sorted(ATLAS, key=lambda e: (-e[1].h, e[0])):
        if x + cv.w + pad > W:
            x, y, shelf = 0, y + shelf, 0
        places.append((name, cv, x + pad // 2, y + pad // 2))
        x += cv.w + pad
        shelf = max(shelf, cv.h + pad)
    H = 1
    while H < y + shelf:
        H *= 2
    rows = [bytearray(W * 4) for _ in range(H)]
    lua = ["-- Generated by tools/make_icons.py: where each icon is in icons/atlas.png (u0, v0, u1, v1).",
           "Atlas = {"]
    for name, cv, px, py in places:
        for r, line in enumerate(cv.rgba()):
            rows[py + r][px * 4:(px + cv.w) * 4] = line
        lua.append(f'  {name} = {{ {px / W:.6f}, {py / H:.6f}, {(px + cv.w) / W:.6f}, {(py + cv.h) / H:.6f} }},')
    lua.append("}")
    write_png("atlas", W, H, [bytes(r) for r in rows])
    with open(os.path.join(OUT, "..", "00_atlas.lua"), "w") as f:
        f.write("\n".join(lua) + "\n")
    print("wrote 00_atlas.lua")


# ---- glyphs: in a 64-unit box ----

def rot(pts, ang, cx=32, cy=32):
    c, s = math.cos(ang), math.sin(ang)
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in pts]


def sword(cv, ang, paint, length=46, width=7, cx=32, cy=32, pivot=None):
    top = cy - length / 2
    blade = [(cx - width / 2, cy + 6), (cx - width / 2, top + 8), (cx, top), (cx + width / 2, top + 8), (cx + width / 2, cy + 6)]
    guard = [(cx - 11, cy + 6), (cx + 11, cy + 6), (cx + 11, cy + 10), (cx - 11, cy + 10)]
    grip = [(cx - 2.5, cy + 10), (cx + 2.5, cy + 10), (cx + 2.5, cy + 20), (cx - 2.5, cy + 20)]
    ox, oy = pivot or (cx, cy)
    for part in (blade, guard, grip):
        cv.poly(rot(part, ang, ox, oy), paint)
    px, py = rot([(cx, cy + 22)], ang, ox, oy)[0]
    cv.circle(px, py, 3.5, paint)


def glyph_crossed(cv, p, width=7):
    """Two swords crossed a third of the way down their blades, hilts low."""
    sword(cv, -0.72, p, length=46, width=width, cx=32, cy=28, pivot=(32, 20))
    sword(cv, 0.72, p, length=46, width=width, cx=32, cy=28, pivot=(32, 20))


def glyph_twin(cv, p):
    glyph_crossed(cv, p, width=5)


def glyph_blade(cv, p):
    sword(cv, 0.0, p, length=48, width=8)


def glyph_heavy(cv, p):
    sword(cv, 0.0, p, length=50, width=14)


def glyph_axe(cv, p):
    cv.line(36, 10, 26, 56, 5, p)
    head = []
    for i in range(0, 13):
        a = -1.2 + 2.4 * i / 12
        head.append((36 + 20 * math.cos(a) * -1, 20 + 13 * math.sin(a)))
    cv.poly([(34, 12), (34, 30)] + list(reversed(head)), p)


def glyph_spear(cv, p):
    cv.line(32, 20, 32, 58, 4.5, p)
    cv.poly([(32, 4), (40, 20), (32, 26), (24, 20)], p)
    cv.poly([(26, 26), (38, 26), (36, 29), (28, 29)], p)


def glyph_staff(cv, p):
    cv.line(32, 22, 32, 58, 4.5, p)
    cv.ring(32, 16, 8, 12, p)
    cv.circle(32, 16, 5, p)


def glyph_helm(cv, p):
    pts = [(32 + 20 * math.cos(math.pi + math.pi * i / 16), 34 + 22 * math.sin(math.pi + math.pi * i / 16)) for i in range(17)]
    cv.poly(pts + [(52, 48), (12, 48)], p)


def glyph_body(cv, p):
    cv.poly([(16, 12), (26, 10), (32, 18), (38, 10), (48, 12), (54, 22), (46, 26), (46, 54), (18, 54), (18, 26), (10, 22)], p)


def glyph_hand(cv, p):
    cv.rrect(18, 28, 46, 54, 5, p)
    for i, h in enumerate((16, 12, 13, 17)):
        x = 19 + i * 7
        cv.rrect(x, h, x + 5.5, 34, 2.5, p)
    cv.poly([(44, 34), (52, 26), (55, 29), (47, 40)], p)


def glyph_leg(cv, p):
    cv.poly([(22, 8), (40, 8), (40, 40), (54, 46), (54, 56), (22, 56)], p)


def glyph_potion(cv, p, liquid):
    cv.circle(32, 40, 16, p)
    cv.rrect(27, 10, 37, 28, 2, p)
    cv.circle(32, 41, 12, liquid)
    cv.rrect(25, 6, 39, 12, 2, p)


def glyph_scroll(cv, p):
    cv.rrect(14, 18, 50, 46, 2, p)
    cv.rrect(10, 14, 18, 50, 4, p)
    cv.rrect(46, 14, 54, 50, 4, p)


def glyph_book(cv, p):
    cv.poly([(12, 14), (31, 18), (31, 54), (12, 50)], p)
    cv.poly([(33, 18), (52, 14), (52, 50), (33, 54)], p)


def glyph_orb(cv, p):
    cv.circle(32, 32, 18, p)


def glyph_card(cv, p):
    cv.poly(rot([(20, 10), (44, 10), (44, 54), (20, 54)], 0.25), p)


def glyph_crystal(cv, p):
    cv.poly([(32, 6), (46, 24), (40, 56), (24, 56), (18, 24)], p)


def glyph_star(cv, p, n=5, r0=10, r1=24):
    pts = []
    for i in range(n * 2):
        a = -math.pi / 2 + math.pi * i / n
        r = r1 if i % 2 == 0 else r0
        pts.append((32 + r * math.cos(a), 32 + r * math.sin(a)))
    cv.poly(pts, p)


def glyph_plus(cv, p, w=12, l=40):
    cv.rrect(32 - w / 2, 32 - l / 2, 32 + w / 2, 32 + l / 2, 2, p)
    cv.rrect(32 - l / 2, 32 - w / 2, 32 + l / 2, 32 + w / 2, 2, p)


def glyph_arrow(cv, p, up=True):
    pts = [(32, 8), (52, 30), (40, 30), (40, 56), (24, 56), (24, 30), (12, 30)]
    if not up:
        pts = [(x, 64 - y) for x, y in pts]
    cv.poly(pts, p)


def glyph_drain(cv, p):
    cv.ring(32, 32, 14, 20, p)
    for i in range(3):
        a = -math.pi / 2 + i * 2 * math.pi / 3
        cx, cy = 32 + 17 * math.cos(a), 32 + 17 * math.sin(a)
        cv.poly(rot([(cx, cy - 8), (cx + 7, cy + 5), (cx - 7, cy + 5)], a + math.pi / 2, cx, cy), p)
    cv.circle(32, 32, 6, p)


def glyph_key(cv, p):
    cv.ring(22, 22, 6, 12, p)
    cv.line(30, 30, 52, 52, 6, p)
    cv.line(44, 44, 50, 38, 5, p)
    cv.line(50, 50, 56, 44, 5, p)


# ---- an icon: a framed square with a gradient, the glyph with a shadow ----

CREAM = hexc(0xf4ecd8)
SHADOW = (0, 0, 0, 0.55)


def icon(name, top, bottom, draw_glyph, size=64):
    cv = Canvas(size, size)
    s = size / 64
    t, b = hexc(top), hexc(bottom)
    cv.rrect(0, 0, size, size, 6 * s, hexc(0x0b0d10))
    cv.rrect(2 * s, 2 * s, size - 2 * s, size - 2 * s, 5 * s, lambda u, v: mix(t, b, v))
    cv.rrect(3 * s, 3 * s, size - 3 * s, size * 0.45, 4 * s, lambda u, v: (1, 1, 1, 0.13 * (1 - v / 0.45)))  # gloss
    glyph = GlyphCanvas(cv, s)
    draw_glyph(glyph.shadow(), SHADOW)
    draw_glyph(glyph, CREAM)
    ATLAS.append((name, cv))


class GlyphCanvas:
    """A canvas proxy: glyph coordinates (0..64) scaled to the icon, optionally offset for a shadow."""

    def __init__(self, cv, s, off=0.0):
        self.cv, self.s, self.off = cv, s, off

    def shadow(self):
        return GlyphCanvas(self.cv, self.s, 1.6)

    def _p(self, x, y):
        return (x * self.s + self.off, y * self.s + self.off)

    def poly(self, pts, p):
        self.cv.poly([self._p(*q) for q in pts], p)

    def circle(self, x, y, r, p):
        self.cv.circle(*self._p(x, y), r * self.s, p)

    def ring(self, x, y, r0, r1, p):
        self.cv.ring(*self._p(x, y), r0 * self.s, r1 * self.s, p)

    def rrect(self, x0, y0, x1, y1, r, p):
        a = self._p(x0, y0); b = self._p(x1, y1)
        self.cv.rrect(a[0], a[1], b[0], b[1], r * self.s, p)

    def line(self, x0, y0, x1, y1, w, p):
        a = self._p(x0, y0); b = self._p(x1, y1)
        self.cv.line(a[0], a[1], b[0], b[1], w * self.s, p)

    def polyline(self, pts, w, p):
        for a, b in zip(pts, pts[1:]):
            self.line(a[0], a[1], b[0], b[1], w, p)


def main():
    # Skills, by the skill menu's tab (character.skills[].kind).
    icon("skill_attack", 0xc0392b, 0x5a1410, glyph_crossed)
    icon("skill_magic", 0x8e44ad, 0x3a1450, glyph_star)
    icon("skill_recovery", 0x27ae60, 0x0d4a26, glyph_plus)
    icon("skill_strengthen", 0xd4a017, 0x6a4c06, lambda c, p: glyph_arrow(c, p, True))
    icon("skill_weaken", 0x4a6fa5, 0x1a2a48, lambda c, p: glyph_arrow(c, p, False))
    icon("skill_data_drain", 0x16a8b8, 0x07424a, glyph_drain)
    # Items, by category (0-5 the classes' weapons, 6-9 armour, 10-15 the rest).
    weapons = [glyph_twin, glyph_blade, glyph_heavy, glyph_axe, glyph_spear, glyph_staff]
    for i, g in enumerate(weapons):
        icon(f"item_{i}", 0x6a6f78, 0x262a30, g)
    icon("item_6", 0x7a6a50, 0x2e2618, glyph_helm)
    icon("item_7", 0x7a6a50, 0x2e2618, glyph_body)
    icon("item_8", 0x7a6a50, 0x2e2618, glyph_hand)
    icon("item_9", 0x7a6a50, 0x2e2618, glyph_leg)
    icon("item_10", 0x2e8b57, 0x0e3320, lambda c, p: glyph_potion(c, p, hexc(0xe0405a, 0.95) if p is CREAM else p))
    icon("item_11", 0xb5651d, 0x4a2408, glyph_scroll)
    icon("item_12", 0x3b5ba5, 0x142248, glyph_book)
    icon("item_13", 0x8e7cc3, 0x2e2450, lambda c, p: (glyph_star(c, p, n=4, r0=6, r1=26), c.circle(48, 16, 5, p), c.circle(16, 48, 3.5, p)))
    icon("item_14", 0xc8a040, 0x504010, glyph_card)
    icon("item_15", 0x9a2a4a, 0x3a0a1a, glyph_key)
    # The classes (unit frames): their weapons, small.
    for i, g in enumerate(weapons):
        icon(f"class_{i}", 0x30343c, 0x14161a, g, size=32)
    # The conditions (character.conditions), 32x32.
    cond = {
        "poison": (0x8e44ad, lambda c, p: (c.circle(32, 38, 14, p), c.poly([(32, 8), (45, 34), (19, 34)], p))),
        "paralysis": (0xd4c020, lambda c, p: c.poly([(36, 6), (16, 36), (30, 36), (24, 58), (48, 26), (34, 26), (40, 6)], p)),
        "sleep": (0x4a6fd8, lambda c, p: c.poly([(32 + 22 * math.cos(a), 32 + 22 * math.sin(a)) for a in [math.pi / 2 + math.pi * i / 16 for i in range(17)]] + [(32 + 14 * math.cos(a) + 8, 32 + 18 * math.sin(a)) for a in [math.pi * 1.5 - math.pi * i / 16 for i in range(17)]], p)),
        "confusion": (0xd860a8, lambda c, p: c.polyline([(32 + (4 + i * 1.1) * math.cos(i * 0.5), 32 + (4 + i * 1.1) * math.sin(i * 0.5)) for i in range(20)], 4, p)),
        "charm": (0xe070c0, lambda c, p: (c.circle(23, 26, 10, p), c.circle(41, 26, 10, p), c.poly([(14, 30), (50, 30), (32, 54)], p))),
        "curse": (0x704888, lambda c, p: (c.circle(32, 28, 16, p), c.rrect(22, 36, 42, 50, 3, p))),
        "speed": (0x30c0c8, lambda c, p: (c.polyline([(14, 14), (32, 32), (14, 50)], 7, p), c.polyline([(32, 14), (50, 32), (32, 50)], 7, p))),
        "regen_hp": (0x2ea04a, glyph_plus),
        "regen_sp": (0x2f7fd0, glyph_plus),
        "drain_hp": (0xc03838, lambda c, p: (c.poly([(14, 12), (28, 12), (21, 50)], p), c.poly([(36, 12), (50, 12), (43, 50)], p))),
        "drain_sp": (0x7838c0, lambda c, p: (c.poly([(14, 12), (28, 12), (21, 50)], p), c.poly([(36, 12), (50, 12), (43, 50)], p))),
        "invincible": (0xe8c048, lambda c, p: c.poly([(32, 6), (52, 14), (50, 36), (32, 58), (14, 36), (12, 14)], p)),
        "critical": (0xe86030, lambda c, p: (c.rrect(26, 8, 38, 40, 4, p), c.circle(32, 50, 6, p))),
        "dying": (0xe03030, lambda c, p: c.poly([(32, 8), (46, 34), (32, 56), (18, 34)], p)),
        "hold": (0x808890, lambda c, p: (c.ring(32, 24, 9, 15, p), c.rrect(16, 28, 48, 54, 4, p))),
        "dead": (0x505860, lambda c, p: (c.line(16, 16, 48, 48, 8, p), c.line(48, 16, 16, 48, 8, p))),
    }
    for name, (col, g) in cond.items():
        top = hexc(col)
        icon(f"cond_{name}", col, int(top[0] * 255 * 0.4) << 16 | int(top[1] * 255 * 0.4) << 8 | int(top[2] * 255 * 0.4), g, size=32)
    # The data texts.
    icon("data_gold", 0x3a3020, 0x18140c, lambda c, p: (c.circle(32, 32, 20, hexc(0xf0c040) if p is CREAM else p), c.ring(32, 32, 13, 16, hexc(0xa07818) if p is CREAM else p)), size=32)
    icon("data_infection", 0x2a3a20, 0x101808, lambda c, p: [c.line(32, 32, 32 + 22 * math.cos(i * math.pi / 4), 32 + 22 * math.sin(i * math.pi / 4), 4, hexc(0x60e050) if p is CREAM else p) for i in range(8)] + [c.circle(32, 32, 13, hexc(0x60e050) if p is CREAM else p)], size=32)
    icon("data_place", 0x203040, 0x0c1420, lambda c, p: (c.circle(32, 24, 14, p), c.poly([(19, 30), (45, 30), (32, 56)], p)), size=32)
    icon("data_battle", 0x402020, 0x180c0c, glyph_crossed, size=32)
    icon("data_bag", 0x3a3024, 0x161210, lambda c, p: (c.circle(32, 40, 18, p), c.poly([(22, 10), (42, 10), (37, 26), (27, 26)], p), c.rrect(20, 22, 44, 27, 2, p)), size=32)
    icon("data_party", 0x203040, 0x0c1420, lambda c, p: (c.circle(22, 22, 8, p), c.circle(42, 22, 8, p), c.rrect(10, 34, 34, 54, 8, p), c.rrect(30, 34, 54, 54, 8, p)), size=32)
    icon("data_clock", 0x283038, 0x101418, lambda c, p: (c.ring(32, 32, 18, 23, p), c.line(32, 32, 32, 18, 4, p), c.line(32, 32, 42, 38, 4, p)), size=32)

    # ---- interface pieces ----
    # An action slot's frame: dark, a bevelled edge (drawn under the icon), and its gloss (over it).
    cv = Canvas(64, 64)
    cv.rrect(0, 0, 64, 64, 6, hexc(0x050607))
    cv.rrect(2, 2, 62, 62, 5, lambda u, v: mix(hexc(0x2a2e36), hexc(0x14161a), v))
    cv.rrect(5, 5, 59, 59, 4, hexc(0x0c0e11))
    cv.save("ui_slot")
    cv = Canvas(64, 64)
    cv.rrect(4, 4, 60, 30, 4, lambda u, v: (1, 1, 1, 0.20 * max(0, 1 - v / 0.45)))
    cv.ring(32, 32, 0, 0, (0, 0, 0, 0))
    cv.save("ui_gloss")
    # A statusbar's sheen (tinted by the bar's colour, over it).
    cv = Canvas(128, 16)
    cv.rrect(0, 0, 128, 16, 0, lambda u, v: (1, 1, 1, 0.30 * (1 - v) ** 2 if v < 0.5 else 0.0))
    cv.rrect(0, 13, 128, 16, 0, (0, 0, 0, 0.25))
    cv.save("ui_bar")
    # A button's three states.
    for name, top, bottom, rim in (("ui_button", 0x2c313a, 0x181b20, 0x3c424c), ("ui_button_hover", 0x3a414c, 0x20242b, 0xc8a050), ("ui_button_down", 0x16181c, 0x22262c, 0xe0b860)):
        cv = Canvas(64, 24)
        cv.rrect(0, 0, 64, 24, 3, hexc(rim))
        cv.rrect(1, 1, 63, 23, 3, lambda u, v, t=hexc(top), b=hexc(bottom): mix(t, b, v))
        cv.save(name)
    # A panel's surface: near black with a faint top light.
    cv = Canvas(64, 64)
    cv.rrect(0, 0, 64, 64, 0, lambda u, v: mix(hexc(0x1a1d22, 0.94), hexc(0x0c0d10, 0.94), v))
    cv.save("ui_panel")
    # A soft glow (the target's, a drainable enemy's).
    cv = Canvas(64, 64)
    cv.circle(32, 32, 32, lambda u, v: (1, 1, 1, max(0.0, 1 - math.hypot(u - 0.5, v - 0.5) * 2) ** 2))
    cv.save("ui_glow")
    # The minimap's frame: corner brackets.
    cv = Canvas(128, 128)
    for (x, y, dx, dy) in ((0, 0, 1, 1), (128, 0, -1, 1), (0, 128, 1, -1), (128, 128, -1, -1)):
        cv.poly([(x, y), (x + dx * 28, y), (x + dx * 28, y + dy * 4), (x + dx * 4, y + dy * 4), (x + dx * 4, y + dy * 28), (x, y + dy * 28)], hexc(0xc8a050))
    cv.save("ui_map_frame")
    # The logo: a hexagon with an O.
    cv = Canvas(64, 64)
    cv.poly([(32 + 30 * math.cos(math.pi / 6 + i * math.pi / 3), 32 + 30 * math.sin(math.pi / 6 + i * math.pi / 3)) for i in range(6)], lambda u, v: mix(hexc(0xe0b860), hexc(0x8a6420), v))
    cv.poly([(32 + 26 * math.cos(math.pi / 6 + i * math.pi / 3), 32 + 26 * math.sin(math.pi / 6 + i * math.pi / 3)) for i in range(6)], hexc(0x101215))
    cv.ring(32, 32, 10, 17, lambda u, v: mix(hexc(0xf0d080), hexc(0xb08030), v))
    cv.save("ui_logo")
    write_atlas()


if __name__ == "__main__":
    main()
