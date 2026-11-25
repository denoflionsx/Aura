#!/usr/bin/env python3
# A contact sheet of a run's frame dumps (IMOQ_DUMP_FRAME / IMOQ_DUMP_EVERY write frame<N>.ppm), as one PNG,
# in pure Python (no PIL): python3 tools/contact_sheet.py DIR COLUMNS SCALE OUT.png
# (SCALE: 1 full size, 2 half, ... ; frames in number order, left to right). docs/testing.md.
import sys, glob, os, zlib, struct
def rd(p):
    d = open(p, 'rb').read()
    parts = []; i = 0
    while len(parts) < 4:
        while d[i:i+1].isspace(): i += 1
        if d[i:i+1] == b'#':
            while d[i:i+1] != b'\n': i += 1
            continue
        j = i
        while not d[j:j+1].isspace(): j += 1
        parts.append(d[i:j]); i = j
    i += 1
    w, h = int(parts[1]), int(parts[2])
    return w, h, d[i:i + w * h * 3]
d, cols, s, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
fs = sorted(glob.glob(os.path.join(d, 'frame*.ppm')), key=lambda p: int(''.join(c for c in os.path.basename(p) if c.isdigit())))
ims = []
for f in fs:
    w, h, px = rd(f)
    tw, th = w // s, h // s
    o = bytearray(tw * th * 3)
    for y in range(th):
        for x in range(tw):
            k = ((y * s) * w + x * s) * 3
            o[(y * tw + x) * 3:(y * tw + x) * 3 + 3] = px[k:k + 3]
    ims.append((tw, th, o))
tw, th = ims[0][0], ims[0][1]
rows = (len(ims) + cols - 1) // cols
W, H = cols * (tw + 4), rows * (th + 4)
img = bytearray(W * H * 3)
for n, (_, _, o) in enumerate(ims):
    ox, oy = (n % cols) * (tw + 4), (n // cols) * (th + 4)
    for y in range(th):
        img[((oy + y) * W + ox) * 3:((oy + y) * W + ox + tw) * 3] = o[y * tw * 3:(y + 1) * tw * 3]
raw = b''.join(b'\0' + bytes(img[y * W * 3:(y + 1) * W * 3]) for y in range(H))
def chunk(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))
print(len(ims), 'frames:', ' '.join(os.path.basename(f) for f in fs))
