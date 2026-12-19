#!/usr/bin/env python3
"""The title screen's logo: makes port/ps2/title_logo.inc from tools/title_logo.png.

    python3 tools/make_title_logo.py [--preview OUT.png]

tools/title_logo.png (RGBA) is by sabrielkytori: black and rust letters with a soft shadow. The
letters are made white, as the game's own title logos are; the shadow, and DOT in its hexagon, stay
dark. The result is four times the game's logo texture (512x256, the logo in its top-left 320x167),
its bottom row first as the game uploads it, kept as a grey + alpha PNG that port/ps2/tex_replace.cpp
decodes. --preview also writes it upright, over the title screen's orange.

A larger tools/title_logo.png of the same shape gives a sharper logo: only run this again.
"""
import math
import operator
import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCALE = 4
TEX_W, TEX_H = 512 * SCALE, 256 * SCALE
AREA_W, AREA_H = 320 * SCALE, 167 * SCALE  # (what the title's model shows of the texture)
LEFT, TOP, WIDTH = 30 * SCALE, 16 * SCALE, 261 * SCALE  # where the game's logos' letters are


def read_rgba(path):
    d = open(path, "rb").read()
    at, idat = 8, b""
    while at < len(d):
        n, tag = struct.unpack(">I4s", d[at : at + 8])
        if tag == b"IHDR":
            w, h, depth, kind, _, _, interlace = struct.unpack(">IIBBBBB", d[at + 8 : at + 21])
            if (depth, kind, interlace) != (8, 6, 0):
                sys.exit(path + ": save it as RGBA, 8 bits a channel, not interlaced")
        elif tag == b"IDAT":
            idat += d[at + 8 : at + 8 + n]
        at += 12 + n
    raw, rows, prev = zlib.decompress(idat), [], bytes(w * 4)
    for y in range(h):
        f = raw[y * (w * 4 + 1)]
        row = bytearray(raw[y * (w * 4 + 1) + 1 : (y + 1) * (w * 4 + 1)])
        for i in range(len(row)):
            a, b, c = (row[i - 4] if i >= 4 else 0), prev[i], (prev[i - 4] if i >= 4 else 0)
            if f == 1:
                row[i] = (row[i] + a) & 255
            elif f == 2:
                row[i] = (row[i] + b) & 255
            elif f == 3:
                row[i] = (row[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                row[i] = (row[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(row))
        prev = rows[-1]
    return w, h, rows


def png(w, h, channels, rows):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    head = struct.pack(">IIBBBBB", w, h, 8, {2: 4, 3: 2}[channels], 0, 0, 0)
    body = zlib.compress(b"".join(b"\0" + bytes(r) for r in rows), 9)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", body) + chunk(b"IEND", b"")


def clamp(v):
    return 0.0 if v < 0.0 else 1.0 if v > 1.0 else v


def taps(n_out, n_in, step):
    """For each output pixel, the four source pixels and their Catmull-Rom weights."""
    out = []
    for i in range(n_out):
        u = (i + 0.5) * step - 0.5
        b = int(u // 1)
        t = u - b
        ws = (((-0.5 * t + 1) * t - 0.5) * t, (1.5 * t - 2.5) * t * t + 1, ((-1.5 * t + 2) * t + 0.5) * t, (0.5 * t - 0.5) * t * t)
        out.append([(min(max(b - 1 + k, 0), n_in - 1), ws[k]) for k in range(4)])
    return out


SHADOW_DOWN, SHADOW_BLUR, SHADOW = 4, 1.5, 0.364  # the drawing's shadow, measured: pixels, sigma, strength


def shadow(ink, scale=1.0):
    """The letters' soft shadow, as the drawing has it (its alpha under nothing else)."""
    h, w = len(ink), len(ink[0])
    s = SHADOW_BLUR * scale
    reach, down = int(3 * s) + 1, round(SHADOW_DOWN * scale)
    ks = [math.exp(-i * i / (2 * s * s)) for i in range(-reach, reach + 1)]
    ks = [k / sum(ks) for k in ks]
    flat = [0.0] * w
    wide = [[sum(map(operator.mul, ks, line[x : x + len(ks)])) for x in range(w)] for line in ([0.0] * reach + r + [0.0] * reach for r in ink)]
    at = [wide[y] if 0 <= y < h else flat for y in range(-down - reach, h - down + reach)]
    return [[SHADOW * sum(map(operator.mul, ks, col)) for col in zip(*at[y : y + len(ks)])] for y in range(h)]


def enlarge(plane, xs, ys):
    wide = [[sum(row[i] * k for i, k in t) for t in xs] for row in plane]
    return [[sum(wide[j][x] * k for j, k in t) for x in range(len(xs))] for t in ys]


def main():
    w, h, rows = read_rgba(os.path.join(ROOT, "tools/title_logo.png"))
    alpha, light = [], []
    for r in rows:
        px = [r[i : i + 4] for i in range(0, w * 4, 4)]
        alpha.append([p[3] / 255 for p in px])
        light.append([clamp((255 - min(p[:3])) / 190) if p[3] > 100 else 1.0 for p in px])  # 0: DOT's white
    ink = [[clamp((a - SHADOW) / (1 - SHADOW)) for a in r] for r in alpha]
    for _ in range(3):  # the letters without their shadow: each guess gives a closer shadow
        ink = [[clamp((a - s) / (1 - s)) for a, s in zip(ar, sr)] for ar, sr in zip(alpha, shadow(ink))]
    solid = [(x, y) for y in range(h) for x in range(w) if ink[y][x] > 0.5]
    x0, x1 = min(x for x, _ in solid), max(x for x, _ in solid) + 1
    y0, y1 = min(y for _, y in solid), max(y for _, y in solid) + 1
    k = WIDTH / (x1 - x0)
    if TOP + (y1 - y0) * k > AREA_H:
        sys.exit("the logo is too tall for the title's")
    ow, oh = int(w * k), int(h * k)
    xs, ys = taps(ow, w, 1 / k), taps(oh, h, 1 / k)
    crisp = max(1.0, k * 0.6)  # (enlarged edges made nearly as narrow as drawn ones)
    ink, light = ([[clamp((v - 0.5) * crisp + 0.5) for v in r] for r in enlarge(p, xs, ys)] for p in (ink, light))
    shade = shadow(ink, k)
    ox, oy = LEFT - round(x0 * k), TOP - round(y0 * k)
    out = [bytearray(TEX_W * 2) for _ in range(TEX_H)]
    for y in range(oh):
        ty = y + oy
        if not 0 <= ty < AREA_H:
            continue
        row = out[ty]
        for x in range(ow):
            tx = x + ox
            if not 0 <= tx < AREA_W:
                continue
            i, l = ink[y][x], light[y][x]
            a = i + (1 - i) * shade[y][x]
            if a > 0.004:
                row[tx * 2] = round(255 * i * l / a)
                row[tx * 2 + 1] = round(255 * a)
    data = png(TEX_W, TEX_H, 2, out[::-1])
    lines = ["// Made by tools/make_title_logo.py from tools/title_logo.png: the title screen's logo, a PNG."]
    lines += ["static const unsigned char kTitleLogoPng[] = {"]
    lines += ["    " + ",".join(map(str, data[i : i + 32])) + "," for i in range(0, len(data), 32)]
    lines += ["};"]
    with open(os.path.join(ROOT, "port/ps2/title_logo.inc"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("%d bytes, letters %dx%d" % (len(data), round((x1 - x0) * k), round((y1 - y0) * k)))
    if len(sys.argv) == 3 and sys.argv[1] == "--preview":
        rgb = []
        for r in out[:AREA_H]:
            line = bytearray()
            for x in range(AREA_W):
                v, a = r[x * 2], r[x * 2 + 1] / 255
                line += bytes(round(v * a + c * (1 - a)) for c in (214, 130, 10))
            rgb.append(line)
        with open(sys.argv[2], "wb") as f:
            f.write(png(AREA_W, AREA_H, 3, rgb))


if __name__ == "__main__":
    main()
