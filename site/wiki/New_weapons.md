# New weapons

A mod can add weapons to the game's own, with a `weapons.json` at its root. They work like any weapon: they can be bought, worn, sold, stored and saved.

> **Note** Only the online builds read `weapons.json`. To play online with added weapons, the server and every player need the same mod ([Online](#online)).

## weapons.json

```json
{ "weapons": [
  { "id": "moonlit_fangs", "name": "Moonlit Fangs", "class": "Twin Blade", "level": 7,
    "model": "cwdhmoon",
    "stats": { "Physical attack": 18, "Physical accuracy": 5, "Darkness": 3 },
    "effects": { "Critical Hit": 10 },
    "skills": ["Tiger Claws"],
    "glow": "Darkness",
    "price": 1200, "shops": ["Delta"],
    "description": "Bright as a quiet lake." }
] }
```

| Field | Meaning |
|---|---|
| `id` | The weapon's own name in saves: up to 31 letters, digits, `_`, `-` or `.`. **Never change it** once people play with the mod. |
| `name` | The name in the menus, up to 16 plain characters. |
| `class` | Who uses it, by name or number: Twin Blade (0), Blademaster (1), Heavy Blade (2), Heavy Axeman (3), Long Arm (4), Wavemaster (5). |
| `model` | The weapon's file under `equip/`: one of the game's (`cwdhsw00`) or one the mod brings. |
| `level` | The level its description shows, 1 to 99 (1 by default). As with the game's weapons, the class alone decides who can wear it. |
| `stats` | What it adds, as the menus show it: `Physical attack`, `Physical defense`, `Physical accuracy`, `Physical evade`, the same four with `Magical`, the elements `Earth`, `Water`, `Fire`, `Wood`, `Thunder`, `Darkness`, and `Spirit` and `Body` (resistances). From -999 to 999. |
| `effects` | `Life Drain`, `Skill Drain`, `Critical Hit`, `Death` and `No Damage`. The game's weapons have 5 to 15. |
| `skills` | Up to three skills it gives, by English name or number. |
| `glow` | A glow on the blade: `Plain` or an element. None by default. |
| `price` | What a shop asks. It pays half. |
| `shops` | The root towns whose weapon shop sells it: `Delta`, `Theta`, `Lambda`, `Sigma`, `Omega`. A shop holds 64 weapons in all. |
| `description` | The middle line of its description, up to 30 plain characters. |

Only `id`, `name`, `class` and `model` are needed. A weapon with a mistake is left out, and the game's log says why, on a line that starts with `[weapons]`.

## A model of its own

1. Unpack a weapon of the same class ([[Models]]).
2. Copy its folder into the mod under a new name, such as `DATA/DATA.BIN/equip/CWDHMOON.CCS/`: up to 23 letters, digits or `_`, and not a name the disc uses.
3. Change its model and textures.
4. Put the name in `model`.

The names inside the file follow the folder's name by themselves. A Twin Blade's file holds a model for each hand, so start from another Twin Blade's. A model that's missing or doesn't fit is replaced by the class's first weapon's.

A new model keeps its own colours. One of the game's takes the character's clothing colour, as in the game.

## Saves

A save keeps the weapon by its `id` alone, so other mods and the load order don't matter. If two mods add the same `id`, the later one's weapon is used.

Without the mod, the weapon shows as **Missing weapon**. It stays in the save, can't be put on, and comes back with the mod.

> **Warning** Don't take a save with added weapons to a PS2 or a PS2 emulator: the original game doesn't check for weapons it doesn't know.

## Online

The server and every player need the same `weapons.json`. A player without it can get it from the server when joining ([[Mods_online]]). A game you host shares your own mods' weapons with its server by itself. A dedicated server takes the mod's folder with `--mods`, or a `mods` line in its options file.

Added weapons then work like the game's: server characters keep them, players trade them, and staff can `give` them by name.

If a server drops the mod, its players keep their weapons as **Missing weapon** until the mod is back.

## See also

- [[Models]]
- [[New_bodies]]
- [[Mod_folders]]
- [[Mods_online]]
