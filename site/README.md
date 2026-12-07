# The project website

A static one-page site for players: `index.html`, `style.css` and `favicon.svg`. There's no build
step and nothing loaded from elsewhere (system fonts, inline SVG), so any static host serves it as
it is: GitHub Pages (from this folder), Netlify, Cloudflare Pages, or a plain web server.

Preview it locally:

```sh
python3 -m http.server -d site 8000   # then open http://localhost:8000
```

Rules for its content:

- No game imagery: no screenshots, logos, box art or the games' fonts and UI. Only the project's
  own visuals.
- No downloads and no links to the private repository until there's a public release. The
  "Release status" section says what's true now; update it when that changes.
- Keep the disclaimer in the footer and the FAQ: unofficial, not affiliated, no game data
  distributed, your own four discs needed.
- Claims follow what the builds do. When a feature lands or changes (requirements, platforms,
  online features), update the page with it.
