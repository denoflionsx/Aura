#!/usr/bin/env python3
"""Build the Aura site, wiki, browser player and optional native downloads."""

import argparse
import html
import json
import shutil
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import licenses
import package
import site_wiki
import ui_mods

PLAYER = ("index.html", "boot.js", "audio_worklet.js", "zip.js", "imoq.js", "imoq.wasm")


def downloads(site, page, manifest, key):
    release = package.read_manifest(manifest)
    shutil.copy2(manifest, site)
    for platform in (*package.TARGETS, package.ANDROID):
        if platform not in release:
            continue
        item = release[platform]
        shutil.copy2(manifest.parent / item["url"], site)
        marker = f'data-{key}="{platform}"'
        if page.count(marker) != 1:
            raise SystemExit(f"Expected one {marker} link in site/index.html")
        size = (item["size"] + 1048575) // 1048576
        page = page.replace(marker, f'{marker} href="{item["url"]}" data-size="{size} MiB"')
    if key == "dl":
        page = page.replace("Downloads unavailable", "Test build " + release["commit"][:7])
    return page


def mod_cards(page, folder):
    """The official mods (mods/index.json, tools/ui_mods.py) as cards on the page."""
    marker = "<!-- mods: tools/site_build.py -->"
    if page.count(marker) != 1:
        raise SystemExit(f"Expected one {marker} in site/index.html")
    cards = []
    for mod in json.loads((folder / "index.json").read_text(encoding="utf-8"))["mods"]:
        name, version, about, url = (html.escape(mod[key]) for key in ("name", "version", "about", "url"))
        cards.append(f"""<article class="tile">
        <h3>{name} <small>{version}</small></h3>
        <p>{about}</p>
        <a class="btn" href="mods/{url}" download aria-label="Download {name}">Download ZIP ({mod["size"] / 1e6:.1f} MB)</a>
      </article>""")
    return page.replace(marker, "\n      ".join(cards))


def credits(site):
    licenses.collect(site)
    folder = site / "licenses"
    links = "\n".join(f'<li><a href="{html.escape(path.name)}">{html.escape(path.stem)}</a></li>' for path in sorted(folder.glob("*.txt")))
    page = f"""<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Licenses · Aura</title>
<link rel="stylesheet" href="../style.css">
<body class="credits">
<main class="desk">
  <div class="window body">
    <a href="../">← Aura</a>
    <h1>Licenses</h1>
    <p>These notices cover the browser player. Desktop and server archives include their own licenses.</p>
    <ul class="list">{links}</ul>
  </div>
</main>
</body>
</html>
"""
    (folder / "index.html").write_text(page, encoding="utf-8")


def assemble(site, web, manifest):
    source = ROOT / "site"
    for name in ("style.css", "favicon.svg", "saves.html"):
        shutil.copy2(source / name, site)
    page = (source / "index.html").read_text(encoding="utf-8")
    if manifest:
        page = downloads(site, page, manifest, "dl")
        server = manifest.with_name("server-update.json")
        if server.is_file():
            page = downloads(site, page, server, "server")
    ui_mods.publish(site / "mods")  # (what the game's mod update checks and Get mods read)
    (site / "index.html").write_text(mod_cards(page, site / "mods"), encoding="utf-8")
    count, missing = site_wiki.build(source / "wiki", site / "wiki")
    if missing:
        raise SystemExit("Missing wiki pages: " + ", ".join(missing))
    (site / "play").mkdir()
    for name in PLAYER:
        shutil.copy2(web / name, site / "play")
    credits(site)
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--web", type=Path, default=ROOT / "build/web-release")
    parser.add_argument("--out", type=Path, default=ROOT / "build/site")
    parser.add_argument("--manifest", type=Path, help="update.json beside the release archives and optional server-update.json")
    args = parser.parse_args()
    out = args.out.resolve()
    if out in args.web.resolve().parents or out == args.web.resolve():
        parser.error("The output directory must be separate from the player build.")
    if out.exists() and any(out.iterdir()) and not (out / ".aura-site").is_file():
        parser.error(f"{out} is not empty. Choose a new output directory.")
    missing = [name for name in PLAYER if not (args.web / name).is_file()]
    if missing:
        parser.error(f"{args.web} is missing {', '.join(missing)}. Build web-release first.")
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as temp:
        site = Path(temp) / "site"
        site.mkdir()
        pages = assemble(site, args.web, args.manifest)
        (site / ".aura-site").touch()
        if out.exists():
            shutil.rmtree(out)
        site.rename(out)
    print(f"{out} includes the player and {pages} wiki pages.")


if __name__ == "__main__":
    main()
