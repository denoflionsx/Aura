#!/usr/bin/env python3
"""Packs archipelago/aura/ into archipelago/build/aura.apworld (a zip with one aura/ folder).

The packed manifest gets the container fields Archipelago's own "Build APWorlds"
adds (worlds/Files.py APContainer.get_manifest); it refuses an .apworld without
them from 0.7.0 on.
"""

import json
import os
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "aura")
OUT = os.path.join(HERE, "build", "aura.apworld")

os.makedirs(os.path.dirname(OUT), exist_ok=True)
with zipfile.ZipFile(OUT, "w", zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk(SRC):
        dirs[:] = sorted(d for d in dirs if d != "__pycache__")
        for f in sorted(files):
            path = os.path.join(root, f)
            name = os.path.join("aura", os.path.relpath(path, SRC))
            if f == "archipelago.json":
                manifest = json.load(open(path, encoding="utf-8"))
                manifest.update({"version": 7, "compatible_version": 5})
                z.writestr(name, json.dumps(manifest, indent=4))
            else:
                z.write(path, name)
print(OUT)
