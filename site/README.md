# The project website (Aura)

The site of Aura. A static
one-page site for players: `index.html`, `style.css` and `favicon.svg`, with the browser
player (docs/web.md) at `play/`. There's nothing loaded from elsewhere (system fonts, inline SVG).

The look is an OS desktop after the games' fictional ALTIMIT OS (a fan style guide for it set the
palette, shapes and type): a rail of applications on the left, each section a window with a title
bar, a taskbar with a clock at the bottom, and an orange and brown palette over a scanlined
wallpaper. Shapes are polygons: rectangles with cut corners, hexagons, paired triangles. The colours
are tokens at the top of `style.css`.

## Building and serving

```sh
cmake --build build/web-release            # the browser player (docs/web.md)
python3 tools/site_build.py                # build/site: the site, with the player in play/
python3 tools/web_serve.py build/site --port 8090   # preview: http://localhost:8090/
```

Copy `build/site` to the server. The player needs HTTPS (or localhost) and cross-origin isolation
on `/play/`: the headers `Cross-Origin-Opener-Policy: same-origin` and
`Cross-Origin-Embedder-Policy: require-corp`. `Caddyfile.example` is a Caddy site that sends them.

## Rules for its content

- No game imagery: no screenshots, logos, box art or the games' fonts and UI. Only the project's
  own visuals; the ALTIMIT look is evoked by colours and shapes, not copied art.
- No game data, ever: the player builds it from the visitor's own disc images, in their browser.
- No links to the private repository until there's a public release. The native test builds are
  hosted beside the site (the packages and `update.json` at the site's root); the Download window
  links them and follows `update.json`, so a new build needs no page change unless its requirements
  do. The "Release status" window says what's true now; update it when that changes.
- Keep the disclaimer in the footer and the FAQ: unofficial, not affiliated, no game data
  distributed, your own four discs needed.
- Claims follow what the builds do. When a feature lands or changes (requirements, platforms,
  the browser player), update the page with it.

## The modding wiki

`wiki/` is a separate set of pages linked from the Mods window: the modding documentation for
players, in a wiki's layout and the site's look. Each page is a Markdown file in `site/wiki/`
(`index.md` the main page, `sidebar.md` the navigation on every page, `wiki.css` the style);
`tools/site_wiki.py` turns them into HTML when `tools/site_build.py` runs, and warns about a
`[[Page]]` link with no page. Links between pages are `[[Page]]`, `[[Page|text]]` and
`[[Page#heading|text]]`.

The Lua API pages (`Lua_*.md`, and most of `UI_mods.md`) were cut from `docs/ui-mods-api.md`.
When the API changes, change both. The same content rules apply as for the site: no links to the
private repository, and say what the builds do now.
