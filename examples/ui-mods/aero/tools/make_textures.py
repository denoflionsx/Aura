#!/usr/bin/env python3
"""Draws ui/tex/*.png in pure Python: python3 tools/make_textures.py

Shapes and colours sampled from the game's screens: steel-teal windows, scanline tabs with slats,
the teal row cursor, the party panel's name tube, portrait ring, navy plates and black plates.
"""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "ui", "tex")
SS = 4  # samples per pixel, each way


def png(path, w, h, px):
    """px: a list of (r, g, b, a) 0-255, rows top first."""
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            r, g, b, a = px[y * w + x]
            raw += bytes((clamp(r), clamp(g), clamp(b), clamp(a)))

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


def clamp(v):
    return max(0, min(255, int(round(v))))


def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(len(a)))


def ramp(stops, t):
    """A colour from a list of (t, colour) stops."""
    for i in range(len(stops) - 1):
        t0, c0 = stops[i]
        t1, c1 = stops[i + 1]
        if t <= t1:
            return mix(c0, c1, (t - t0) / max(1e-6, t1 - t0))
    return stops[-1][1]


def over(dst, src):
    """src over dst, both (r, g, b, a) with a 0-255 (straight alpha)."""
    sa, da = src[3] / 255, dst[3] / 255
    oa = sa + da * (1 - sa)
    if oa <= 0:
        return (0, 0, 0, 0)
    rgb = [(src[i] * sa + dst[i] * da * (1 - sa)) / oa for i in range(3)]
    return (rgb[0], rgb[1], rgb[2], oa * 255)


def rounded_sd(x, y, w, h, r):
    """Signed distance from (x, y) to a rounded rectangle (0, 0)-(w, h), corner radius r."""
    qx = abs(x - w / 2) - (w / 2 - r)
    qy = abs(y - h / 2) - (h / 2 - r)
    ox, oy = max(qx, 0), max(qy, 0)
    return math.hypot(ox, oy) + min(max(qx, qy), 0) - r


def render(w, h, shade):
    """shade(x, y) -> (r, g, b, a) for a point (sub-pixel); averaged over SS*SS samples."""
    px = []
    for y in range(h):
        for x in range(w):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(SS):
                for sx in range(SS):
                    c = shade(x + (sx + 0.5) / SS, y + (sy + 0.5) / SS)
                    a = c[3] / 255
                    acc[0] += c[0] * a
                    acc[1] += c[1] * a
                    acc[2] += c[2] * a
                    acc[3] += a
            n = SS * SS
            if acc[3] > 0:
                px.append((acc[0] / acc[3], acc[1] / acc[3], acc[2] / acc[3], acc[3] / n * 255))
            else:
                px.append((0, 0, 0, 0))
    return px


# ---------------------------------------------------------------- the game's colours

BODY_TOP, BODY_BOTTOM = (22, 52, 66), (30, 57, 68)
EDGE_LIGHT = (99, 135, 158)    # the soft line along a window's top
EDGE_DARK = (4, 34, 53)        # its outline
SCAN_LIGHT, SCAN_DARK = (41, 69, 85), (20, 44, 57)
HEAD_LINE = (111, 148, 169)
CURSOR_FILL, CURSOR_EDGE = (20, 83, 93), (8, 155, 163)
PLATE, PLATE_BEVEL, PLATE_OUT = (10, 46, 67), (123, 159, 180), (2, 28, 44)
SLOT_RIM, SLOT_RIM_DARK = (68, 104, 125), (35, 70, 87)


def panel(w, h, r):
    def shade(x, y):
        d = rounded_sd(x, y, w, h, r)
        if d > 0:
            return (0, 0, 0, 0)
        c = mix(BODY_TOP, BODY_BOTTOM, y / h) + (222,)
        # The soft light line along the top (three pixels, brightest in the middle), as the game's.
        if 1.0 <= y < 4.0 and d < -1.0:
            k = 1 - abs(y - 2.5) / 1.5
            c = over(c, EDGE_LIGHT + (255 * (0.55 + 0.45 * k),))
        if d > -1.0:
            c = EDGE_DARK + (240,)
        return c

    return render(w, h, shade)


def scanlines(x, y, top_line=True):
    c = (SCAN_LIGHT if int(y) % 2 == 0 else SCAN_DARK) + (238,)
    if top_line and 1.0 <= y < 4.0:
        k = 1 - abs(y - 2.5) / 1.5
        c = over(c, HEAD_LINE + (255 * (0.5 + 0.5 * k),))
    return c


def tab(w, h, slant):
    # Rounded at the top left, its right end slanted down to the right (the Items window's tab).
    def shade(x, y):
        right = w - slant + slant * (y / h)  # (the slant: wider at the bottom)
        if x > right or rounded_sd(x, y, w + 20, h + 20, 6) > 0:
            return (0, 0, 0, 0)
        c = scanlines(x, y)
        if right - x < 1.2 or x < 1.0:
            c = EDGE_DARK + (230,)
        return c

    return render(w, h, shade)


def slats(w, h, n=4):
    # Slanted bars, each a light top and a darker body (the marks beside the Items tab).
    pitch = w / n

    def shade(x, y):
        xs = x - (h - y) * 0.35  # (leaning right)
        k = xs % pitch
        if k > pitch * 0.55 or xs < 0:
            return (0, 0, 0, 0)
        c = mix((60, 110, 135), (14, 46, 64), y / h) + (235,)
        if y < 2.5:
            c = HEAD_LINE + (255,)
        if k < 0.9 or k > pitch * 0.55 - 0.9:
            c = EDGE_DARK + (230,)
        return c

    return render(w, h, shade)


def cursor(w, h, r):
    def shade(x, y):
        d = rounded_sd(x, y, w, h, r)
        if d > 0:
            return (0, 0, 0, 0)
        c = CURSOR_FILL + (225,)
        if d > -1.3:
            c = CURSOR_EDGE + (255,)
        return c

    return render(w, h, shade)


def plate(w, h, r, fill=PLATE, bevel=PLATE_BEVEL):
    def shade(x, y):
        d = rounded_sd(x, y, w, h, r)
        if d > 0:
            return (0, 0, 0, 0)
        c = mix(fill, tuple(v * 0.75 for v in fill), y / h) + (238,)
        if -2.4 < d <= -1.0:  # the steel bevel: bright along the top and left, dim along the bottom
            lit = 1.0 if y < h * 0.5 else 0.35
            c = over(c, bevel + (220 * lit,))
        if d > -1.0:
            c = PLATE_OUT + (245,)
        return c

    return render(w, h, shade)


def slot(w, h, r):
    def shade(x, y):
        d = rounded_sd(x, y, w, h, r)
        if d > 0:
            return (0, 0, 0, 0)
        c = (0, 0, 0, 232)
        if d > -2.2:
            c = mix(SLOT_RIM, SLOT_RIM_DARK, y / h) + (255,)
        if d > -0.9:
            c = PLATE_OUT + (240,)
        return c

    return render(w, h, shade)


def namebar(w, h, r):
    # The name's tube: a vertical ramp sampled from the game's panel, square at the left (it grows
    # out of the portrait's ring), rounded at the right.
    stops = [(0.0, (1, 46, 74)), (0.12, (1, 58, 95)), (0.2, (3, 105, 153)), (0.28, (61, 174, 237)),
             (0.34, (132, 212, 254)), (0.42, (88, 199, 251)), (0.5, (11, 132, 193)), (0.62, (0, 120, 160)),
             (0.8, (0, 150, 178)), (0.92, (0, 118, 126)), (1.0, (0, 92, 100))]

    def shade(x, y):
        # (a rectangle whose right end is a half circle)
        if x > w - r:
            if math.hypot(x - (w - r), y - h / 2) > r:
                return (0, 0, 0, 0)
        c = ramp(stops, y / h) + (245,)
        edge = math.hypot(x - (w - r), y - h / 2) if x > w - r else min(y, h - y)
        if (x > w - r and edge > r - 1.1) or (x <= w - r and edge < 1.0):
            c = (1, 34, 55, 245)
        return c

    return render(w, h, shade)


def ring(size, width):
    c0 = size / 2
    outer, inner = size / 2 - 0.5, size / 2 - 0.5 - width

    def shade(x, y):
        d = math.hypot(x - c0, y - c0)
        if d > outer or d < inner - 1.5:
            return (0, 0, 0, 0)
        if d < inner:  # a thin dark line inside the ring, against the picture
            return (1, 24, 39, 220)
        u = (d - inner) / width
        # Lit from the top left, as the game's portrait frame is: navy, a steel band, a dark rim.
        ang = math.atan2(y - c0, x - c0)
        light = 0.5 + 0.5 * math.cos(ang + math.pi * 0.75)
        c = mix((1, 46, 74), (8, 62, 87), light) + (250,)
        if 0.2 < u < 0.45:
            c = over(c, mix(PLATE_BEVEL, (180, 220, 240), light) + (200,))
        if u > 0.88:
            c = (1, 24, 39, 250)
        return c

    return render(size, size, shade)


def orb(size, grey=False):
    c0 = size / 2
    r = size / 2 - 0.5

    def shade(x, y):
        d = math.hypot(x - c0, y - c0)
        if d > r:
            return (0, 0, 0, 0)
        t = (y - (c0 - r)) / (2 * r)
        if grey:
            v = 235 - 120 * t
            c = (v, v, v, 245)
        else:
            c = mix((70, 170, 215), (4, 50, 90), t) + (240,)
        rb = math.hypot((x - c0) / (r * 0.8), (y - (c0 + r * 0.55)) / (r * 0.45))
        if rb < 1:
            c = over(c, (255, 255, 255, 80 * (1 - rb)) if grey else (110, 220, 250, 100 * (1 - rb)))
        gx, gy = (x - c0) / (r * 0.72), (y - (c0 - r * 0.42)) / (r * 0.5)
        g = math.hypot(gx, gy)
        if g < 1:
            c = over(c, (255, 255, 255, 170 * (1 - g) ** 0.7))
        if d > r - 1.3:
            c = over(c, (1, 34, 55, 240) if not grey else (240, 240, 240, 220))
        return c

    return render(size, size, shade)


def glow(size):
    c0 = size / 2

    def shade(x, y):
        d = math.hypot(x - c0, y - c0) / c0
        if d >= 1:
            return (0, 0, 0, 0)
        return (255, 255, 255, 255 * (1 - d) ** 2)

    return render(size, size, shade)


def main():
    os.makedirs(OUT, exist_ok=True)
    out = [
        ("panel.png", 64, 64, panel(64, 64, 6)),
        ("tab.png", 96, 24, tab(96, 24, 20)),
        ("slats.png", 32, 24, slats(32, 24)),
        ("cursor.png", 32, 24, cursor(32, 24, 3)),
        ("plate.png", 32, 24, plate(32, 24, 4)),
        ("plate_hot.png", 32, 24, plate(32, 24, 4, fill=(20, 83, 103), bevel=(160, 210, 230))),
        ("slot.png", 32, 24, slot(32, 24, 4)),
        ("namebar.png", 96, 32, namebar(96, 32, 16)),
        ("ring.png", 256, 256, ring(256, 20)),
        ("orb.png", 64, 64, orb(64)),
        ("bubble.png", 64, 64, orb(64, grey=True)),
        ("glow.png", 64, 64, glow(64)),
    ]
    for name, w, h, px in out:
        png(os.path.join(OUT, name), w, h, px)
        print("wrote", name, w, "x", h)


if __name__ == "__main__":
    main()
