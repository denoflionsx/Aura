# Enhanced artwork

Two optional downloads made for [modern lighting](lighting.md), in **Aura Settings → Graphics → Enhanced artwork**:

| Download | Contents | Size |
|---|---|---|
| **HD textures** | Sharper textures for places, characters, items, menus and text | 4.6 GB |
| **Illustrated models** | Redrawn characters, monsters and cutscenes, with material maps and brush strokes | 1.2 GB |

Only the files for your disc's region and your language are fetched. If you change the language, the page offers what the new one needs as an update.

The illustrated bosses and cutscenes were made from the US discs and hold its words: attack names, title cards, the credits. On Japanese and Korean discs the game's own are used instead. A part made for the disc (`"for": ["disc:japanese"]`) is used whole.

You can play while a download runs, pause it, or close the game and continue later. It loads after a restart. Each download can be turned off or removed on the same page. Windows and Linux only.

The files are in `packs/`, beside `mods/`. They load before your mods, so any mod can replace them. `--no-mods` leaves them out.

## Online

The artwork only changes what you see, so players with and without it can play together, and servers don't ask for it. This holds for the official files only: each is checked against its SHA-256 when it arrives and again whenever its date or size changes. A file that no longer matches is deleted and offered again. The same artwork copied into `mods/` counts as a mod and has to match the [server's content](online.md).

## Making the downloads

`tools/artwork_packs.json` says which of the artists' zips belong to each download, their load order, and the language or region each is for.

```
python3 tools/artwork_packs.py SOURCES OUT --base BASE.ZIP
```

- `SOURCES` holds the artists' zips and `BASE.ZIP` is your own game data. Neither is changed.
- `OUT` gets `index.json` and the parts, each under 1 GB. Textures are divided by their hash, so an update only replaces the parts that changed.
- The build stops if a file would change anything but looks, such as a movement or a hit box.
- `--url URL` is for parts hosted somewhere other than beside `index.json`.

The game reads `https://dothack.online/packs/index.json`. Put everything from `OUT` in the website's `packs` folder: the zips first, `index.json` last. Every zip has its checksum in its name, so an update's files sit beside the old ones; delete the old ones a few days later. `tools/deploy.py` leaves the folder alone. The server has to support continuing a download (HTTP `Range`), as nginx does. Artwork and game data stay out of this repository.

`"for"` in the list names languages (`french`) or disc regions (`disc:korean`). Without it, a part is for everyone. A pack with a `format` above the game's asks for a newer Aura.
