#!/usr/bin/env python3
"""Assembles the website (site/) with the browser player (docs/web.md) for a web server:

    python3 tools/site_build.py [--web build/web-release] [--out build/site]

OUT gets site/'s files at its root, the modding wiki (site/wiki/*.md, tools/site_wiki.py) as
HTML in OUT/wiki/, and the player's six files in OUT/play/. The player needs
cross-origin isolation (SharedArrayBuffer, for its threads), so the server must send these on
/play/ (site/Caddyfile.example does it for Caddy):

    Cross-Origin-Opener-Policy: same-origin
    Cross-Origin-Embedder-Policy: require-corp

Preview the result with the same headers: python3 tools/web_serve.py build/site --port 8090,
then open http://localhost:8090/ (the player is at /play/).
"""
import argparse
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import site_wiki  # noqa: E402

PLAYER = ["index.html", "boot.js", "audio_worklet.js", "zip.js", "imoq.js", "imoq.wasm"]
SITE_SKIP = {"README.md", "Caddyfile.example", "wiki"}


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--web", default=os.path.join(root, "build", "web-release"), help="the browser build (preset web-release)")
    ap.add_argument("--out", default=os.path.join(root, "build", "site"), help="where the site is assembled")
    args = ap.parse_args()

    missing = [f for f in PLAYER if not os.path.isfile(os.path.join(args.web, f))]
    if missing:
        sys.exit(f"{args.web} has no {', '.join(missing)}: build it first (cmake --build {args.web})")
    out = os.path.abspath(args.out)
    if out == root or not out.startswith(os.path.join(root, "build") + os.sep) and os.path.exists(out) and os.listdir(out):
        # (only an empty or missing folder, or one under build/, is replaced)
        sys.exit(f"{out}: not under build/ and not empty; choose another --out")
    if os.path.isdir(out):
        shutil.rmtree(out)
    os.makedirs(os.path.join(out, "play"))

    site = os.path.join(root, "site")
    for name in sorted(os.listdir(site)):
        if name in SITE_SKIP:
            continue
        src = os.path.join(site, name)
        (shutil.copytree if os.path.isdir(src) else shutil.copy2)(src, os.path.join(out, name))
    pages, missing = site_wiki.build(os.path.join(site, "wiki"), os.path.join(out, "wiki"))
    for stem in missing:
        print(f"warning: wiki: a link to [[{stem}]], which has no page")
    total = 0
    for name in PLAYER:
        shutil.copy2(os.path.join(args.web, name), os.path.join(out, "play", name))
        total += os.path.getsize(os.path.join(out, "play", name))
    print(f"{out}: the site, {pages} wiki pages in wiki/, and the player in play/ ({total / 1e6:.1f} MB)")


if __name__ == "__main__":
    main()
