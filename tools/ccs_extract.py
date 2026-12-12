#!/usr/bin/env python3
"""Extracts paletted textures from the game's CCS files, straight from the disc image.

    tools/ccs_extract.py ISO OUTDIR CATEGORY:FILE [CATEGORY:FILE ...] [--list]

ISO is Vol. 4's disc (Quarantine, SLUS-20564), whose files the game uses. CATEGORY is a DATA.BIN
category from game/'s datatbl_files.inc, by its table name
without "CCSTbl" (spc, menu, pc, ...); FILE is the CCS file name (CTU1BODY.CCS). For every
texture with a CLUT, writes look_<n>_00000000_psm<p>_dpsm<p>_<w>x<h>.bin and
look_<n>_clut_cpsm<c>.bin (n counting textures from 0, as listed) in the layout tools/look_dump.py reads (the CLUT in
stored, CSM1 order), so the two tools together turn a CCS into PNGs. --list only prints the
textures and CLUTs.

The formats follow the game: DATA.BIN entries (source/filelib.cpp, datatbl_files.inc),
chunk headers (u16 tag, u16, u32 size in words) and the index, texture and CLUT chunks
(system/libccs2.cpp: DecodeIndexSection, Decode_Texture, Decode_Clut).
"""
import gzip
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
# The port's own tree, not IMOQ_Decomp: the table there is of its repacked Super-ROM disc
# (tools/superrom_catalog.py)
TABLES = os.path.join(HERE, "..", "game", "include", "source")


def iso_file(iso, path):
    """(byte offset, size) of a file in an ISO 9660 image, by its path (DATA/DATA.BIN)."""
    with open(iso, "rb") as f:
        f.seek(16 * 2048)
        pvd = f.read(2048)
        root = pvd[156:190]
        lba, size = struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0]
        for part in path.upper().split("/"):
            f.seek(lba * 2048)
            data = f.read(size)
            pos, found = 0, None
            while pos < len(data):
                n = data[pos]
                if n == 0:  # records don't cross sectors
                    pos = (pos // 2048 + 1) * 2048
                    continue
                name = data[pos + 33 : pos + 33 + data[pos + 32]].decode("ascii", "replace").split(";")[0]
                if name == part:
                    found = (struct.unpack_from("<I", data, pos + 2)[0], struct.unpack_from("<I", data, pos + 10)[0])
                    break
                pos += n
            if not found:
                raise SystemExit(f"{path}: not on the disc")
            lba, size = found
        return lba * 2048, size


def tables():
    """{category name: (DATA.BIN offset, {file: (ofs, size, unpacked size or 0)})}."""
    offs = re.findall(r"0x[0-9A-Fa-f]+", open(os.path.join(TABLES, "datatbl_offsets.inc")).read())
    offs = [int(o, 16) for o in offs]
    text = open(os.path.join(TABLES, "datatbl_files.inc")).read()
    cats = {}
    for i, (name, body) in enumerate(re.findall(r"FILEDATA (\w+)CCSTbl\[\d+\] = \{(.*?)\n\};", text, re.S)):
        files = {}
        for fn, ofs, size, flag in re.findall(r'\{ "([^"]*)", (0x[0-9A-Fa-f]+|\d+), (-?\d+), (\d+) \}', body):
            if fn:
                files[fn.upper()] = (int(ofs, 0), int(size), int(flag))
        cats[name] = (offs[i], files)
    return cats


def read_ccs(iso, cat, fn):
    try:
        iso_file(iso, "SLUS_205.64")
    except SystemExit:
        raise SystemExit(f"{iso}: not Vol. 4's disc (Quarantine, SLUS-20564), the one these files are read from")
    base, _ = iso_file(iso, "DATA/DATA.BIN")
    cats = tables()
    cofs, files = cats[cat]
    ofs, size, flag = files[fn.upper()]
    with open(iso, "rb") as f:
        f.seek(base + cofs + (ofs + 0x7FF) // 0x800 * 0x800)
        data = f.read(size)
    return gzip.decompress(data) if flag else data


def parse(data):
    """(names by chunk id, {texture id: info}, {clut id: info}) from a decompressed CCS."""
    names, texes, cluts = [], {}, {}
    version = struct.unpack_from("<H", data, 8 + 36)[0]  # header: "CCSF", name[32], version
    npath, nchunk = struct.unpack_from("<II", data, 8 + 13 * 4 + 8)  # index, after the header chunk
    p = 8 + 13 * 4 + 8 + 8 + npath * 32
    for i in range(nchunk):
        names.append(data[p : p + 30].split(b"\0")[0].decode("ascii", "replace"))
        p += 32
    # Model chunks don't give their real size, so look for the texture and CLUT chunk headers.
    for m in re.finditer(rb"\x00[\x03\x04]\xcc\xcc", data):
        pos = m.start()
        if pos & 3:
            continue
        tag = data[pos + 1] << 8
        body = pos + 8
        try:
            if tag == 0x0300:
                p = body
                tid, cid = struct.unpack_from("<II", data, p)
                p += 8 + (4 if version >= 0x92 else 0)
                flag, psm, mip, aref, tw, th = struct.unpack_from("<6B", data, p)
                p += 8
                if tid >= nchunk or cid >= nchunk or mip > 3 or tw > 10 or th > 10:
                    continue
                levels = []
                for k in range(mip + 1):
                    x, y, n = struct.unpack_from("<HHI", data, p)
                    p += 8
                    levels.append(data[p : p + n * 4])
                    p += n * 4
                texes[tid] = dict(clut=cid, psm=psm, w=1 << tw, h=1 << th, levels=levels)
            else:
                p = body
                cid = struct.unpack_from("<I", data, p)[0]
                p += 4 + (4 if version >= 0x92 else 0)
                flag, cpsm = data[p], data[p + 1]
                n = struct.unpack_from("<I", data, p + 8)[0]
                p += 12
                if cid >= nchunk or n not in (16, 256):
                    continue
                cols = data[p : p + n * 4]
                if n == 256:  # stored order (CSM1: index bits 3 and 4 swapped), as the game uploads it
                    stored = bytearray(1024)
                    for i in range(256):
                        j = (i & 0xE7) | ((i & 8) << 1) | ((i & 16) >> 1)
                        stored[j * 4 : j * 4 + 4] = cols[i * 4 : i * 4 + 4]
                    cols = bytes(stored)
                cluts[cid] = dict(cpsm=cpsm, n=n, data=cols)
        except struct.error:
            continue
    return names, texes, cluts


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    listing = "--list" in sys.argv
    if len(args) < 3:
        raise SystemExit(__doc__)
    iso, out = args[0], args[1]
    os.makedirs(out, exist_ok=True)
    slot_no = 0
    for spec in args[2:]:
        cat, fn = spec.split(":", 1)
        names, texes, cluts = parse(read_ccs(iso, cat, fn))
        stem = fn.split(".")[0].lower()
        for tid, t in texes.items():
            c = cluts.get(t["clut"])
            tname = names[tid] if tid < len(names) else str(tid)
            cname = names[t["clut"]] if t["clut"] < len(names) else str(t["clut"])
            print(f"{fn}: {tname} psm 0x{t['psm']:x} {t['w']}x{t['h']} mips {len(t['levels'])} clut {cname}"
                  + (f" ({c['n']} entries)" if c else ""))
            if listing or not c or t["psm"] not in (0x13, 0x14):
                continue
            # psm 0x13 = PSMT8, 0x14 = PSMT4 (4-bit texels, low nibble first)
            px = t["levels"][0]
            if t["psm"] == 0x14:
                px = bytes(b for v in px for b in (v & 15, v >> 4))
            slot = str(slot_no)  # look_dump.py wants a number: one per texture, in order
            slot_no += 1
            open(os.path.join(out, f"look_{slot}_00000000_psm{t['psm']}_dpsm19_{t['w']}x{t['h']}.bin"), "wb").write(px)
            open(os.path.join(out, f"look_{slot}_clut_cpsm{c['cpsm']}.bin"), "wb").write(c["data"])


if __name__ == "__main__":
    main()
