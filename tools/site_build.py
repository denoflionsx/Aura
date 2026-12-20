#!/usr/bin/env python3
"""Build the Aura site, modding wiki and browser player."""

import argparse
import html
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

PLAYER_FILES = ("index.html", "boot.js", "audio_worklet.js", "zip.js", "imoq.js", "imoq.wasm")
DESTINATION_MARKER = ".aura-site"


def downloads(site, page, manifest):
    release = package.read_manifest(manifest)
    copied = False
    for platform in package.TARGETS:
        if platform not in release:
            continue
        item = release[platform]
        filename = item["url"]
        shutil.copy2(manifest.parent / filename, site)
        marker = f'data-dl="{platform}"'
        if page.count(marker) != 1:
            raise SystemExit(f"Expected one {marker} link in site/index.html")
        size = (item["size"] + 1048575) // 1048576
        page = page.replace(marker, f'{marker} href="{filename}" data-size="{size} MiB"')
        copied = True
    if copied:
        shutil.copy2(manifest, site / "downloads.json")
        page = page.replace("Downloads unavailable", "Build " + release["commit"][:7])
    return page


def credits(site):
    licenses.collect(site)
    folder = site / "licenses"
    links = "\n".join(
        f'<li><a href="{html.escape(path.name)}">{html.escape(path.stem)}</a></li>'
        for path in sorted(folder.glob("*.txt"))
    )
    page = f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Licenses · Aura</title>
<link rel="icon" href="../favicon.svg" type="image/svg+xml">
<link rel="stylesheet" href="../style.css">
</head>
<body class="credits">
<main class="desk">
  <div class="window body">
    <a href="../">← Aura</a>
    <h1>Licenses</h1>
    <p>These notices cover the browser player. Desktop archives include their own licenses.</p>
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
        page = downloads(site, page, manifest)
    (site / "index.html").write_text(page, encoding="utf-8")
    count, missing = site_wiki.build(source / "wiki", site / "wiki")
    if missing:
        raise SystemExit("Missing wiki pages: " + ", ".join(missing))
    ui_mods.publish(site / "mods")  # (what the game's mod update checks read)
    player = site / "play"
    player.mkdir()
    for name in PLAYER_FILES:
        shutil.copy2(web / name, player)
    credits(site)
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--web", type=Path, default=ROOT / "build/web-release")
    parser.add_argument("--out", type=Path, default=ROOT / "build/site")
    parser.add_argument("--manifest", type=Path, help="downloads.json beside the desktop archives")
    args = parser.parse_args()
    out = args.out.resolve()
    web = args.web.resolve()
    if out == ROOT or out in ROOT.parents or out in web.parents or out.is_relative_to(web):
        parser.error("Choose a separate output directory.")
    if out.exists() and any(out.iterdir()) and not (out / DESTINATION_MARKER).is_file():
        parser.error(f"{out} is not empty. Choose a new output directory.")
    missing = [name for name in PLAYER_FILES if not (web / name).is_file()]
    if missing:
        parser.error(f"{web} is missing {', '.join(missing)}. Build web-release first.")
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as temp:
        site = Path(temp) / "site"
        site.mkdir()
        pages = assemble(site, web, args.manifest)
        (site / DESTINATION_MARKER).touch()
        if out.exists():
            shutil.rmtree(out)
        site.rename(out)
    print(f"{out} includes the browser player and {pages} wiki pages.")


if __name__ == "__main__":
    main()
