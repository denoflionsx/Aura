# Aura Setup Guide

## Required software

- Aura (the game build with Archipelago support), set up with your own disc.
- Archipelago, from the [Archipelago releases page](https://github.com/ArchipelagoMW/Archipelago/releases).
- `aura.apworld`, which comes with Aura.

## Installing the world

Double-click `aura.apworld`, or copy it into Archipelago's `custom_worlds` folder.

## Creating a YAML

Make a player options file with the Archipelago Launcher's "Generate Template
Options", or write one by hand:

```yaml
name: YourName
game: Aura
Aura: {}
```

## Connecting

Add the room to `imoq.ini`, beside the game:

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
connected belongs to that room from then on. A save of another room keeps its
items to itself.

Secure connections use the system's own TLS (Windows, or OpenSSL on Linux) and
check the server's certificate. The browser version doesn't connect yet.
