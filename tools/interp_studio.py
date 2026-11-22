#!/usr/bin/env python3
"""A clean stage for looking at --interp's frames between (the GPU renderer's interpolation).

Runs the headless game from a copy of a memory card (file 1, through --quick-start), walks Kite
off the Chaos Gate onto the bridge (plain stone behind him), turns him round to face the camera,
lets the scene settle,
then dumps the frames the GPU renderer composes (drawn and in between: IMOQ_INTERP_DUMP) for a
short stretch and turns them into picture sheets, cropped round Kite and enlarged:

    triples.png   a frame drawn, the frame between, the next drawn, per row
    compare.png   (--compare) each frame between drawn with the records' meshes and without
                  (IMOQ_INTERP_COMPARE: plain screen-space blending), side by side
    tint.png      (--tint) what draws what: skinned records red, static records green, plain
                  strips as they are (IMOQ_SMESH_TINT)
    last.png      the last frame drawn, whole (to check the stage)

    tools/interp_studio.py --memcard DIR [--view front|back] [--body N] [--compare] [--tint] [--out DIR]
                           [--exe build/linux-headless-game/imoq] [--base base.zip] [--env NAME=VALUE]

--body overrides the character's body in the copy (0 Kite's own, 1-17 the cast's: port/game/body.cpp
kBodies), keeping its colours. The dumps are deleted once the sheets are made (--keep keeps them):
1400 frames are about 1 GB. Headless and windowless: nothing opens on the desktop.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# The stage, in game frames (buffer swaps, IMOQ_INPUT_SWAPS: the game's own pace, whatever the
# renderer's; headless, the GPU renderer on a software Vulkan manages about 3 a second, and
# --quick-start stands Kite on the gate by about swap 110).
WALK = (120, 150)      # up (the d-pad: the left stick alone doesn't walk him here): off the gate
FACE = (153, 156)      # down, briefly: he turns round to the camera
DUMP_AFTER = 162       # settled: the dump's start
DUMP_SWAPS = 12        # how long it dumps (each game frame has several frames between, headless)
FRAMES = 20000         # host frames at most (the run stops at the dump's end)


def stage_input(view):
    presses = [f"{f}:up" for f in range(WALK[0], WALK[1], 3)]
    if view == "front":
        presses += [f"{f}:down" for f in range(FACE[0], FACE[1], 3)]
    return ",".join(presses)


def set_body(card, body):
    """The copy's file 1: its character's body (CharData at ccSaveData::reserved, "PC1"), and the
    system file's checksum for it."""
    d = os.path.join(card, "BASLUS-20267DOTHACK")
    path = os.path.join(d, "dhdata01")
    f = bytearray(open(path, "rb").read())
    i = f.find(b"PC1\0")
    if i < 0:
        sys.exit(f"{path} has no created character (CharData) to change the body of")
    f[i + 4] = body
    open(path, "wb").write(f)
    s = sum(f) & 0xFFFF
    sys_path = os.path.join(d, "BASLUS-20267DOTHACK")
    sy = bytearray(open(sys_path, "rb").read())
    sy[0x16], sy[0x17] = s & 0xFF, s >> 8 # (file 1's entry: ccSaveDataInfo.sum)
    open(sys_path, "wb").write(sy)


def read_ppm(path):
    data = open(path, "rb").read()
    parts = data.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    return w, h, parts[3]


def write_png(path, w, h, rows):
    raw = b"".join(b"\0" + bytes(r) for r in rows)
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def sheet(path, tiles, cols, crop, scale):
    """tiles: (w, h, pixels) or None, laid out cols across, each cropped (x0, y0, x1, y1) and enlarged."""
    x0, y0, x1, y1 = crop
    cw, ch = (x1 - x0) * scale, (y1 - y0) * scale
    rows_n = max(1, (len(tiles) + cols - 1) // cols)
    out = [bytearray(cw * cols * 3) for _ in range(ch * rows_n)]
    for t, tile in enumerate(tiles):
        if not tile:
            continue
        w, h, px = tile
        cx, cy = (t % cols) * cw, (t // cols) * ch
        for y in range(ch):
            sy = min(h - 1, y0 + y // scale)
            row = bytearray()
            for x in range(x1 - x0):
                sx = min(w - 1, x0 + x)
                row += px[(sy * w + sx) * 3:(sy * w + sx) * 3 + 3] * scale
            out[cy + y][cx * 3:(cx + cw) * 3] = row
    write_png(path, cw * cols, ch * rows_n, out)


def dumped(dump):
    """[(seq, kind, path)] in order: kind 'd' drawn, 'i' between."""
    out = []
    for name in sorted(os.listdir(dump)):
        if name.endswith(".ppm") and "-" in name:
            seq, kind = name[:-4].split("-")
            out.append((int(seq), kind, os.path.join(dump, name)))
    return out


def run(args, out, env_add, tag):
    dump = os.path.join(out, "dump-" + tag)
    shutil.rmtree(dump, ignore_errors=True)
    os.makedirs(dump)
    env = dict(os.environ)
    for k in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(k, None)
    env.update({
        "IMOQ_MEMCARD": os.path.join(out, "memcard"),
        "IMOQ_NO_LOG_FILE": "1",
        "IMOQ_INTERP_HEADLESS": "1",
        "IMOQ_INTERP_DUMP": dump,
        "IMOQ_INTERP_DUMP_AFTER": str(DUMP_AFTER),
        "IMOQ_INPUT": stage_input(args.view),
        "IMOQ_INPUT_SWAPS": "1",
        "IMOQ_EXIT_AT_SWAP": str(DUMP_AFTER + DUMP_SWAPS),
    })
    env.update(env_add)
    for e in args.env or []:
        k, _, v = e.partition("=")
        env[k] = v
    cmd = [os.path.abspath(args.exe), "--base", os.path.abspath(args.base), "--no-mods", "--gs-backend", "gpu", "--interp",
           "--quick-start", "1", "--frames", str(FRAMES)]
    with open(os.path.join(out, f"run-{tag}.log"), "w") as log:
        code = subprocess.call(cmd, cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=1800)
    if code != 0:
        print(f"{tag}: the game exited with {code} (see run-{tag}.log)")
    return dump


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--memcard", required=True, help="a memory card folder (file 1 is used); copied, never written")
    p.add_argument("--body", type=int, help="the body to give the character (0-17)")
    p.add_argument("--view", choices=("front", "back"), default="front", help="Kite facing the camera, or walked away from it")
    p.add_argument("--compare", action="store_true", help="also each frame between without the records' meshes")
    p.add_argument("--tint", action="store_true", help="also a run with what draws what tinted")
    p.add_argument("--out", default=os.path.join(ROOT, "build", "interp-studio"))
    p.add_argument("--exe", default=os.path.join(ROOT, "build", "linux-headless-game", "imoq"))
    p.add_argument("--base", default=os.path.join(ROOT, "base.zip"), help="the base archive (built from the disc)")
    p.add_argument("--crop", default="176,150,336,360", help="x0,y0,x1,y1 round Kite in the 512x448 frame")
    p.add_argument("--scale", type=int, default=2)
    p.add_argument("--rows", type=int, default=4, help="triples (or pairs) per sheet")
    p.add_argument("--keep", action="store_true", help="keep the dumped frames")
    p.add_argument("--env", action="append", help="NAME=VALUE for the game")
    args = p.parse_args()
    if not os.path.exists(args.base):
        sys.exit(f"no base archive at {args.base} (--base)")
    crop = tuple(int(v) for v in args.crop.split(","))
    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    card = os.path.join(out, "memcard")
    shutil.rmtree(card, ignore_errors=True)
    shutil.copytree(args.memcard, card)
    if args.body is not None:
        set_body(card, args.body)

    dump = run(args, out, {"IMOQ_INTERP_COMPARE": "1"} if args.compare else {}, "main")
    frames = dumped(dump)
    if frames:
        last = [f for f in frames if f[1] == "d"][-1:]
        if last:
            w, h, px = read_ppm(last[0][2])
            sheet(os.path.join(out, "last.png"), [(w, h, px)], 1, (0, 0, w, h), 1)
        # Triples: a drawn frame, the first frame between after it, the drawn frame after that.
        triples = []
        for k, (seq, kind, path) in enumerate(frames):
            if kind != "i" or k == 0 or frames[k - 1][1] != "d":
                continue
            nxt = next((f for f in frames[k + 1:] if f[1] == "d"), None)
            if nxt:
                triples.append((frames[k - 1][2], path, nxt[2]))
        tiles = [read_ppm(p) for t in triples[-args.rows:] for p in t]
        if tiles:
            sheet(os.path.join(out, "triples.png"), tiles, 3, crop, args.scale)
        if args.compare:
            # Pairs: a frame between with the records, then without (the run dumps them in turn).
            pairs = [(frames[k][2], frames[k + 1][2]) for k in range(len(frames) - 1) if frames[k][1] == "i" and frames[k + 1][1] == "i" and (k == 0 or frames[k - 1][1] == "d")]
            tiles = [read_ppm(p) for pr in pairs[-args.rows:] for p in pr]
            if tiles:
                sheet(os.path.join(out, "compare.png"), tiles, 2, crop, args.scale)
        print(f"main: {len(frames)} frames dumped, {sum(1 for f in frames if f[1] == 'i')} between; {len(triples)} triples")
    else:
        print("main: nothing dumped (see run-main.log)")
    if not args.keep:
        shutil.rmtree(dump, ignore_errors=True)

    if args.tint:
        dump = run(args, out, {"IMOQ_SMESH_TINT": "1"}, "tint")
        frames = dumped(dump)
        between = [f for f in frames if f[1] == "i"][-args.rows * 3:]
        tiles = [read_ppm(f[2]) for f in between]
        if tiles:
            sheet(os.path.join(out, "tint.png"), tiles, 3, crop, args.scale)
        if not args.keep:
            shutil.rmtree(dump, ignore_errors=True)
    print(f"sheets in {out}")


if __name__ == "__main__":
    main()
