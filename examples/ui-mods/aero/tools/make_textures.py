#!/usr/bin/env python3
"""Generate Aero textures in ui/tex. No dependencies."""
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "ui", "tex")
SS = 2  # samples per pixel, each way


def png(path, image):
    """px: a list of (r, g, b, a) 0-255, rows top first."""
    w, h, px = image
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


def render(w, h, shade, scale=3):
    """shade(x, y) -> (r, g, b, a) for a point (sub-pixel); averaged over SS*SS samples."""
    w, h = w * scale, h * scale
    px = []
    for y in range(h):
        for x in range(w):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(SS):
                for sx in range(SS):
                    c = shade((x + (sx + 0.5) / SS) / scale, (y + (sy + 0.5) / SS) / scale)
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
    return w, h, px


# ---------------------------------------------------------------- the game's colours

BODY_TOP, BODY_BOTTOM = (11, 54, 82), (2, 21, 39)
EDGE_LIGHT = (164, 237, 255)    # the soft line along a window's top
EDGE_DARK = (4, 34, 53)        # its outline
SCAN_LIGHT, SCAN_DARK = (10, 158, 190), (0, 121, 158)
HEAD_LINE = (188, 254, 255)
CURSOR_FILL, CURSOR_EDGE = (0, 133, 161), (78, 247, 255)
PLATE, PLATE_BEVEL, PLATE_OUT = (6, 63, 94), (98, 188, 221), (2, 28, 44)
SLOT_RIM, SLOT_RIM_DARK = (68, 104, 125), (35, 70, 87)


def panel(w, h, r, header=False):
    def shade(x, y):
        d = rounded_sd(x, y, w, h, r)
        if d > 0:
            return (0, 0, 0, 0)
        if d > -1:
            return (1, 17, 31, 235)
        if d > -2:
            return mix(EDGE_LIGHT, (32, 118, 156), y / h) + (190,)
        c = mix(BODY_TOP, BODY_BOTTOM, y / h) + (226,)
        if header and y < 20:
            c = (33, 80, 104, 239) if int(y) % 2 else (8, 38, 58, 246)
            if y > 18.8:
                c = (106, 173, 202, 235)
        if y < 6:
            c = over(c, (167, 235, 255, 195 * max(0, 1 - abs(y - 3) / 3)))
        if y > h - 10:
            c = over(c, (43, 151, 200, 180 * max(0, 1 - abs(y - h + 4) / 6)))
        if d > -5:
            c = over(c, (8, 55, 85, 128 * (d + 5) / 3))
        return c

    return render(w, h, shade)


def scanlines(y):
    c = (SCAN_LIGHT if int(y) % 2 == 0 else SCAN_DARK) + (238,)
    if y < 11:
        c = over(c, (217, 255, 255, 100 - y * 6))
    if 1 <= y < 4:
        k = 1 - abs(y - 2.5) / 1.5
        c = over(c, HEAD_LINE + (255 * (0.5 + 0.5 * k),))
    return c


def tab(w, h, slant):
    def shade(x, y):
        right = w - slant + slant * (y / h)
        if x > right or rounded_sd(x, y, w + 20, h + 20, 6) > 0:
            return (0, 0, 0, 0)
        return EDGE_DARK + (230,) if right - x < 1.2 or x < 1 else scanlines(y)

    return render(w, h, shade)


def slats(w, h, n=4):
    # Slanted bars, each a light top and a darker body (the marks beside the Items tab).
    pitch = (w - h * 0.35) / (n - 0.45)

    def shade(x, y):
        xs = x - (h - y) * 0.35  # (leaning right)
        k = xs % pitch
        if k > pitch * 0.55 or xs < 0 or xs >= n * pitch:
            return (0, 0, 0, 0)
        c = mix((60, 110, 135), (14, 46, 64), y / h) + (235,)
        if y < 2.5:
            c = HEAD_LINE + (255,)
        if k < 0.9 or k > pitch * 0.55 - 0.9:
            c = EDGE_DARK + (230,)
        return c

    return render(w, h, shade)


def glass(fill, t):
    c = mix(fill, (0, 21, 47), t * 0.6) + (242,)
    if t < 0.45:
        return over(c, (199, 249, 255, 95 - 150 * t))
    return over(c, (0, 238, 244, 160 * (t - 0.45) ** 2))


def cursor(w, h, r):
    def shade(x, y):
        d = rounded_sd(x, y, w, h, r)
        if d > 0:
            return (0, 0, 0, 0)
        c = glass(CURSOR_FILL, y / h)
        if d > -1.3:
            c = CURSOR_EDGE + (255,)
        return c

    return render(w, h, shade)


def plate(w, h, r, fill=PLATE, bevel=PLATE_BEVEL):
    def shade(x, y):
        d = rounded_sd(x, y, w, h, r)
        if d > 0:
            return (0, 0, 0, 0)
        c = glass(fill, y / h)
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
        c = mix((1, 7, 14), (6, 31, 46), y / h) + (238,)
        if d > -2.2:
            c = mix(SLOT_RIM, SLOT_RIM_DARK, y / h) + (255,)
        if d > -0.9:
            c = PLATE_OUT + (240,)
        return c

    return render(w, h, shade)


def namebar():
    # The left end sweeps around the portrait at (48, 62).
    stops = [(0.0, (1, 46, 74)), (0.12, (1, 58, 95)), (0.2, (3, 105, 153)), (0.28, (61, 174, 237)),
             (0.34, (132, 212, 254)), (0.42, (88, 199, 251)), (0.5, (11, 132, 193)), (0.62, (0, 120, 160)),
             (0.8, (0, 150, 178)), (0.92, (0, 118, 126)), (1.0, (0, 92, 100))]

    def shade(x, y):
        top = 62 - math.hypot(min(x - 48, 0) * 62 / 48, y - 62)
        bottom = math.hypot(x - 48, y - 62) - 41
        if x >= 48:
            bottom = min(bottom, 27 - y)
        edge = min(top, bottom)
        if x > 240:
            edge = min(edge, -rounded_sd(x + 0.38 * y, y, 270, 27, 6))
        if edge < 0:
            return (0, 0, 0, 0)
        c = ramp(stops, top / (top + bottom))
        c = mix(EDGE_DARK, c, (edge - 0.9) / 0.8)
        return c + (250 * min(1, (62 - y) / 15),)

    return render(270, 62, shade, 4)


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
        c = mix((0, 33, 63), (9, 89, 118), light * u)
        if 0.15 < u < 0.59:
            strength = max(0, 1 - abs(u - 0.36) / 0.23)
            c = mix(c, mix((27, 150, 193), (199, 250, 255), light), strength ** 0.55)
        if u > 0.85:
            c = (1, 24, 39)
        return c + (250,)

    return render(size, size, shade, 2)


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


def map_title():
    # Drawn behind the map. The rim cuts the lower arc.
    def shade(x, y):
        u = abs(x - 80) / 80
        t = y - 72 * u ** 5
        if t < 0:
            return (0, 0, 0, 0)
        if t < 1.6:
            return EDGE_DARK + (250,)
        if t < 3.8:
            return mix(HEAD_LINE, (33, 138, 180), u) + (255,)
        c = mix((10, 109, 154), (1, 34, 58), min(t / 29, 1)) + (244,)
        return over(c, (138, 251, 255, max(0, 116 - t * 7))) if t < 15 else c

    return render(160, 72, shade, 4)


def buttons():
    # Round face, shoulder, stick, four directions and the whole D-pad.
    def shade(x, y):
        cell = int(x / 16)
        shoulder = cell in (1, 2)
        x = x - 32 if shoulder else x % 16 - 8
        y -= 6.5

        def edge(dy):
            if cell == 3:
                return math.hypot(x / 7, dy / 5.6) - 1
            if cell == 8:
                return min(max(abs(x) - 2.45, abs(dy) - 6.1), max(abs(x) - 7.4, abs(dy) - 2.15))
            if 4 <= cell <= 7:
                u, v = ((x, dy), (dy, x), (-x, dy), (-dy, x))[cell - 4]
                return max(u + abs(v) * 0.68 - 7.4, rounded_sd(x + 7, dy + 6, 14, 12, 2))
            return math.hypot(max(0, abs(x) - (8 if shoulder else 0)) / 7.6, dy / 6.1) - 1

        if edge(y) < 0:
            return mix((68, 68, 70), (48, 47, 50), (y + 6) / 12) + (255,)
        if cell == 3:
            if abs(x) < 2.6 and 0 < y < 7.8 or math.hypot(x / 5.2, (y - 7.1) / 2.1) < 1:
                return (36, 35, 39, 255)
        elif 0 <= y and edge(max(0, y - 3)) < 0:
            gleam = math.exp(-((x / (4 if shoulder else 2) + 1.32) ** 2))
            return mix((27, 26, 30), (167, 165, 166), gleam) + (255,)
        return (0, 0, 0, 0)

    return render(144, 16, shade, 4)


def main():
    os.makedirs(OUT, exist_ok=True)
    out = {
        "panel": panel(64, 64, 10),
        "frame": panel(64, 64, 9, header=True),
        "buttons": buttons(),
        "map_title": map_title(),
        "tab": tab(96, 24, 20),
        "slats": slats(38, 24),
        "cursor": cursor(32, 24, 3),
        "plate": plate(32, 24, 6),
        "plate_hot": plate(32, 24, 6, fill=(0, 114, 150), bevel=(152, 249, 252)),
        "slot": slot(32, 24, 4),
        "namebar": namebar(),
        "ring": ring(256, 20),
        "orb": orb(64),
        "bubble": orb(64, grey=True),
        "glow": glow(64),
    }
    for name, image in out.items():
        png(os.path.join(OUT, name + ".png"), image)
        print("wrote", name, image[0], "x", image[1])


if __name__ == "__main__":
    main()
