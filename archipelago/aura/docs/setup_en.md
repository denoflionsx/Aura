# Aura Setup Guide

## Required software

- Aura built with Archipelago support. No release has it yet: it's on the
  `archipelago` branch of [Aura's repository](https://github.com/denoflionsx/Aura/tree/archipelago),
  built as [docs/building.md](https://github.com/denoflionsx/Aura/blob/archipelago/docs/building.md)
  says (with `-DIMOQ_BUILD_GAME=ON`). Use all four disc images from one region
  (US, PAL, JP or KR) to build `base.zip`. To play alone or host you need the US set,
  as Aura's server needs it; to join someone's server any region works. Change text languages in **Aura Settings → Game → Language**.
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
  volumes: vol_1              # see below
  shuffle_data_drain: true    # Data Drain is an item; the story after MG0150 needs it
  progressive_sprint: true    # two Progressive Sprint items: L3 (F) toggles a run
  trap_percentage: 10         # how much of the filler is traps (0-100)
```

`Aura: {}` takes these defaults.

`volumes` picks what your slot plays. The goal is the last volume's ending.

| `volumes` | Start from |
|---|---|
| `vol_1`, `vol_1_and_2`, `vol_1_to_3`, `vol_1_to_4` | A new game, or a save in Vol. 1 |
| `vol_2`, `vol_2_and_3`, `vol_2_to_4` | A save that has finished Vol. 1 |
| `vol_3`, `vol_3_and_4` | A save that has finished Vol. 2 |
| `vol_4` | A save that has finished Vol. 3 |

A save joins the room when you first sign in to The World with it. What it did before that
isn't a check, and that includes mail and message board posts you read on the desktop. So
sign in once before you read anything new.

## Connecting

Aura plays Archipelago through a server, which connects to the room for everyone on it. On
Windows and Linux your own game can start that server. In a browser or on Android, join
someone else's.

On the desktop, open **Options → Aura Settings → Archipelago**.

### Playing alone, or hosting (Windows and Linux)

1. Type your slot's name in **Slot name**.
2. Type the room's address and port in **Room**, as the room's page shows them, and its
   password in **Room password** if it has one.
3. Choose **The World**:
   - **Play offline** plays the room alone. Your game starts a server that only this PC can
     reach.
   - **Host a game** lets others join you. They need no room address or password.

A room changed while your server runs is used the next time you host.

### Joining a server

Type only your slot's name in **Slot name**, then join the server from **The World**. The
server's owner has set the room. **Status** says so if the server has none.

On a server with a room the page also has **Connect**, to use a slot name you have just
changed, and **Disconnect**, to play on without your slot.

### Your save

Load (or start) the save to play the seed with. The first save that enters The World, or gets
an item from an event, while your slot is connected belongs to that room from then on. Load
one that fits your `volumes` (see the table above). A save of another room keeps its
items to itself. To play another save without the room, clear **Slot name** first.

### Settings file

The page saves these in `imoq.ini`, beside the game:

```ini
archipelago-slot = YourName
archipelago-server = archipelago.gg:38281
archipelago-password =
```

An address without `wss://` or `ws://` tries a secure connection first and then a plain one.
Rooms on archipelago.gg are secure. To run a dedicated server with a room, see the
[server guide](https://github.com/denoflionsx/Aura/blob/archipelago/docs/mmo-admins.md).
