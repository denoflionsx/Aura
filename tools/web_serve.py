#!/usr/bin/env python3
"""Serves the browser build (docs/web.md, stage 2) on http://localhost:PORT with the headers that
cross-origin isolation needs (SharedArrayBuffer, so the game's threads): COOP and COEP.

    python3 tools/web_serve.py [build/web] [--port 8080] [--base /path/to/base.zip]

With --base, the game data is also served at /base.zip (with byte ranges), and the page opened as
http://localhost:8080/?base=base.zip reads it from there instead of asking for the file.

Only for testing on this machine: it listens on localhost.
"""
import argparse
import functools
import http.server
import os


BASE_PATH = None


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      ".wasm": "application/wasm", ".js": "text/javascript"}

    def do_HEAD(self):
        if self.path.split("?")[0] == "/base.zip" and BASE_PATH:
            return self.send_base(head=True)
        return super().do_HEAD()

    def do_GET(self):
        if self.path.split("?")[0] == "/base.zip" and BASE_PATH:
            return self.send_base(head=False)
        return super().do_GET()

    def send_base(self, head):
        size = os.path.getsize(BASE_PATH)
        start, end = 0, size - 1
        ranged = False
        header = self.headers.get("Range")
        if header and header.startswith("bytes="):
            first, _, last = header[6:].partition("-")
            start = int(first) if first else 0
            end = min(int(last), size - 1) if last else size - 1
            ranged = True
        self.send_response(206 if ranged else 200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(end - start + 1))
        if ranged:
            self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
        self.end_headers()
        if head:
            return
        with open(BASE_PATH, "rb") as f:
            f.seek(start)
            left = end - start + 1
            while left > 0:
                chunk = f.read(min(left, 1 << 20))
                if not chunk:
                    break
                self.wfile.write(chunk)
                left -= len(chunk)

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("dir", nargs="?", default=os.path.join(os.path.dirname(__file__), "..", "build", "web"))
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--base", help="base.zip to serve at /base.zip")
    args = parser.parse_args()
    global BASE_PATH
    BASE_PATH = os.path.abspath(args.base) if args.base else None
    handler = functools.partial(Handler, directory=os.path.abspath(args.dir))
    with http.server.ThreadingHTTPServer(("localhost", args.port), handler) as server:
        print(f"Serving {os.path.abspath(args.dir)} at http://localhost:{args.port}/")
        server.serve_forever()


if __name__ == "__main__":
    main()
