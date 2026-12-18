#!/usr/bin/env python3
"""Serves tools/look_paint.html with live results from tools/look_tables.py.

    tools/look_server.py ISO [--look FILE] [--port 8765] [--assets DIR]

Then open http://localhost:8765/ in a browser. The page sends painted marks after each stroke;
the server runs the same classification and texture edits as the generator and returns what the
game would use (the edited texture's indices and palette, and each palette entry's group), so the
page can show the game's recolour exactly. Marks are saved to tools/look_marks.json as they
change. --look is the F7 look file (imoq_look.txt) to start the page's sliders from.

Bodies can also be painted on their 3D model: the server exports each body file to glTF with
the decomp's asset tools (IMOQ_Decomp branch asset-research, tools/assets: ccs.py, gltf.py), by
default from build/asset-tools/tools/assets, a copy made with
    git -C IMOQ_Decomp archive origin/asset-research tools/assets | tar -x -C build/asset-tools
Exports are cached in build/look_models/ (game data: build/ is not committed).
"""
import base64
import json
import os
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import look_regions  # noqa: E402
import look_tables as T  # noqa: E402

LOCK = threading.Lock()
ROOT = os.path.join(HERE, "..")
MODELS = os.path.join(ROOT, "build", "look_models")


def export_model(iso, assets, ccs_file):
    """build/look_models/<file>/blender/<stem>.gltf for a body file, exported once; None without
    the asset tools."""
    folder = os.path.join(MODELS, ccs_file)
    out = os.path.join(folder, "blender", ccs_file.rsplit(".", 1)[0] + ".gltf")
    if os.path.exists(out):
        return out
    if not assets or not os.path.exists(os.path.join(assets, "gltf.py")):
        return None
    for p in (assets, os.path.dirname(assets)):
        if p not in sys.path:
            sys.path.insert(0, p)
    import ccs  # noqa: E402  (the decomp's asset tools)
    import gltf  # noqa: E402
    from pathlib import Path
    ccs.unpack(T.ccs_extract.read_ccs(iso, "spc", ccs_file), folder)
    gltf.export(Path(folder))
    return out


class State:
    def __init__(self, iso, look_file, assets):
        self.iso, self.assets = iso, assets
        self.look_file = look_file
        self.marks = T.load_marks()
        self.tex = {}
        self.title = {}
        faces = T.load(iso, "menu", "XWIN_F00.CCS", flip=True)
        for f in range(19):
            self.tex[f"face{f}"] = faces[f]
            self.title[f"face{f}"] = f"Portrait: {T.CAST[f] if f < 18 else 'Kite (other palette)'}"
        for b in range(1, 18):
            self.tex[f"body{b}"] = T.load(iso, "spc", T.BODY_FILES[b] + ".CCS")[0]
            self.title[f"body{b}"] = f"Body: {T.CAST[b]}"

    def regions(self, key):
        base = look_regions.FACES.get(int(key[4:]), {}) if key.startswith("face") else look_regions.BODIES.get(int(key[4:]), {})
        reg = dict(base)
        if key in self.marks:
            reg["paint"] = self.marks[key]
        return reg

    def result(self, key):
        tex, reg = self.tex[key], self.regions(key)
        circle = T.CIRCLE if key.startswith("face") else None
        t, S, H, copies, merges = T.remap(tex, reg, *T.classify(tex, reg, circle), circle=circle)
        entry = bytes(1 if i in S else 2 if i in H else 0 for i in range(256))
        return {
            "key": key, "title": self.title[key], "w": t.w, "h": t.h,
            "palette": base64.b64encode(bytes(v for c in t.cols for v in c)).decode(),
            "index": base64.b64encode(bytes(t.idx)).decode(),
            "entry": base64.b64encode(entry).decode(),
            "marks": base64.b64encode(self.marks.get(key, bytes(t.w * t.h))).decode(),
            "missed": T.unpainted(t, S, H, reg),
        }

    def save_marks(self):
        data = {k: base64.b64encode(v).decode() for k, v in self.marks.items() if any(v)}
        json.dump({"version": 1, "marks": data}, open(T.MARKS, "w"), indent=1)

    def look(self):
        vals = [0, 100, 100, 0, 100, 100, 0, 100, 100, 0]
        try:
            nums = [int(x) for x in open(self.look_file).read().split()]
            if len(nums) >= 10:
                vals = nums[:10]
        except (OSError, ValueError, TypeError):
            pass
        return vals


class Handler(BaseHTTPRequestHandler):
    state = None

    def send(self, code, body, ctype="application/json"):
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        st = self.state
        if self.path in ("/", "/index.html"):
            self.send(200, open(os.path.join(HERE, "look_paint.html"), "rb").read(), "text/html; charset=utf-8")
        elif self.path == "/list":
            models = bool(st.assets and os.path.exists(os.path.join(st.assets, "gltf.py")))
            self.send(200, {"textures": [{"key": k, "title": st.title[k], "painted": k in st.marks and any(st.marks[k]),
                                          "model": f"/model/{k}/{T.BODY_FILES[int(k[4:])]}.gltf" if models and k.startswith("body") else None}
                                         for k in st.tex],
                            "look": st.look()})
        elif self.path.startswith("/model/"):
            # /model/body<n>/<file>: the body's glTF and its .bin
            parts = self.path[len("/model/"):].split("/", 1)
            if len(parts) != 2 or not parts[0].startswith("body") or parts[0] not in st.tex or "/" in parts[1] or ".." in parts[1]:
                self.send(404, {"error": "not found"})
                return
            ccs_file = T.BODY_FILES[int(parts[0][4:])] + ".CCS"
            with LOCK:
                gl = export_model(st.iso, st.assets, ccs_file)
            path = os.path.join(os.path.dirname(gl), parts[1]) if gl else None
            if not path or not os.path.exists(path):
                self.send(404, {"error": "no model"})
                return
            ctype = "model/gltf+json" if path.endswith(".gltf") else "application/octet-stream"
            self.send(200, open(path, "rb").read(), ctype)
        elif self.path.startswith("/texture/"):
            key = self.path[len("/texture/"):]
            if key not in st.tex:
                self.send(404, {"error": "no such texture"})
                return
            with LOCK:
                self.send(200, st.result(key))
        else:
            self.send(404, {"error": "not found"})

    def do_POST(self):
        st = self.state
        if not self.path.startswith("/marks/"):
            self.send(404, {"error": "not found"})
            return
        key = self.path[len("/marks/"):]
        body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))))
        if key not in st.tex:
            self.send(404, {"error": "no such texture"})
            return
        marks = base64.b64decode(body["marks"])
        if len(marks) != st.tex[key].w * st.tex[key].h:
            self.send(400, {"error": "wrong size"})
            return
        with LOCK:
            if any(marks):
                st.marks[key] = marks
            else:
                st.marks.pop(key, None)
            st.save_marks()
            self.send(200, st.result(key))

    def log_message(self, fmt, *args):
        pass


def main():
    args = sys.argv[1:]
    if not args:
        raise SystemExit(__doc__)
    port = int(args[args.index("--port") + 1]) if "--port" in args else 8765
    look = args[args.index("--look") + 1] if "--look" in args else None
    assets = args[args.index("--assets") + 1] if "--assets" in args else os.path.join(ROOT, "build", "asset-tools", "tools", "assets")
    Handler.state = State(args[0], look, assets)
    print(f"look painter: http://localhost:{port}/  (marks saved to {T.MARKS})", flush=True)
    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()


if __name__ == "__main__":
    main()
