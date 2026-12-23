# Aura and Archipelago: an overview for randomizer developers

This page is the starting point for working on Aura's Archipelago support. Aura is a
source port of the four US PlayStation 2 *.hack* games (see the [repository
README](../README.md)). The Archipelago world covers all four, **Infection**, **Mutation**,
**Outbreak** and **Quarantine**: the Volumes option picks one, or several in a row. Each part
links on to the page with the details: [README.md](README.md) for this folder,
[en_Aura.md](aura/docs/en_Aura.md) for players and [setup_en.md](aura/docs/setup_en.md)
for setup.

## Status

- **Where it lives:** the `archipelago` branch of
  [denoflionsx/Aura](https://github.com/denoflionsx/Aura). It isn't merged and isn't in
  any release yet, so you build the game client and the `.apworld` from this branch.
- **Archipelago versions:** written and tested against Archipelago 0.6.9. The manifest
  ([archipelago.json](aura/archipelago.json)) asks for 0.6.0 or later and has the fields
  0.7.0 needs.
- **Game name:** the world's game is called "Aura", the project's public name, not
  ".hack//Infection". This is a deliberate choice: the world plays Aura's own build, not
  the PS2 disc.
- **Tests:** the world's 134 tests pass, seeds generate, and each feature below was tested
  live against a local room with the Windows build (see "Testing" in
  [README.md](README.md)). Gaps are listed under "Not verified yet".

## The pieces

| Part | Where | What it does |
|---|---|---|
| The world | [aura/](aura/) | Options, the item pool, logic, tests and the two web pages. |
| Game data | [aura/data.py](aura/data.py) | Generated; don't edit it by hand. It holds the items, locations and filler weights, and for each choice of volumes (`SETS`) its pool, what each location needs, and the goal. |
| Exporter | [export_world.py](export_world.py) | Writes `data.py` from the game's own data (see "Regenerating the data"). |
| Packer | [build_apworld.py](build_apworld.py) | Builds `archipelago/build/aura.apworld`. |
| Connection | [mmo/server/src/archipelago.rs](../mmo/server/src/archipelago.rs), [slots.rs](../mmo/server/src/slots.rs) | The server's WebSocket client and the protocol, one thread per slot, and what games and server tell each other. |
| Runtime | [port/net/archipelago.cpp](../port/net/archipelago.cpp) | The game's end of that, and the Aura Settings > Archipelago page. |
| Game client | [port/game/archipelago.cpp](../port/game/archipelago.cpp) | Binds a save to a room, turns finds into location checks, gives received items, and handles milestones, Sprint, traps and the goal. |
| Game hooks | `game/src/source/evmng.cpp`, `menu.cpp`, `savext.cpp` | The few places where the game's own code asks the client (`PC_Ap*`), and the save section ("AP01"). |

## What's shuffled

The Volumes option decides how much:

| Volumes | Items in the pool, before filler and abilities | Locations | Goal |
|---|---|---|---|
| Vol. 1 (default) | 47 | 110 | Vol. 1's ending |
| Vol. 1 and 2 | 198 | 310 | Vol. 2's ending |
| Vol. 2 | 147 | 221 | Vol. 2's ending |
| Vol. 1 to 3 | 312 | 445 | Vol. 3's ending |
| Vol. 2 and 3 | 261 | 356 | Vol. 3's ending |
| Vol. 3 | 110 | 156 | Vol. 3's ending |
| Vol. 1 to 4 | 357 | 526 | Vol. 4's ending |
| Vol. 2 to 4 | 306 | 437 | Vol. 4's ending |
| Vol. 3 and 4 | 155 | 237 | Vol. 4's ending |
| Vol. 4 | 42 | 105 | Vol. 4's ending |

- **Items:**
  - Every item the events give the player: key items including the virus cores, books and
    equipment. A few that a quest hands over and takes back itself stay
    ([README.md](README.md) lists them).
  - The keywords of the event areas: Vol. 1's Delta server ones except the tutorial's, and
    those of the later volumes.
  - Member addresses: BlackRose, Mistral, Piros, Sanjuro, Gardenia and Natsume in Vol. 1;
    Nuke Usagimaru, Marlo, Rachel, Moonstone and Wiseman in Vol. 2; Terajima Ryoko in Vol. 3.
    Vol. 4 gives none.
  - The fixed treasure of the event areas' Gott Statues and chests.
  - With the options on: Data Drain (only when Vol. 1 is played) and two Progressive Sprints.
  - The rest is weighted filler or traps.
- **Locations:**
  - The event gifts, keywords and member addresses those events would give.
  - The event areas' Gott Statues and dungeon chests.
  - Milestones: chests and statues opened, Data Drains, magic portals sealed and areas
    gated to, counted from when the save joins the room.
  - The goal is a locked event location: the last volume's ending.
- **Options:** Volumes (Vol. 1), Shuffle Data Drain (on), Progressive Sprint (on) and Trap Percentage (10).
  [README.md](README.md) explains what each does in the game.

Ids are worked out from the game's own numbers, so the client needs no table and ids stay
the same when the data is exported again. The scheme is in [README.md](README.md) and at
the top of [export_world.py](export_world.py).

## How the logic works

All locations sit in one region ("Menu"), and each has an item rule. The exporter reads the
event scripts and follows the event chain, where an event needs the events before it.

- **An event location needs:**
  - the keyword of every area the story enters up to it;
  - the virus cores of the protected areas among those. Gates use cores up, so with Vols. 1
    and 2 the second gate that takes Virus Core M needs both of them;
  - the addresses of members a step checks are in the party (event condition 0x17 or 0x19, with an
    absent case, 0x18);
  - items a step checks the player holds (condition 0x21, for example Sanjuro's Kotetsu
    Sword), and those the events before it checked.
- **A statue or chest needs** its area's keyword and cores and, past Vol. 1, the story up to
  the event that opens its server; and the address of a member its gate refuses Kite without.
- **Ordinary areas** need nothing: they're open from the Chaos Gate.
- **With Data Drain shuffled,** every event after MG0150 (G11, the bracelet's event) needs
  the Data Drain item, and so do the goal and the Data Drain milestones. This is cautious
  on purpose: the story's data-bug bosses need it, but some side quests after G11 likely
  don't.
- **After the last boss:** the ending plays by itself at the next desktop, so a quest that
  waits for the last volume's last event can't be played before the goal, and isn't a
  location.

## The client and the protocol

The server connects each slot as game "Aura" with `items_handling` 0b111: other worlds' items, its
own, and the starting inventory.

| Protocol feature | Supported |
|---|---|
| Connecting, with a password | Yes |
| `ReceivedItems`, with `Sync` when a gap shows up | Yes |
| `LocationChecks` | Yes. Finds made while offline are sent again on the next connection. |
| `LocationScouts` | Yes, used for the toasts ("Found Sword for Friend"). |
| `StatusUpdate` (goal) | Yes |
| `wss://` and permessage-deflate | Yes |
| DeathLink or any other tags | No |
| Chat (`Say`), `!` commands, hints shown in game | No |
| DataStorage, an in-game tracker | No |

**Save binding:** the first save that enters The World while a room is connected belongs
to that room. The binding is stored in the save's extension file (`dhext01`) as an "AP01"
section, with the received-item index, the locations found, the milestone base counts and
the ability state. A save that belongs to another room keeps its finds to itself.

**Received items** are given at a calm moment: no menu open and no event running. Traps
also wait until Kite is in a field.

**Hold-backs:** when an event would give something that's an Archipelago location (an
item, keyword, member address, or the Data Drain skill), the game asks the client first.
If the client says it's a location, the event finds a check instead of giving the thing.

## Building

Use one complete US, PAL, Japanese or Korean set for the [game data](../docs/series.md).
The server, which playing alone and hosting start too, requires the US base.

1. **The game client:** check out the `archipelago` branch and follow
   [docs/building.md](../docs/building.md). For example:
   `cmake --preset linux -DIMOQ_BUILD_GAME=ON && cmake --build --preset linux`. Use
   `windows-clang` on Windows, or `windows` to cross-compile from Linux. The web presets
   work too: a browser joins a server that has a room. Build the server as well
   (`tools/build_mmo.sh`) and put it beside the game.
2. **The world:** `python3 archipelago/build_apworld.py` writes `archipelago/build/aura.apworld`. For
   development, link `archipelago/aura` into Archipelago's `worlds/` instead (see "Testing"
   in [README.md](README.md)).

## Regenerating the data

`data.py` is committed, so building the world doesn't need the game. Export it again after
changing the exporter, the id scheme or what counts as a location:

```
imoq --unpack        # once: writes <game>/studio/base, about 2 GB (Aura Studio does the same)
python3 archipelago/export_world.py <game>/studio/base
```

The exporter needs Rust (cargo): it reads the event scripts with the data crate's dumper
in `mmo/`. Check the summary line it prints (items, locations by kind), then run the tests.

## Testing

[README.md](README.md) has the full recipe:

- installing Archipelago headless and running the tests;
- generating seeds and hosting a local room, with or without TLS;
- running the game's story runner against the room from kept saves.

Test aids: `IMOQ_TEST_STATUE`, `IMOQ_TEST_CHEST` and `IMOQ_TEST_SPRINT`
([docs/testing.md](../docs/testing.md)). The game logs every step it takes under
`[archipelago]`.

## A server with its own room

The game always plays Archipelago through a server, which holds the room's connection, so a
party's games agree with it on what is held back. The game never connects to a room itself.

- **Playing alone or hosting:** the game starts its own server (`port/host/own_server.cpp`) with
  `--archipelago` from `archipelago-server`. The password goes in the environment
  (`IMOQ_MMO_ARCHIPELAGO_PASSWORD`), as a command line can be seen by others. Play offline
  starts one for this PC only: bound to 127.0.0.1, in no lobby.
- **A dedicated server:** its owner sets one room for everyone on it (`imoq_mmo.ini`):

```ini
archipelago = archipelago.gg:12345
archipelago-password = ...
archipelago-ca = file.pem
```

`archipelago-ca` is only for a `wss://` room with a certificate of its own. Each player gives only
a slot name (`archipelago-slot`).

- `mmo/server/src/archipelago.rs`: the connections, one thread per slot. Finds are kept and sent
  again after a lost connection.
- `mmo/server/src/slots.rs`: players' slots, and the messages between game and server (kRoom).
- `Held` in `mmo/world/src/story.rs`: what the server's copy of a story holds back. The game sends
  it from the save, so it holds with the room away too.
- Event finds and the goal are told by both the server's story and the game; statues, chests and
  milestones by the game alone.

- Items: the game puts each into the save at a calm moment, in towns, fields and dungeons, and at
  once tells the server how many the save has. The server counts each new one as a source for its
  bag check, and puts key items, keywords and member addresses into its copy of the story. An
  older save's missing items come again; the count can only go back outside a field.
- An item the bag has no room for waits, and those after it. The player is told.
- A character kept on the server keeps its room's record there with the rest of the save.

In a party, each member plays their own slot, or none:

- A story step the party plays is a find in each member's slot, by what that member's own save
  holds back. A member without a slot gets the item as usual.
- A member who shares the leader's story is given the steps they missed, finds included.
- A member who borrows the leader's story (theirs is in another chapter) records its finds too.
  Keywords, addresses and key items the room sends meanwhile go into their own story, which is
  put aside. The leader's ending isn't their goal.
- A Gott Statue opens once for the whole party: every member on its floor, or who comes to it
  later, has their own find. Its own item is never given to a member whose slot has the statue;
  the others roll for it.
- A chest opened by a member without the location in their slot opens for everyone, and is a find
  for those who have it. Opened by a member who has it, it stays closed for the others, who open
  their own.
- Towns and the desktop aren't shared: each player plays the steps there themselves, the ending (their
  goal) too.

## Not verified yet

- A party of three, and two players on the same slot.
- Vol. 2's events 104 to 112 against a room, and most of its side quests: 101 to 103, 113
  to the ending, 155 and 157 were played.
- Vol. 3's side quests 251 to 253, 257, 259 to 261, 266 and 269 to 275 against a room, and its
  statues and chests. Its whole story to the ending, 250, 255, 256, 262, 264, 265, 267 and 268
  were played, and a save was taken from Vol. 2 into Vol. 3.
- Most of Vol. 4's statues and chests, and the milestones between. Its whole story, its side
  quests 350 to 353 and 355 to 358, one statue and one chest (Cruel Vindictive Scars) were
  played, and a save was taken from Vol. 3 into Vol. 4.
- Sprint's speed and the traps' effects, watched on screen. Both are confirmed only in the
  game's log.
- A story step actually waiting for a missing member address in play.
- Much on Linux or in the browser version. Each has played one statue against a local room
  (Linux alone, the browser version in Node on a server with a room); the rest ran on Windows.
  Android and a real browser page haven't been tried, nor has a room on archipelago.gg.

## Ideas not done

- Checks after Vol. 4's ending: the epilogue (315), Mia's quest (360) and the last golden goblin
  (354), as an option with a later goal.
- Per-monster kill or drain checks, from the save's `enemyKillCount`.
- Shop slots.
- DeathLink.
