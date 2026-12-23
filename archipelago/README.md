# Archipelago world

New here? Start with [DEVELOPERS.md](DEVELOPERS.md): status, how the pieces fit, the
logic, protocol support and what's not verified. This page is the detailed reference.

`aura/` is Aura's [Archipelago](https://archipelago.gg) world, for all four volumes. Shuffled:
the items the volumes' events give the player, the keywords of their event areas, the member
addresses their events give, the fixed treasure of their Gott Statues, their dungeons'
chests, and milestones; options add Data Drain itself, Progressive Sprint and traps.
The statues' random items, the chests of ordinary areas (but for the milestones they
count toward) and Data Drain's drops stay as they are.

- The `volumes` option picks what a slot plays (`SETS` in `data.py`), the last volume's ending
  being the goal:
  - `vol_1` (the default): from a new game or a save in Vol. 1. The goal is event 31.
  - `vol_1_and_2`: on through Vol. 2, in the same save. The goal is event 116; Vol. 1's
    ending is played on the way.
  - `vol_2`: Vol. 2's checks and items only, for a save that has finished Vol. 1. Vol. 1's
    keywords, addresses and Data Drain aren't items: the save has them.
  - `vol_1_to_3`, `vol_2_and_3`: on through Vol. 3, in the same save. The goal is event 219.
  - `vol_3`: Vol. 3's checks and items only, for a save that has finished Vol. 2. Side quests
    of earlier volumes the save hasn't done can still be played; they just aren't checks, and
    some of Vol. 3's need them.
  - `vol_1_to_4`, `vol_2_to_4`, `vol_3_and_4`: on through Vol. 4, in the same save. The goal is
    event 314, Vol. 4's ending; the epilogue and what follows it hold nothing.
  - `vol_4`: Vol. 4's checks and items only, for a save that has finished Vol. 3. Four of its side
    quests need earlier volumes' (GOB4-1 needs 254, 355 needs 261, 356 needs 256, 357 needs 257).
- Some things stay where the game puts them, because shuffling could stop a quest for good:
  what an event gives, checks for and takes back itself (the Spark Sword Wiseman asks for,
  the trades of Rachel's quest but the last), and the statues whose treasure a quest wants
  (Collapsed Pagan Remains, Bitter Hot-blooded Sand Trap, Soaring Sky Madness Compass, Dying
  Grieving Battlefield, Breezing Sage's Walkway).
- RYOKO-3 (359) holds nothing, nor does its area: it waits for the highest friendship with two
  members, and gives one of two items by the way taken through its dungeon (`SKIPPED`).
- What waits for a volume's last event isn't a location when that volume is the last one
  played: its ending starts by itself at the next desktop (event 62 for `vol_1`; 154 and
  163 for `vol_2` and `vol_1_and_2`; 254 and 263 for the sets that end with Vol. 3;
  354 for those that end with Vol. 4).
- A gate uses up the virus cores it takes, so an area needs as many of a core as events have
  given by then: with Vols. 1 and 2, Resurrecting Confused Judgment needs both Virus Cores M.
  (The rest of what gates take comes from Data Drain, as in the game.)
- Statues and chests past Vol. 1 also need the story up to the event that opens their server:
  101 for the Theta server's, 103 for the Lambda server's, 203 for the Sigma server's, 301 for
  the Omega server's. Reincarnated Purgatorial Altar's need event 311: its gate takes Virus Cores W
  to Z, which only that event's four Data Bugs drop.
- An area whose gate refuses Kite without a member (if 0xc with 0x18) needs that member's address
  for its statue and chests as well.
- What a quest checks the player holds is needed by the quests after it too: the SEARCH quests
  (267 to 275) need the memory fragments (`M:Wavemaster` and so on), which are items when
  Vol. 2 is played.
- A keyword is an item ("Keyword: Hidden Forbidden Holy Ground", one per area an event
  shows with its "got keyword" window, the tutorial's area excepted): the event that
  would show it finds a check instead, and the area opens when the item arrives. An
  area's events, statue and the story after it need its keyword.
- A member address is an item ("Member Address: BlackRose", one per member an event gives
  one for, Orca's in the tutorial excepted): the event that would give it finds a check
  instead, and the member can be invited when the item arrives. The event's own call
  (0x51, 0x52: the member answers) still happens. Events check a member is in the party
  (if 0x17, 0x19) before going on, so the steps after such a check, and the events after
  that one, need the address. It counts only where the event also has a step for when the
  member is absent (if 0x18): others only pick who says a line. Steps after a check that the player holds an item (if 0x21:
  Sanjuro's Kotetsu Sword) need that item the same way.
- Milestones are locations: "Open 5 Chests" (5, 10, 15, 20, 30, 40, 50), "Open 1 Gott
  Statue" (1, 2, 3, 5, 8, 12), "Data Drain 1 Time" (1, 3, 5, 10, 15, 20), "Seal 10 Magic
  Portals" (10, 25, 50, 75, 100) and "Gate to 5 Areas" (5, 10, 20, 30, 40), anywhere,
  ordinary areas too. They count from the save's `itemBoxCount`, `itemIdolCount`,
  `drainCount`, `circleCount` and `areaCount` when it joined the room (kept in its "AP01"
  section), so a save joining mid-game starts from nothing.
- Options (`AuraOptions`):
  - `shuffle_data_drain` (on by default): the bracelet's event (MG0150, G11, op 0x7e)
    gives Kite no Data Drain skill (`PC_ApDrainHeld`): a "Data Drain" item does
    (`AddSkill(0, 2)`). Every event after G11 (`DRAIN_GROUPS`, its descendants: their
    bosses are data bugs), the goal and the Data Drain milestones need it. Side quests
    after G11 need it too, which is more than they strictly do. `slot_data["data_drain"]`
    tells the game, which keeps it in the save (`drainShuffled`) for when it isn't connected.
  - `progressive_sprint` (on): two "Progressive Sprint" items. With one, L3 (F on the
    keyboard; the game uses L3 for nothing) turns a run on and off at 1.3 times Kite's
    speed; with both, 1.75 times, the Speed Charm's. It's the Speed Charm's condition
    (`condition.speed`, `speedValue`, with its glow), set while it's on and nothing slows
    Kite; a Speed Charm's own still runs out on its own. The level is kept in the save
    (`sprint`).
  - `trap_percentage` (10): how much of the filler is traps: Poison, Paralysis, Slow,
    Sleep, Confusion and Curse Trap. One goes off at a time, a second apart, once Kite is in
    a field and free, through the game's own spell code (`_ccSkillModifyCondition` with
    Kite as caster and target), so it lasts as the spell would, and an area change (into a
    dungeon) ends it, as it does the spell's.
  - Filler is drawn by weight (`FILLER_WEIGHTS`: mostly Health Drinks and Healing
    Potions, then remedies, Resurrects, Mage's Souls, first-level scrolls and charms).
- A statue in an event area is a location: its fixed treasure is the room's, its two
  random items stay the player's. It opens once per save, as in the game.
- A chest an event area's dungeon places (its table in `dungeon.cpp`, not the random
  ones) is a location, opened once per save; a fixed item it held is in the pool. The
  remedies in Putrid Hot-blooded Scaffold's chests stay there: Vol. 1's event 22 needs
  them in that area, as the game itself keeps them.

The game's client:

- The room's connection is the server's (`mmo/server/src/archipelago.rs`; [DEVELOPERS.md](DEVELOPERS.md),
  "A server with its own room"). `port/net/archipelago.cpp` (the runtime) tells the server which
  slot plays here and keeps what it hears of the slot.
- `port/game/archipelago.cpp` (the game) binds a save to the room, catches event gifts
  that are locations (`evmng.cpp` 0x5d, 0x5e), keywords shown or added by events
  (0x5a, 0x59: `PC_ApKeyword`), member addresses (0x50: `PC_ApMember`), opened statues
  (`menu.cpp` ItemIdolMenu: `PC_ApStatue`) and chests (ItemBoxMenu: `PC_ApChest`, the
  chest found by its room and spot in the dungeon's table), gives received items (a
  keyword opens its area: `SetGateList` and its three words, an address its
  `partyMemberFlag` and `partyMemberExp` bits) at a calm moment and reports the ending
  (0x94). Its state is a section at the end of the save's extension file
  (`savext.cpp`, "AP01"), which older builds skip.
- `imoq.ini`: `archipelago-slot`, and for the servers the game starts itself
  (`port/host/own_server.cpp`) `archipelago-server` and `archipelago-password`. Open **Aura Settings → Archipelago**
  to edit them and check the connection (`imoq_dt_ap_*` in `port/net/archipelago.cpp`).

- `export_world.py BASE` writes `aura/data.py` from a Studio-unpacked base: the event
  scripts (through `mmo/data`'s event dumper), the item tables, the event areas
  (`TEXT/world_man.json`: words, virus cores), the members' names
  (`TEXT/chartbl.json`) and the statue rooms' treasure (room type 14 in
  `game/src/source/dungeon.cpp`'s tables) and their chests (gimmicks of type 0). Ids
  come from the game's own numbers, so they stay the same on every export:
  - item: category * 1000 + id + 1
  - location: event group * 100000 + category * 1000 + id + 1, and 10000000 more for Vol. 4's
    groups (300 and up), which would run into the ids below
  - keyword: category 16, the area's number as id (item 16000 + area + 1)
  - member address: category 17, the member's number as id (item 17000 + member + 1)
  - statue: 30000000 + area * 10 + dungeon
  - chest: 31000000 + area * 1000 + dungeon * 100 + its place among the dungeon's chests
  - milestone: 32000000 + chests opened, 33000000 + statues opened, 34000000 + Data
    Drains, 35000000 + magic portals sealed, 36000000 + areas gated to
  - abilities (the world's own, category 18): Data Drain 18001, Progressive Sprint 18002
  - traps (category 19): 19001-19006, Poison, Paralysis, Slow, Sleep, Confusion, Curse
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

### With the game

```
SKIP_REQUIREMENTS_UPDATE=1 ../venv/bin/python MultiServer.py --host 127.0.0.1 --port 38281 --disable_save ../out/AP_<seed>.zip
```

For TLS, give the server `--cert cert.pem --cert_key key.pem` (a self-signed pair:
`openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -subj /CN=localhost`)
and give `imoq_mmo` the certificate with `--archipelago-ca cert.pem`. Without it the server
refuses the certificate, as it should. A server the game starts has no such setting.

Put `archipelago-server = ws://localhost:38281` and `archipelago-slot = <name>` in the
test folder's `imoq.ini`, then run the story runner from a kept save so events give
items, for example `tools/runner/port_test.py --windows --test story --resume --from 10 --to 11
"--game-args=--host --port 47950"` with `IMOQ_STORY_SAVES` pointing at a copy of the
kept saves (the runner keeps new ones, bound to the room). `--host` runs the game's own server, so
`imoq_mmo.exe` (`tools/build_mmo.sh`) goes beside the game; its log is `hosting/server.log`.
`IMOQ_TEST_ALONE=1` in place of `--host` chooses Play offline, which plays the room alone. The game's log shows each
step under `[archipelago]`. Another slot's finds can be sent with a few lines of
Python over the same protocol (a `Connect`, then `LocationChecks`).

Event G11 needs Holy Ground's keyword: give the slot `start_inventory:
{"Keyword: Hidden Forbidden Holy Ground": 1}` in its YAML, so the story can go on there.
A statue: `IMOQ_TEST_STATUE=CODE` (docs/testing.md) gates from town to event area CODE,
goes to its statue room and opens the statue, for example with `--quick-start 1` and a
save past G11; the log shows `area 14's Gott Statue is location 30000140`.
`IMOQ_TEST_CHEST=CODE` does the same for the area's first chest (`area 14's chest 1 is
location 31014000`). For Vol. 2, a Vol. 2-only room and a kept Vol. 2 save: `--from 113 --to 116` from the
save after 112 plays to the goal, with `goal_needs` (`SETS["vol_2"]` in `data.py`) in the
slot's `start_inventory`. From the save after 29, `--from 30 --to 102` with a room of both
volumes takes a bound save across the volume change. For Vol. 3, `--from 201 --to 219` with a
Vol. 3-only room and the save after 200; `--side 264,265,267` plays side quests. For Vol. 4,
`--from 301 --to 313` with a Vol. 4-only room and the save after 300; 313 plays on into the ending.
Event areas match only on their own server: a save past Vol. 1's
Δ server areas gates to ordinary areas with those words. The runner reads the desktop's mail
and board before it signs in, so a save that has never joined a room misses those steps'
keywords (311's, the side quests'): start from a save the runner kept in the same room.
A kept save bound to an older
room can be freed by cutting its `dhext` file at the `AP01` section.
