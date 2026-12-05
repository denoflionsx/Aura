#!/usr/bin/env python3
"""Makes a motion kit's clips file from an animation library's .glb (docs/modernization.md,
"Motion kits"): the library's rig (its nodes, its skin's joints and their bind pose) and the
animations named, without its mesh, its materials and its other animations, so a kit of a few
clips is a few hundred KB where the library is several MB.

    python3 -I tools/make_motion_kit.py LIBRARY.glb OUT.glb CLIP [CLIP ...]

A track that never leaves its node's own place, turn or size is left out (the pose read from
the file is the same without it), and one that holds a single value keeps one key.

The kit the Studio has built in (studio/kits/universal) is made from Quaternius's Universal
Animation Library, the free Standard pack (CC0; "Universal Animation Library" on
opengameart.org or quaternius.com), its AnimationLibrary_Godot_Standard.glb:

    python3 -I tools/make_motion_kit.py AnimationLibrary_Godot_Standard.glb \\
        studio/kits/universal/universal.glb Idle_Loop Walk_Loop Sprint_Loop
"""
import json
import struct
import sys

SIZES = {"SCALAR": 1, "VEC3": 3, "VEC4": 4, "MAT4": 16}
REST = {"translation": [0.0, 0.0, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]}
NEAR = 1e-6


def read_glb(path):
    data = open(path, "rb").read()
    if data[:4] != b"glTF":
        raise SystemExit(f"{path}: not a .glb file")
    doc, binary, at = None, b"", 12
    while at + 8 <= len(data):
        size, kind = struct.unpack_from("<I4s", data, at)
        body = data[at + 8 : at + 8 + size]
        if kind == b"JSON":
            doc = json.loads(body)
        elif kind == b"BIN\0":
            binary = body
        at += 8 + (size + 3) // 4 * 4
    if doc is None:
        raise SystemExit(f"{path}: no JSON in it")
    return doc, binary


def floats(doc, binary, accessor):
    """An accessor's values, a list of rows."""
    a = doc["accessors"][accessor]
    if a.get("componentType") != 5126 or "sparse" in a:
        raise SystemExit(f"accessor {accessor}: not plain floats")
    per = SIZES[a["type"]]
    view = doc["bufferViews"][a["bufferView"]]
    start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = view.get("byteStride") or per * 4
    return [list(struct.unpack_from(f"<{per}f", binary, start + i * stride)) for i in range(a["count"])]


def main():
    if len(sys.argv) < 4:
        raise SystemExit(__doc__)
    source, out_path, clips = sys.argv[1], sys.argv[2], sys.argv[3:]
    doc, binary = read_glb(source)
    skins = doc.get("skins") or []
    if not skins:
        raise SystemExit(f"{source}: no skeleton (no skin)")
    skin = max(skins, key=lambda s: len(s["joints"]))
    by_name = {a.get("name", ""): a for a in doc.get("animations", [])}
    missing = [c for c in clips if c not in by_name]
    if missing:
        raise SystemExit(f"{source} has no {', '.join(missing)}. It has: {', '.join(sorted(by_name))}")

    blob, views, accessors = bytearray(), [], []

    def put(rows, kind, bounds=False):
        flat = [x for r in rows for x in r]
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(flat) * 4})
        blob.extend(struct.pack(f"<{len(flat)}f", *flat))
        acc = {"bufferView": len(views) - 1, "componentType": 5126, "count": len(rows), "type": kind}
        if bounds:
            acc["min"], acc["max"] = [min(flat)], [max(flat)]
        accessors.append(acc)
        return len(accessors) - 1

    nodes = [{k: v for k, v in n.items() if k not in ("mesh", "skin", "camera", "extensions", "extras")} for n in doc["nodes"]]
    new_skin = {"joints": skin["joints"], "inverseBindMatrices": put(floats(doc, binary, skin["inverseBindMatrices"]), "MAT4")}
    if "name" in skin:
        new_skin["name"] = skin["name"]
    animations, kept, left = [], 0, 0
    for name in clips:
        a = by_name[name]
        inputs, samplers, channels = {}, [], []
        for c in a["channels"]:
            node, path = c["target"].get("node"), c["target"].get("path")
            if node is None or path not in REST:
                continue
            s = a["samplers"][c["sampler"]]
            if s.get("interpolation", "LINEAR") != "LINEAR":
                raise SystemExit(f"{name}: its keys aren't linear ({s['interpolation']})")
            rows = floats(doc, binary, s["output"])
            own = doc["nodes"][node].get(path, REST[path])
            same = lambda r, o: all(abs(x - y) <= NEAR for x, y in zip(r, o))
            # (a turn and its negative are the same turn)
            at_rest = all(same(r, own) or (path == "rotation" and same(r, [-x for x in own])) for r in rows)
            if at_rest:
                left += 1
                continue
            kept += 1
            times = s["input"]
            if all(same(r, rows[0]) for r in rows):
                rows, times = rows[:1], None
            key = times if times is not None else "once"
            if key not in inputs:
                inputs[key] = put([[0.0]] if times is None else floats(doc, binary, times), "SCALAR", bounds=True)
            samplers.append({"input": inputs[key], "interpolation": "LINEAR", "output": put(rows, "VEC4" if path == "rotation" else "VEC3")})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})
        animations.append({"name": name, "samplers": samplers, "channels": channels})

    out = {
        "asset": {"version": "2.0", "generator": "tools/make_motion_kit.py"},
        "scene": doc.get("scene", 0),
        "scenes": doc["scenes"],
        "nodes": nodes,
        "skins": [new_skin],
        "animations": animations,
        "accessors": accessors,
        "bufferViews": views,
        "buffers": [{"byteLength": len(blob)}],
    }
    text = json.dumps(out, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    blob += b"\0" * (-len(blob) % 4)
    with open(out_path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + 8 + len(blob)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text)
        f.write(struct.pack("<I4s", len(blob), b"BIN\0") + bytes(blob))
    print(f"{out_path}: {len(clips)} clips, {kept} tracks ({left} left out, at rest), {12 + 16 + len(text) + len(blob)} bytes")


if __name__ == "__main__":
    main()
