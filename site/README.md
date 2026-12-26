# Aura website

Edit `index.html` and `style.css` here. The player lives in [port/web](../port/web/).
Keep the site free of disc assets, private links and game data (screenshots of official mods in `shots/` are fine).

## Preview

Build [web-release](../docs/web.md), then run these commands from the repository root.

```sh
python3 -I tools/site_build.py --manifest dist/release/update.json
python3 -I tools/web_serve.py build/site --port 8090
```

Visit <http://localhost:8090/>. Omit `--manifest` to preview without downloads.
The builder copies the listed Windows and Linux archives for x64 and ARM64, and the Android app.
Keep `server-update.json` and its archives beside `update.json` to include the server downloads.
`tools/package.py` writes its manifest to `dist/update.json` unless you pass `--out`.

Serve `build/site` over HTTPS. The player needs cross-origin isolation under `/play/`.
See [Caddyfile.example](Caddyfile.example).

The Mods page (`mods.html`, served as `mods/`) has a card for each official mod. The cards come from `examples/ui-mods/listing.json` and each mod's `mod.json`. Each
needs two pictures in `shots/`, 16:9 JPEGs: `NAME-hud.jpg` in a field and `NAME-menu.jpg` with a menu
open. Show Kite, not a player's name, and no overlapping windows. Retake them when a mod's look changes.

The site's `mods/` folder has the update file and archive of each mod in `examples/ui-mods` with a
`mod.json`: the game looks there for newer versions. Upload it with the rest. The build stops when a
mod changed without a new version ([how to release one](../docs/ui-mods-api.md#versions-and-updates)).

## Wiki

Edit the Markdown files in [wiki/](wiki/). `sidebar.md` supplies the navigation.
Use `[[Page]]`, `[[Page|label]]` or `[[Page#heading|label]]` for links.
Keep the Lua pages in sync with [the API reference](../docs/ui-mods-api.md).
