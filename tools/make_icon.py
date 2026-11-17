#!/usr/bin/env python3
"""Makes the executable's icon from the game: Kite's party portrait as a round badge.

    tools/make_icon.py ISO OUT.ico [OUT.png]

The portrait is the party panel's face of Kite (TEX_xwin_f00 in the menu category's
XWIN_F00.CCS, menu.cpp: menuFaceCcsList), read from the disc image as tools/ccs_extract.py
reads textures. It goes on a dark blue disc in a teal ring, like the panel's. OUT.ico holds
16 to 256 pixel PNG images; OUT.png the 256 pixel one. The art comes from the game, so the
icon is made at build time from your own disc image (CMake: IMOQ_ICON_ISO) and isn't kept in
the repository.
"""
import math
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ccs_extract  # noqa: E402

SIZE = 256
SIZES = (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)


def portrait(iso):
    """Kite's face as (w, h, rows of (r, g, b, a) floats 0-1), upright and cropped."""
    names, texes, cluts = ccs_extract.parse(ccs_extract.read_ccs(iso, "menu", "XWIN_F00.CCS"))
    for tid, t in texes.items():
        if names[tid] == "TEX_xwin_f00":
            break
    else:
        raise SystemExit("TEX_xwin_f00 not found in XWIN_F00.CCS")
    clut = cluts[t["clut"]]["data"]
    w, h, px = t["w"], t["h"], t["levels"][0]
    img = []
    for y in range(h):
        row = []
        for x in range(w):
            v = px[(h - 1 - y) * w + x]  # stored bottom up
            i = (v & 0xE7) | ((v & 8) << 1) | ((v & 16) >> 1)  # CSM1: index bits 3 and 4 swapped
            r, g, b, a = clut[i * 4 : i * 4 + 4]
            row.append((r / 255.0, g / 255.0, b / 255.0, min(1.0, a / 128.0)))  # PS2 alpha: 0x80 opaque
        img.append(row)
    ys = [y for y in range(h) if any(p[3] > 0 for p in img[y])]
    xs = [x for x in range(w) if any(img[y][x][3] > 0 for y in range(h))]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    return x1 - x0, y1 - y0, [row[x0:x1] for row in img[y0:y1]]


def sample(img, w, h, u, v):
    """Bilinear, premultiplied: (r, g, b, a) at texel coordinates u, v."""
    u, v = u - 0.5, v - 0.5
    x0, y0 = int(math.floor(u)), int(math.floor(v))
    fx, fy = u - x0, v - y0
    acc = [0.0, 0.0, 0.0, 0.0]
    for dy, wy in ((0, 1 - fy), (1, fy)):
        for dx, wx in ((0, 1 - fx), (1, fx)):
            x, y = x0 + dx, y0 + dy
            if 0 <= x < w and 0 <= y < h and wx * wy > 0:
                r, g, b, a = img[y][x]
                k = wx * wy
                acc[0] += r * a * k
                acc[1] += g * a * k
                acc[2] += b * a * k
                acc[3] += a * k
    return acc


def badge(face):
    """The 256 pixel icon: premultiplied (r, g, b, a) rows."""
    fw, fh, fimg = face
    c = SIZE / 2.0
    r_out, r_ring, r_in = 126.0, 117.0, 109.0
    scale = 2.0 * r_in * 0.97 / max(fw, fh)
    ox, oy = c - fw * scale / 2.0, c - fh * scale / 2.0 + 4.0
    n = 4  # subsamples per axis, for smooth edges
    out = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(n):
                for sx in range(n):
                    px, py = x + (sx + 0.5) / n, y + (sy + 0.5) / n
                    d = math.hypot(px - c, py - c)
                    if d > r_out:
                        continue
                    if d > r_ring + 1.5:  # the dark outer rim
                        col = (0.04, 0.10, 0.19)
                    elif d > r_in:  # the teal ring, lit from the top
                        lit = 0.75 + 0.25 * (c - py) / r_ring
                        col = (0.20 * lit, 0.66 * lit, 0.76 * lit)
                    else:  # the disc: lighter in the middle
                        t = d / r_in
                        col = (0.11 - 0.07 * t, 0.29 - 0.17 * t, 0.53 - 0.29 * t)
                    r, g, b = col
                    if d <= r_in:
                        f = sample(fimg, fw, fh, (px - ox) / scale, (py - oy) / scale)
                        r, g, b = f[0] + r * (1 - f[3]), f[1] + g * (1 - f[3]), f[2] + b * (1 - f[3])
                    acc[0] += r
                    acc[1] += g
                    acc[2] += b
                    acc[3] += 1.0
            k = 1.0 / (n * n)
            row.append((acc[0] * k, acc[1] * k, acc[2] * k, acc[3] * k))
        out.append(row)
    return out


def shrink(img, size):
    """Area average (premultiplied) down to size x size."""
    f = SIZE / size
    out = []
    for y in range(size):
        row = []
        y0, y1 = y * f, (y + 1) * f
        for x in range(size):
            x0, x1 = x * f, (x + 1) * f
            acc = [0.0, 0.0, 0.0, 0.0]
            area = 0.0
            for yy in range(int(y0), int(math.ceil(y1))):
                wy = min(y1, yy + 1) - max(y0, yy)
                for xx in range(int(x0), int(math.ceil(x1))):
                    wx = min(x1, xx + 1) - max(x0, xx)
                    p = img[yy][xx]
                    for k in range(4):
                        acc[k] += p[k] * wx * wy
                    area += wx * wy
            row.append(tuple(a / area for a in acc))
        out.append(row)
    return out


def png(img):
    size = len(img)
    raw = bytearray()
    for row in img:
        raw.append(0)
        for r, g, b, a in row:
            if a > 0:
                r, g, b = r / a, g / a, b / a  # unpremultiply
            raw += bytes(max(0, min(255, int(v * 255 + 0.5))) for v in (r, g, b, a))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def ico(images):
    """An .ico of PNG images (Windows Vista and later read them at every size)."""
    head = struct.pack("<HHH", 0, 1, len(images))
    entries, data = b"", b""
    offset = 6 + 16 * len(images)
    for size, blob in images:
        entries += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(blob), offset + len(data))
        data += blob
    return head + entries + data


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    big = badge(portrait(sys.argv[1]))
    images = [(s, png(big if s == SIZE else shrink(big, s))) for s in SIZES]
    open(sys.argv[2], "wb").write(ico(images))
    if len(sys.argv) > 3:
        open(sys.argv[3], "wb").write(images[-1][1])


if __name__ == "__main__":
    main()
