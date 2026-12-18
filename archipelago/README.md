# Archipelago world

`aura/` is Aura's [Archipelago](https://archipelago.gg) world. First version: Vol. 1,
items only. The items Vol. 1's events give the player are shuffled. Event areas,
treasure and Data Drain stay as they are. The game-side client isn't written yet.

- `export_world.py BASE` writes `aura/data.py` from a Studio-unpacked base: the
  event scripts (through `mmo/data`'s event dumper), the item tables and the
  protected areas' virus cores. Ids come from the game's own numbers, so they stay
  the same on every export:
  - item: category * 1000 + id + 1
  - location: event group * 100000 + category * 1000 + id + 1
- `build_apworld.py` packs `build/aura.apworld`, with the manifest fields
  Archipelago needs from 0.7.0 on.

## Testing

Archipelago 0.6.9 needs Python 3.12 or 3.13.

```
git clone --depth 1 https://github.com/ArchipelagoMW/Archipelago.git src
uv venv -p 3.13 venv
grep -vi kivy src/requirements.txt > req.txt   # the GUI packages don't build headless
VIRTUAL_ENV=$PWD/venv uv pip install -r req.txt pytest requests
ln -s <this repo>/archipelago/aura src/worlds/aura
cd src
../venv/bin/python -m pytest worlds/aura/test
SKIP_REQUIREMENTS_UPDATE=1 ../venv/bin/python Generate.py --player_files_path ../players --outputpath ../out --spoiler 2
```

`../players` holds one YAML per player, for example `name: Kite`, `game: Aura`, `Aura: {}`.
To check the packed file, put `build/aura.apworld` in `src/custom_worlds/` in place of the link.
