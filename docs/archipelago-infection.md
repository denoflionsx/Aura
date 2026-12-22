# Archipelago-Infection

[Archipelago-Infection](https://github.com/isaiahfuller/Archipelago-Infection) is an
[Archipelago](https://archipelago.gg) world for .hack//Infection, made for the PS2 game in PCSX2.
Aura can take PCSX2's place: its client and world work with it unchanged.

## Playing

1. Install Archipelago-Infection's client and make or join a room, as its own guide says.
2. In Aura, open **Aura Settings → Game** and turn on **Infection Archipelago**. Restart Aura.
3. Close PCSX2. Both answer at the same place, and the first one started gets it.
4. Log in to The World with **Play offline**, in a new Vol. 1 game or one still in Vol. 1.
5. Start the client and connect it to the room. "Archipelago client connected" shows in Aura.

Things to know:

- The first time the client connects, the loaded save becomes an Archipelago-Infection save. Keep a
  copy if you want to go on with it the usual way.
- Such a save has Infection's own party trades and Mac Anu weapon shop, since the client's checks go
  by the place in those lists. It stays in Vol. 1 after the ending, for the Parasite Dragon goal.
- Items arrive in the storage (the Elf's Haven), key items straight to Kite.
- One save belongs to one room.
- It doesn't work on servers, in the browser or on Android. Saves made in PCSX2 aren't supported.
- The client's own problems are best reported to its project; tell it you play on Aura.

`archipelago-infection = true` in `imoq.ini` is the same setting. A number there listens on that TCP
port instead.

## How it works

The client talks to PCSX2 over PINE: "read" and "write" at PS2 addresses. `port/ps2/pine_server.cpp`
answers it on 127.0.0.1:28011 (Windows) or `$XDG_RUNTIME_DIR/pcsx2.sock` (elsewhere) as
SLUS-20267, and `port/game/infection_ap.cpp` turns each address into the game's own data:

- The save, at 0xA3F9D0, has the same layout in all four volumes, so most of it needs nothing. Key
  items and the storage are the game's running copies (`savext.cpp`).
- 0xA47E04 to 0xA47E27, where the client keeps its flags, is spare in Infection but holds race times
  here: those bytes are kept in `ccSaveData::reserved` instead.
- The code the client patches into the PS2 game goes nowhere. Aura does what the patches do: shows the
  messages, and lets key items be offered in trades.
- Any other address reads 0 and keeps nothing.
- Until a save it may play is loaded, the overlay number reads 0, and the client waits.

`port/game/infection_tables.inc` holds Infection's lists (`tools/gen_infection_tables.py`).

Written against Archipelago-Infection v0.2.1. If a later version uses new addresses, they go in
`game_infection_memory`.
