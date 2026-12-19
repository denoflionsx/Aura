#!/usr/bin/env python3
"""Draw the Aura mark (site/favicon.svg) as the game's icons.

    python3 tools/make_aura_icon.py

Writes port/host/aura.ico (the Windows executable's and window's icon) and
port/host/aura_icon.inc (64x64 RGBA bytes: the window's icon elsewhere, host_sdl.cpp).
Both are committed; run this again after changing the mark here or in the site's favicon.
"""
import math
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ICO_SIZES = (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)
WINDOW_SIZE = 64
SAMPLES = 4  # per axis, per pixel

BACK = (0x1F, 0x0F, 0x04)
MARK = (0xFF, 0x99, 0x00)
# One of the six triangles in the favicon's 48x48 box, turned by 8 + 60k degrees about its middle.
TRIANGLE = ((24.0, 4.5), (33.2, 20.4), (15.4, 20.4))


def triangles():
    out = []
    for k in range(6):
        a = math.radians(8 + 60 * k)
        c, s = math.cos(a), math.sin(a)
        out.append([(24 + (x - 24) * c - (y - 24) * s, 24 + (x - 24) * s + (y - 24) * c) for x, y in TRIANGLE])
    return out


def inside(tri, x, y):
    (x0, y0), (x1, y1), (x2, y2) = tri
    d0 = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0)
    d1 = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1)
    d2 = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2)
    return (d0 >= 0 and d1 >= 0 and d2 >= 0) or (d0 <= 0 and d1 <= 0 and d2 <= 0)


def draw(size):
    """RGBA bytes, rows top down."""
    tris = triangles()
    out = bytearray()
    scale = 48.0 / size
    for py in range(size):
        for px in range(size):
            hits = 0
            for sy in range(SAMPLES):
                for sx in range(SAMPLES):
                    x = (px + (sx + 0.5) / SAMPLES) * scale
                    y = (py + (sy + 0.5) / SAMPLES) * scale
                    if any(inside(t, x, y) for t in tris):
                        hits += 1
            f = hits / (SAMPLES * SAMPLES)
            out += bytes(round(b + (m - b) * f) for b, m in zip(BACK, MARK)) + b"\xff"
    return bytes(out)


def png(size, rgba):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    rows = b"".join(b"\0" + rgba[y * size * 4 : (y + 1) * size * 4] for y in range(size))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def main():
    images = {size: draw(size) for size in sorted(set(ICO_SIZES) | {WINDOW_SIZE})}
    pngs = [png(size, images[size]) for size in ICO_SIZES]
    head = struct.pack("<HHH", 0, 1, len(pngs))
    offset = len(head) + 16 * len(pngs)
    entries = b""
    for size, data in zip(ICO_SIZES, pngs):
        entries += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    with open(os.path.join(ROOT, "port/host/aura.ico"), "wb") as f:
        f.write(head + entries + b"".join(pngs))
    rgba = images[WINDOW_SIZE]
    lines = ["// Made by tools/make_aura_icon.py: the Aura mark, %dx%d RGBA, rows top down." % (WINDOW_SIZE, WINDOW_SIZE),
             "static const int kAuraIconSize = %d;" % WINDOW_SIZE,
             "static const unsigned char kAuraIcon[] = {"]
    for i in range(0, len(rgba), 32):
        lines.append("    " + ",".join(str(b) for b in rgba[i : i + 32]) + ",")
    lines.append("};")
    with open(os.path.join(ROOT, "port/host/aura_icon.inc"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
