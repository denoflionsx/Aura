#!/usr/bin/env python3
"""Preview Aura on localhost. Optionally serve a local base.zip with byte ranges."""

import argparse
import functools
import http.server
import re
from pathlib import Path


def byte_range(header, size):
    match = re.fullmatch(r"bytes=([0-9]*)-([0-9]*)", header)
    if match is None or not any(match.groups()):
        raise ValueError("Invalid byte range")
    first, last = match.groups()
    start = int(first) if first else max(0, size - int(last))
    end = min(int(last) + 1, size) if first and last else size
    if start >= end:
        raise ValueError("Range outside file")
    return start, end


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      ".wasm": "application/wasm", ".js": "text/javascript"}

    def __init__(self, *args, base=None, **kwargs):
        self.base = base
        super().__init__(*args, **kwargs)

    def send_head(self):
        self.remaining = None
        if not self.base or self.path.partition("?")[0] != "/base.zip":
            return super().send_head()
        try:
            size = self.base.stat().st_size
            stream = self.base.open("rb")
        except OSError:
            self.send_error(404)
            return None
        header = self.headers.get("Range")
        try:
            start, end = byte_range(header, size) if header else (0, size)
        except ValueError:
            stream.close()
            self.send_response(416)
            self.send_header("Content-Range", f"bytes */{size}")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return None
        stream.seek(start)
        self.remaining = end - start
        self.send_response(206 if header else 200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(self.remaining))
        if header:
            self.send_header("Content-Range", f"bytes {start}-{end - 1}/{size}")
        self.end_headers()
        return stream

    def copyfile(self, source, output):
        if self.remaining is None:
            return super().copyfile(source, output)
        while self.remaining:
            chunk = source.read(min(self.remaining, 1 << 20))
            if not chunk:
                break
            output.write(chunk)
            self.remaining -= len(chunk)

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dir", nargs="?", type=Path, default=Path(__file__).resolve().parents[1] / "build/web")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--base", type=Path, help="local archive for /?base=/base.zip")
    args = parser.parse_args()
    if not args.dir.is_dir():
        parser.error(f"No site at {args.dir}")
    if args.base and not args.base.is_file():
        parser.error(f"No archive at {args.base}")
    handler = functools.partial(Handler, directory=args.dir.resolve(), base=args.base)
    with http.server.ThreadingHTTPServer(("127.0.0.1", args.port), handler) as server:
        print(f"Serving {args.dir.resolve()} at http://localhost:{server.server_port}/", flush=True)
        server.serve_forever()


if __name__ == "__main__":
    main()
