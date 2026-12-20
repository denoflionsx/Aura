# Aura website

Edit `index.html` and `style.css`. The player lives in [port/web](../port/web/).

Build [web-release](../docs/web.md), then preview from the repository root.

```sh
python3 -I tools/site_build.py --manifest dist/downloads.json
python3 -I tools/web_serve.py build/site --port 8090
```

Visit <http://localhost:8090/>. Omit `--manifest` to preview without desktop downloads.
Keep the archives beside the manifest that `tools/package.py` writes.

Serve `build/site` over HTTPS with cross-origin isolation under `/play/`. See
[Caddyfile.example](Caddyfile.example). Keep disc images and game data outside the site.

The site's `mods/` folder has the update file and archive of each mod in `examples/ui-mods` with a
`mod.json`: the game looks there for newer versions. Upload it with the rest. The build stops when a
mod changed without a new version ([how to release one](../docs/ui-mods-api.md#versions-and-updates)).

## Wiki

Edit Markdown in `wiki/`. The sidebar is `wiki/sidebar.md`. Use `[[Page]]`,
`[[Page|label]]` and `[[Page#heading|label]]` for links. Keep Lua pages in sync with
[the API reference](../docs/ui-mods-api.md).
