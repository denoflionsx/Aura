#!/usr/bin/env python3
"""Texture packs (docs/modernization.md: texture replacement): a region of a dumped texture as a
region replacement's template, named so the game finds it.

    tools/texture_region.py DUMP.png X Y W H PACK_DIR
    tools/texture_region.py --key DUMP.png

--dump-textures writes each texture once as <key>.png, its key a hash of its indices. Some textures
change in part while the rest stays (a page the game writes text into beside a font's glyphs), so
their key changes with them and a whole-texture replacement never matches. A region replacement
covers only a rectangle that stays the same: this crops it from a dump (an indexed PNG, its
palette kept) and writes it to PACK_DIR as

    r<texture w>x<texture h>b<4|8>_<x>_<y>_<w>x<h>_<the region's key>.png

Enlarge it (2x to 8x, keeping it indexed to keep the game's recolours, or as RGB/RGBA) and put it in
a mod's textures/ folder. The game draws it over the rest of the texture, enlarged as it is. --key
prints a dump's key as the game works it out (it should match its name).
"""
import os
import struct
import sys
import zlib

M64 = (1 << 64) - 1


def key(bits, w, h, indices):
    """port/ps2/tex_dump.cpp: key()."""
    a = 0xcbf29ce484222325 ^ ((bits << 40) | (w << 20) | h)
    b = 0x9e3779b97f4a7c15
    n = w * h
    i = 0
    while i + 8 <= n:
        v = int.from_bytes(indices[i:i + 8], "little")
        a = ((a ^ v) * 0x100000001b3) & M64
        b = ((b + v) * 0xff51afd7ed558ccd) & M64
        b ^= b >> 31
        i += 8
    while i < n:
        a = ((a ^ indices[i]) * 0x100000001b3) & M64
        i += 1
    return a ^ (b >> 17) ^ ((b << 9) & M64)


def read_indexed(path):
    d = open(path, "rb").read()
    if d[:8] != b"\x89PNG\r\n\x1a\n":
        sys.exit(f"{path} isn't a PNG")
    pos, idat, plte, trns = 8, b"", b"", None
    while pos < len(d):
        n, = struct.unpack(">I", d[pos:pos + 4])
        t, c = d[pos + 4:pos + 8], d[pos + 8:pos + 8 + n]
        pos += 12 + n
        if t == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", c[:10])
        elif t == b"PLTE":
            plte = c
        elif t == b"tRNS":
            trns = c
        elif t == b"IDAT":
            idat += c
    if ctype != 3 or depth != 8:
        sys.exit(f"{path} isn't an 8-bit indexed PNG (a dump from --dump-textures is)")
    raw = zlib.decompress(idat)
    rows, prev = [], bytearray(w)
    for y in range(h):
        f, line = raw[y * (w + 1)], bytearray(raw[y * (w + 1) + 1:(y + 1) * (w + 1)])
        for x in range(w):
            a = line[x - 1] if x else 0
            b, c = prev[x], prev[x - 1] if x else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(line))
        prev = line
    bits = 4 if len(plte) // 3 <= 16 else 8
    return w, h, bits, rows, plte, trns


def write_indexed(path, w, h, rows, plte, trns):
    chunk = lambda t, c: struct.pack(">I", len(c)) + t + c + struct.pack(">I", zlib.crc32(t + c) & 0xffffffff)
    raw = b"".join(b"\0" + r for r in rows)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0)) + chunk(b"PLTE", plte)
    if trns:
        png += chunk(b"tRNS", trns)
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--key":
        w, h, bits, rows, _, _ = read_indexed(sys.argv[2])
        print(f"{key(bits, w, h, b''.join(rows)):016x}")
        return
    if len(sys.argv) != 7:
        sys.exit(__doc__)
    src, out = sys.argv[1], sys.argv[6]
    x, y, rw, rh = (int(v) for v in sys.argv[2:6])
    w, h, bits, rows, plte, trns = read_indexed(src)
    if rw <= 0 or rh <= 0 or x < 0 or y < 0 or x + rw > w or y + rh > h:
        sys.exit(f"the region {x},{y} {rw}x{rh} isn't inside the {w}x{h} texture")
    part = [r[x:x + rw] for r in rows[y:y + rh]]
    k = key(bits, rw, rh, b"".join(part))
    os.makedirs(out, exist_ok=True)
    name = f"r{w}x{h}b{bits}_{x}_{y}_{rw}x{rh}_{k:016x}.png"
    write_indexed(os.path.join(out, name), rw, rh, part, plte, trns)
    print(os.path.join(out, name))


if __name__ == "__main__":
    main()
