# Aura Setup Guide

## Required software

- Aura built with Archipelago support. No release has it yet: it's on the
  `archipelago` branch of [Aura's repository](https://github.com/denoflionsx/Aura/tree/archipelago),
  built as [docs/building.md](https://github.com/denoflionsx/Aura/blob/archipelago/docs/building.md)
  says (with `-DIMOQ_BUILD_GAME=ON`). Use all four disc images from one region
  (US, PAL, JP or KR) to build `base.zip`. Only Aura's built-in multiplayer hosting
  requires a US base. Change text languages in **PC Settings → Game → Language**.
- Archipelago 0.6 or later, from the [Archipelago releases page](https://github.com/ArchipelagoMW/Archipelago/releases).
- `aura.apworld`, built from the same branch: `python3 archipelago/build_apworld.py`
  writes `archipelago/build/aura.apworld`.

## Installing the world

Double-click `aura.apworld`, or copy it into Archipelago's `custom_worlds` folder.

## Creating a YAML

Make a player options file with the Archipelago Launcher's "Generate Template
Options", or write one by hand:

```yaml
name: YourName
game: Aura
Aura:
  volumes: vol_1              # vol_1, vol_1_and_2, or vol_2 (for a save past Vol. 1)
  shuffle_data_drain: true    # Data Drain is an item; the story after MG0150 needs it
  progressive_sprint: true    # two Progressive Sprint items: L3 (F) toggles a run
  trap_percentage: 10         # how much of the filler is traps (0-100)
```

`Aura: {}` takes these defaults.

## Connecting

On the desktop, open Options, then PC Settings, then Archipelago. Type the room's
address in Server, your slot's name in Slot name, and the password if the room has
one, then choose Connect. Status shows what the connection is doing. Disconnect
ends it; Connect again uses the settings as they are now.

The page saves these in `imoq.ini`, beside the game, and the game connects with
them at every start. You can also write them there yourself:

```ini
archipelago-server = archipelago.gg:38281
archipelago-slot = YourName
archipelago-password =
```

Use the address and port the room's page shows. Rooms on archipelago.gg use secure
connections (`wss://`); a server address without `wss://` or `ws://` tries a secure
connection first and then a plain one, so either kind of room works.

Start Aura and load (or start) the save to play the seed with. The first save
that loads into The World, or gets an item from an event, while the room is
connected belongs to that room from then on. With `volumes: vol_2`, load a save that has
finished Vol. 1. A save of another room keeps its
items to itself.

Secure connections use the system's own TLS (Windows, or OpenSSL on Linux) and
check the server's certificate. The browser version uses the browser's own connection;
from a page served over https it can join only `wss://` rooms, which archipelago.gg's are.
