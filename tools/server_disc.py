#!/usr/bin/env python3
"""Makes a server's disc image from a player's: only the parts of the disc a dedicated server
reads, about 160 MB of the 2.48 GB (docs/server.md, "The game's data on the server").

    python3 tools/server_disc.py game.iso server.iso [--sound]

The image keeps the disc's layout, since the game reads it by sector: the ISO's system area,
volume descriptors, path tables and directories, SYSTEM.CNF, the executable and DATA/*, each at
its own place. Everything else (the movies, voices, music streams and IOP modules) is zeroed,
and the zeros are left as holes in a sparse file, so the image takes about 160 MB on disk while
showing its full size. Compressed (zstd, xz, zip), it is about as small.

--sound keeps DATA/SNDDATA.BIN (42 MB), the sound banks, for a build that still plays sound.

The image is made from the owner's own disc, as the full one is; it holds the game's data, so
it's as private as the disc.
"""
import argparse
import os
import struct
import subprocess
import sys

SECTOR = 2048
EXE = "/SLUS_202.67"


def read_sectors(f, lsn, count):
    f.seek(lsn * SECTOR)
    return f.read(count * SECTOR)


def walk(f, lsn, size, path, files, dirs):
    """Every file (path, lsn, size) and directory extent (lsn, sectors) under a directory."""
    count = (size + SECTOR - 1) // SECTOR
    dirs.append((lsn, count))
    data = read_sectors(f, lsn, count)
    i = 0
    while i < len(data):
        n = data[i]
        if n == 0:  # records don't cross sectors: the rest of this one is padding
            i = (i // SECTOR + 1) * SECTOR
            continue
        rec = data[i : i + n]
        rlsn, rsize = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0]
        flags, name_len = rec[25], rec[32]
        name = rec[33 : 33 + name_len].decode("latin-1")
        if name not in ("\x00", "\x01"):  # not "." or ".."
            if flags & 2:
                walk(f, rlsn, rsize, path + name + "/", files, dirs)
            else:
                files.append((path + name.split(";")[0], rlsn, rsize))
        i += n


def server_needs(path, sound):
    if path in ("/SYSTEM.CNF", EXE):
        return True
    if path.startswith("/DATA/"):
        return sound or path != "/DATA/SNDDATA.BIN"
    return False


def make_sparse(path):
    """On Windows a file is sparse only when flagged; elsewhere seeking past data leaves holes."""
    if os.name == "nt":
        r = subprocess.run(["fsutil", "sparse", "setflag", path], capture_output=True, text=True)
        if r.returncode != 0:
            print(f"note: couldn't make {path} sparse ({r.stdout.strip() or r.stderr.strip()});"
                  " it will take the full size on disk", file=sys.stderr)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("iso", help="the game's disc image (SLUS-20267)")
    ap.add_argument("out", help="the server image to write")
    ap.add_argument("--sound", action="store_true", help="keep DATA/SNDDATA.BIN, the sound banks")
    args = ap.parse_args()

    if os.path.abspath(args.iso) == os.path.abspath(args.out):
        sys.exit("the server image must be a new file, not the disc image itself")
    total = os.path.getsize(args.iso)
    if total % SECTOR:
        sys.exit(f"{args.iso}: not a 2048-byte-sector ISO")

    with open(args.iso, "rb") as f:
        pvd = read_sectors(f, 16, 1)
        if pvd[0] != 1 or pvd[1:6] != b"CD001":
            sys.exit(f"{args.iso}: no ISO 9660 volume descriptor")
        files, dirs = [], []
        root = pvd[156 : 156 + 34]
        walk(f, struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0], "/", files, dirs)
        if not any(p == EXE for p, _, _ in files):
            sys.exit(f"{args.iso}: no {EXE[1:]}; this isn't .hack//INFECTION (USA)")

        # The system area and the volume descriptors: sectors 0 to the set terminator (type 255).
        end = 16
        while read_sectors(f, end, 1)[:1] not in (b"\xff", b""):
            end += 1
        keep = [(0, end + 1)]
        path_sectors = (struct.unpack_from("<I", pvd, 132)[0] + SECTOR - 1) // SECTOR
        for at in (140, 144):  # the little-endian path tables (the type L one and its copy)
            lsn = struct.unpack_from("<I", pvd, at)[0]
            if lsn:
                keep.append((lsn, path_sectors))
        for at in (148, 152):  # the big-endian ones (type M)
            lsn = struct.unpack_from(">I", pvd, at)[0]
            if lsn:
                keep.append((lsn, path_sectors))
        keep += dirs
        kept_files, dropped = [], 0
        for path, lsn, size in files:
            if server_needs(path, args.sound):
                keep.append((lsn, (size + SECTOR - 1) // SECTOR))
                kept_files.append(path)
            else:
                dropped += size

        # Merge the ranges, then copy them into a sparse file of the disc's size.
        keep.sort()
        ranges = []
        for lsn, count in keep:
            if ranges and lsn <= ranges[-1][1]:
                ranges[-1][1] = max(ranges[-1][1], lsn + count)
            else:
                ranges.append([lsn, lsn + count])
        with open(args.out, "wb"):
            pass
        make_sparse(args.out)
        copied = 0
        with open(args.out, "r+b") as out:
            for start, stop in ranges:
                f.seek(start * SECTOR)
                out.seek(start * SECTOR)
                left = (stop - start) * SECTOR
                while left:
                    chunk = f.read(min(left, 8 << 20))
                    if not chunk:
                        break
                    out.write(chunk)
                    left -= len(chunk)
                    copied += len(chunk)
            out.truncate(total)

    print(f"kept {len(kept_files)} files and the ISO's structure: {copied / 1e6:.1f} MB of {total / 1e6:.0f} MB")
    for path in kept_files:
        print(f"  {path}")
    print(f"zeroed {dropped / 1e6:.0f} MB (movies, voices, streams, IOP modules"
          f"{'' if args.sound else ', sound banks'})")
    if hasattr(os, "statvfs") and hasattr(os.stat(args.out), "st_blocks"):
        print(f"{args.out}: {os.stat(args.out).st_blocks * 512 / 1e6:.0f} MB on disk")


if __name__ == "__main__":
    main()
