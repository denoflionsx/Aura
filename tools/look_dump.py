#!/usr/bin/env python3
"""Turns IMOQ_LOOK_DUMP files (port/game/appearance.cpp) into PNGs.

    tools/look_dump.py DIR OUTDIR [--mark i,j,...]

For each look_<slot>_<tbp>_psm<p>_dpsm<d>_<w>x<h>.bin with its look_<slot>_clut_cpsm<n>.bin:
  <name>.png        the texture through its CLUT, scaled 2x
  <name>_mark.png   with --mark: the texture with those CLUT indices in white, the rest dim
and look_<slot>_clut.png: the CLUT as a 16x16 grid of swatches (index = row * 16 + column).
Indices are CLUT indices as the texture stores them (PSMT8 CLUTs are stored with bits 3 and 4
swapped, CSM1; this undoes that).
"""
import glob
import os
import re
import struct
import sys
import zlib


def write_png(path, w, h, rgb_rows):
    raw = b"".join(b"\x00" + bytes(r) for r in rgb_rows)

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


def load_clut(path, cpsm):
    d = open(path, "rb").read()
    cols = []
    if cpsm in (0, 1):
        for i in range(0, len(d) - 3, 4):
            cols.append((d[i], d[i + 1], d[i + 2]))
    else:
        for i in range(0, len(d) - 1, 2):
            p = d[i] | (d[i + 1] << 8)
            cols.append(((p & 31) * 255 // 31, ((p >> 5) & 31) * 255 // 31, ((p >> 10) & 31) * 255 // 31))
    if len(cols) == 256:  # CSM1: entries 8-15 and 16-23 of each 32 are swapped
        cols = [cols[(i & 0xE7) | ((i & 8) << 1) | ((i & 16) >> 1)] for i in range(256)]
    return cols


def main():
    src, out = sys.argv[1], sys.argv[2]
    mark = set()
    if "--mark" in sys.argv:
        mark = {int(x) for x in sys.argv[sys.argv.index("--mark") + 1].split(",") if x}
    os.makedirs(out, exist_ok=True)
    for path in sorted(glob.glob(os.path.join(src, "look_*_psm*.bin"))):
        name = os.path.basename(path)[:-4]
        m = re.match(r"look_(\d+)_([0-9a-f]+)_psm(\d+)_dpsm(\d+)_(\d+)x(\d+)", name)
        slot, _, psm, dpsm, w, h = m.groups()
        psm, dpsm, w, h = int(psm), int(dpsm), int(w), int(h)
        clut_path = glob.glob(os.path.join(src, f"look_{slot}_clut_cpsm*.bin"))[0]
        cpsm = int(re.search(r"cpsm(\d+)", clut_path).group(1))
        cols = load_clut(clut_path, cpsm)
        d = open(path, "rb").read()
        if dpsm != psm:
            print(f"{name}: uploaded as psm {dpsm}, not {psm} (swizzled); skipped")
            continue
        if psm == 0x13:  # PSMT8
            idx = list(d[: w * h])
        elif psm == 0x14:  # PSMT4: low nibble first
            idx = []
            for b in d[: w * h // 2]:
                idx += [b & 15, b >> 4]
        else:
            print(f"{name}: psm {psm} not paletted; skipped")
            continue
        used = sorted(set(idx))
        print(f"{name}: {w}x{h}, CLUT {len(cols)} entries, {len(used)} used")

        def rows(f):
            for y in range(h):
                r = []
                for x in range(w):
                    c = f(idx[y * w + x])
                    r += c * 2
                yield r
                yield r

        write_png(os.path.join(out, name + ".png"), w * 2, h * 2, list(rows(lambda i: list(cols[i]))))
        if mark:
            write_png(os.path.join(out, name + "_mark.png"), w * 2, h * 2,
                      list(rows(lambda i: [255, 255, 255] if i in mark else [c // 4 for c in cols[i]])))
    for clut_path in sorted(glob.glob(os.path.join(src, "look_*_clut_cpsm*.bin"))):
        slot = re.search(r"look_(\d+)_", os.path.basename(clut_path)).group(1)
        cpsm = int(re.search(r"cpsm(\d+)", clut_path).group(1))
        cols = load_clut(clut_path, cpsm)
        n = 16 if len(cols) == 256 else len(cols)
        s = 20
        grid = []
        for gy in range((len(cols) + n - 1) // n):
            for _ in range(s):
                r = []
                for gx in range(n):
                    i = gy * n + gx
                    r += list(cols[i]) * s if i < len(cols) else [0, 0, 0] * s
                grid.append(r)
        write_png(os.path.join(out, f"look_{slot}_clut.png"), n * s, len(grid), grid)


if __name__ == "__main__":
    main()
