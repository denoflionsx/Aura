# Dedicated server design (`mmo/`)

Historical design and implementation log. For current setup, options and updates, see the [admin guide](mmo-admins.md).

On the `online` branch since 2026-12-11; built on the `mmo-server` branch before that, which is what
"this branch" and "the mmo-server branch" mean below.

A design for a dedicated server that doesn't run the game. The server it replaced ([server.md](server.md),
removed on 2026-12-12) was the game itself, headless: one game process per field and per occupied dungeon
room, its rules the decomp's own code. This branch planned a server written from scratch, laid out like a
traditional MMO's. The game becomes its client: it draws, plays sound and reads the pad, and the
server decides everything that matters.

Status: in use. `imoq_mmo` is Aura's dedicated server: it runs towns, fields, dungeons and the
story's bosses, and keeps characters, accounts and the board in a database. Milestones 0 to 9 and
the raised player cap are built; what each left open is noted in its section.

## Why leave the engine

The engine server works, but its limits come from the engine:

- **Cost per place.** Every occupied place is a whole game process, with its own PS2 heap,
  fiber kernel and data. Fine for dozens of players, not for hundreds.
- **The engine's fragility comes along.** The DMA job queue's heap corruption, effects
  drawing on a server that draws nothing, proxies needing the full `ccSpcChar` layout because
  `CalcBattleDamage` reads `noDeathFlag`: all of it is engine behaviour the server has to live with.
- **The game's assumptions leak through.** The engine expects one Kite, a party of three, menus
  that pause the world, and a story owned by one player. Every MMO feature works around them.
- **Admin content goes through game hooks.** Server scripting ([server-scripting.md](server-scripting.md))
  can only do what the hooks let it.

What the engine gives for free is the rules: the decomp *is* the game's damage formulas, enemy
AI, skills and story. A from-scratch server has to carry its own copy of them, and the main risk
is a server that runs but doesn't play like the game. Milestone 0 exists for that risk.

## The layout

The services a traditional MMO splits into processes, built first as modules of one Rust binary
(`mmo/`) that talk over in-process channels. They become processes only if load ever calls for it.

```
 clients ──UDP──▶ gateway ──▶ world service ──▶ database (SQLite, later Postgres)
                    │          accounts, characters, inventories, mail, BBS,
                    │          trades, guilds, the economy, the lobby listing
                    ├──▶ zone runners: towns, fields, dungeon floors
                    │     a fixed tick (about 20 Hz), interest management,
                    │     many zones per process
                    ├──▶ chat
                    └──▶ script host (the server-scripting Lua API, rebased)
```

- **Rust**, beside IMOQ Studio (`studio/`), whose readers for the game's data formats the server's
  data crates can share.
- **The game's data comes from the admin's disc**, extracted at setup from the same `base.zip` the
  game uses. The server ships no game data, and neither does the repository.
- **A zone is an object, not a process:** its entities, collision, spawners and timers. A dungeon
  floor is a zone; a thousand fit in one process.
- **Characters live on the server:** levels, items, gold, growth, story flags. This finishes what
  `--server-saves` started: a player's own save stops counting online.

## The client

The game keeps drawing everything but stops deciding:

- **It sends intents:** move, attack a target, use a skill or item on a target, talk, open a box,
  take a gate.
- **It receives state:** entity snapshots (position, facing, animation, HP, SP, conditions) and
  events (a hit for 34, a drop, a death, a level up).
- **It predicts only its own movement**, and accepts the server's corrections. An attack's
  animation starts at once; the server confirms or cancels it. The game's pace makes that workable.
- **It grows from what exists.** The boss mirror and the proxy enemies (`net_enemies.cpp`) and
  milestone 4's HP and condition authority are puppet mode in embryo. Here it becomes the only
  mode, with a protocol version of its own.
- **Menus don't pause.** The game's menu stops the world; on this server the world keeps going.

## What has to be rewritten

Easiest first:

1. **Formulas:** damage, hit and evasion, elements, conditions, level growth (`LvUpPar`, the class
   growth rows), drops. Pure functions, readable in the decomp, ported nearly line for line.
2. **Skills and items:** data plus timing. Each animation's length and hit frames come from the
   motion data, not guesses.
3. **Collision and movement:** each field's collision meshes extracted; simple navigation for
   enemies over them. Collision queries only, no physics.
4. **Fields from keywords:** a Chaos Gate's three words give a seed, floors and blocks, and the
   server must lay out exactly what the client builds. The generator is ported exactly, or the
   server falls back to tables the client made.
5. **Enemy AI:** the bulk of the work. Enemies fall into a limited number of behaviour families
   with different numbers; each family is a state machine to port and tune.
6. **The story:** the event VM is mostly presentation (cameras, scenes, text) with a few state
   changes in it. The server reads only the state opcodes (flags, items, spawns, warps); the client
   plays the rest. A party's story runs in its own instance, as the engine server's does.

## Milestone 0: the rules oracle

The engine is the reference. Before any rule is rewritten, the engine records what its rules
decide, and a rewritten rule is run on the same inputs and compared. Nothing else in the plan is
trustworthy without this.

**Recording.** `IMOQ_ORACLE=<file>` (any build, client or server; `%p` in the path becomes the
process id, for a server's instances) writes one JSON object per line
(`port/game/oracle.cpp`). Each record holds everything the rule read, every random draw it made,
in order, and what it decided. Draws are recorded, not reproduced: the game's `rand()` is the host
C library's, which differs between Windows and Linux.

| Record (`"k"`) | Where | Holds |
| --- | --- | --- |
| `trace` | first line | format version, platform |
| `dmg` | `ccChar::CalcBattleDamage` (`common.cpp`) | attacker and target (type, id, the battle abilities and attributes the rule reads, conditions, HP, an enemy's or boss's table values, PP state), the skill (atk, hit, attributes, type, cost, rate), `mag`, `h`, the menu's `forbid`, `plcol`, `--debug-strong`, the draws (`r`), and the outcome: damage, recovery, PP after |

More kinds follow as rules are ported: enemy AI decisions, drop rolls, level ups, field layouts.

**Checking.** `mmo/` is a Cargo workspace:

- `imoq_rules` (`mmo/rules`): the rules, rewritten. So far: the damage formula
  (`damage.rs`), from `CalcBattleDamage`, with its random draws taken from a source the caller
  gives (the server's own generator, or a trace's draws).
- `imoq_oracle` (`mmo/oracle`): `imoq_oracle diff <trace>...` runs each record through
  `imoq_rules` with the record's draws, and reports every record where an output differs, or
  where the rule took more or fewer draws than the engine. It exits non-zero on any difference.
  Records made with `--debug-strong` are skipped and counted.

```sh
# record: play (or run a scripted route) with the variable set
IMOQ_ORACLE=fight.jsonl imoq --quick-start 1 ...
# check
cargo run --release --manifest-path mmo/Cargo.toml -p imoq_oracle -- diff fight.jsonl
```

Traces hold the game's own numbers (enemy stats from the disc), so they stay out of the
repository like any game data. The tests use made-up records.

**Test switches** for recording (any build; the switches change only what a record shows it read):

| Switch | Does |
| --- | --- |
| `IMOQ_TEST_HP=N` | Kite's maximum HP is N (his record's, so a server's proxy has it too), healed to full below half, as a potion heals |
| `IMOQ_TEST_EVADE=V` | Kite's record's physical and magic evasion are V, so enemies land hits |
| `IMOQ_TEST_COND=critical:40,drainhp:30,...` | Kite holds those condition chances (critical, dying, drainhp, drainsp, invincible) |
| `IMOQ_TEST_AUTOHIT=1,6,193` | Kite hits the nearest owner's enemy every 1.5 s, cycling through those skills (1 the attack, 193 Gan Don) |
| `IMOQ_TEST_AUTOHIT=1,159,...` | ... a condition skill (type 0x30000: 156 poison .. 181) is cast as the game casts one (`ccSkillModifyCondition`, its own resistance roll), so its `kAffect` 0x11/0x12 goes to the owner |
| `IMOQ_TEST_AUTOHIT_WAIT=N` | ... starting N frames after enemies come near, so they hit back first |
| `IMOQ_TEST_GEAR=1` | Once in The World, Kite wears the best gear his level and class allow (the story runner's saves keep the first gear) |
| `IMOQ_TEST_GATE=A,B,C` | Once Kite is free in a town, the Chaos Gate to keyword ids A, B, C (an ordinary field; `--warp-to` goes to event areas) |

The recipe (it needs the C++ server, removed on 2026-12-12: build commit `2916bfe`): a hub (`--server --instances 2 --instances-min 1`, `IMOQ_SERVER_TEST_SPAWN=10`,
`IMOQ_SERVER_ANY_AREA=1`, `IMOQ_ORACLE=oracle.jsonl`: each instance writes its own in its folder)
and a client (`--join`, `--quick-start 1 --warp-to 17 --debug-auto-text`, the switches above and
`IMOQ_ORACLE`). The instance's trace has the enemies' hits on the player; the client's, the
player's hits.

**Result (2026-12-06, Windows):** 283 records from four runs, all the same: enemy on player physical
(259, mostly misses), player on enemy physical (16) and magic (8), with critical, drain HP and drain
SP outcomes, and the dying draw. Still to record: bosses (PP gauges, protection breaks), which needs
a story boss fight (the Skeith route, server.md).

## Milestone 1: the game's data

The parameter tables are compiled into the game's executable, and `imoq --unpack DIR` already
writes them as `DIR/TEXT/<unit>.json` (port/assets/text.cpp), the files IMOQ Studio's mods edit.
`imoq_data` (`mmo/data`) reads those: skills (`skilltbl`), enemies with their movement and skills
(`enemytbl`), bosses, gear, items and the level rows (`LvUpPar`); a mod's `TEXT/<unit>.json`
replaces the base's. `imoq_data::stats` works out a character's real stats and condition chances as
the game does each frame (`CalcReal`, `ConditionBattleEffect`): a player's record plus gear, clamped
to 999; a monster's table plus buffs.

`IMOQ_MMO_BASE=<a base> cargo test -p imoq_data` checks every table parses.

**The server's own base (2026-12-11).** `imoq_mmo --build-base DISC [OUT.zip]` makes it from the
admin's US Quarantine image, with no game package: a zip of 3 MB in place of the 19 GB folder, in
the same layout, holding only what the loaders read.

- `imoq_data::disc` reads the ISO, finds the tables in `SLUS_205.64` and `DATA/GCMN.PRG`, and
  the archives in `DATA/DATA.BIN` by the names in their gzip headers. `disc/ccs.rs` takes hit
  meshes, objects' places, dummies and animations' notes out of them, as `ccs_unpack` writes them.
- `disc/tables.txt` has the tables' addresses and their rows' layouts, no contents
  (`mmo/tools/gen_disc_tables.py QUARANTINE.iso UNPACKED_BASE` makes it). Every table the server
  reads is the same on Quarantine's disc as in the game's four-volume build, except two event areas
  with earlier forms (`eventAreaInfoAlt71`, `eventAreaInfoAlt47`): `disc::tables` makes those from
  Quarantine's rows.
- `imoq_data::files` lets every loader read a folder or a `.zip` (a path goes on inside it).
  Mods stay folders.
- Reading something new from the base: add the field or table to `gen_disc_tables.py`, or the
  archive to `map_archives` or `boss::archives`, and raise `disc::VERSION` (a base made before is
  then refused with the command to make it again).
- Checked: `a_made_base_reads_as_the_whole_one` (IMOQ_MMO_DISC and IMOQ_MMO_BASE) compares every
  table, script, room, hit mesh, enemy and boss animation, stage centre and the content
  fingerprint with a whole unpacked base's. The whole test suite passes with the zip as
  IMOQ_MMO_BASE.

Left for the milestones that need them: field collision (milestone 4, enemies walking real ground)
and the keyword tables (milestone 6, dungeons).

## Milestones 2 and 3: the server, towns and one field at a time

`imoq_mmo` (`mmo/server`) is the server binary. The game's clients join it with `--join` as they
join an engine server: the same transport (`imoq_net`), the application messages of
[wire-protocol.md](wire-protocol.md), and one new message. Backwards compatibility isn't kept on
this branch: a client of another branch can join it but won't send kFieldKinds, so it gets no
enemies.

```sh
cargo build --release --manifest-path mmo/Cargo.toml -p imoq_mmo
imoq_mmo --build-base <quarantine.iso>       # once: base.zip
imoq_mmo [--base base.zip] [--mods DIR]... [--data mmo-data] [--port 47267] \
         [--name S] [--enemies 6] [--respawn 300] [--no-keep] [--frames N]
```

For Windows: `--target x86_64-pc-windows-gnullvm` with llvm-mingw on `PATH`
(`mmo/.cargo/config.toml`, as the launcher and Studio build).

**Towns (milestone 2).** On a join the host sends `kServer` (with `kServerKeeps` and its id, kept in
`<data>/server_id`), then the board's newest 100 posts. The transport relays presence, chat,
tells, mail, parties, trades and looks; a guest's `kServer`/`kServe` are not relayed. Board posts
are kept in `<data>/bbs.txt` (the last 1000), and a newcomer's catch-up posts go to the others.
Characters: `kAccount` loads the account (`<data>/accounts/<key>.json`; from milestone 9 the database's rows) and sends the kept save in
parts, or "none yet"; `kCharacterUp` stores the client's save whole (first time or a save), with
size checks only. Checking a save against the last one (the engine's `PC_CharacterCheck`) needs
the save's layout, which milestone 4 reads when the character's numbers move to the server.
`--no-keep` leaves players their own saves.

**Fields (milestone 3).** Each ordinary field a player stands in (their `kState`: area 1, a
keyword zone, no story) gets a field object (`field.rs`) speaking as a virtual peer (ids 16-31,
`Host::add_virtual`), since a client takes one place per server peer. It sends that peer's
`kServer` and `kServe`, again every 2 s; the client then deletes its own enemies and follows the
server's. A field nobody has been in for a minute closes.

- **What it may hold:** the server has no field data yet (milestone 4). The client tells it which
  enemy kinds its field loaded, with the animations each kind's model has, and the field's size
  (**kFieldKinds**, 43: `zone i32, floor i8, block i8, width f32, height f32, n u8`, then `n` of
  `kind i16, animations u16`, bit a for animation a, 0-10). Only loaded kinds can be shown, and only
  a named animation can be played: the game itself uses an attack only if its animation exists
  (`ccEnemy::initSkillList`); a missing one crashed the client's `animEnemy` in the first run.
  Kinds whose attacks don't reach from where race 1's movement stops them (`atkRangeB`: a bat,
  Long Lived) are left out and logged: their own race's code closes in, and until milestone 4
  ports it they would only stand off.
- **The seams:** a field wraps at its edges and each game reports positions in the copy nearest its
  own Kite. The server moves each reported position by whole field sizes to the copy nearest where
  it had the player, so coordinates stay continuous (and may leave the nominal bounds, which the
  client already handles). Without it a player who crossed a seam was 48000 units from every
  enemy: an empty field.
- **The population:** `--enemies` spawners 2500-7000 units from where the first player stood when
  the kinds came. Like magic circles, each fills only when a player comes within 3000 units, with a
  kind drawn from the list, and again (with a player near) `--respawn` seconds after its enemy is
  gone. Spawners on the arrival point, all filled at once, had every enemy charge the gate: a
  player at normal HP died in 18 seconds.
- **Enemies:** `imoq_world::Zone` runs them (the enemy's think and moves, `enemy.rs`) and works
  every hit out with `imoq_rules`. An enemy starts an attack only when one reaches (selectAttack:
  the target within the skill's trigger range), choosing among its two attacks and two spells
  (`mag0`, `mag1`, from the skill table; no SP cost yet) at even odds, and the attack lands
  within that range. Snapshots (`kEnemies`) go to each player 20 times a second:
  the 29 nearest within 10000 units, seq starting at 0x40000000, the animation the game would play
  (6 standing, 7 moving, the attack's own number, 8/9 flinching, 10 dying). Facing goes out as the
  game's `dirc[2]` (atan2 + pi/2); the server's own yaw is 0 along +x.
- **Hits:** a player's `kAffect` t 1 names the enemy and the skill; the server checks the skill,
  the enemy and the reach (the skill's range, the enemy's width and 150 of slack, from where the
  enemy is or was in the last half second: `TRAIL_FRAMES`, since a player strikes it where their game
  shows it, a round trip late; the tag events' goblins ran out of good hits) and rolls the
  damage itself. Everyone there, the hitter too, sees the server's number as `kAffect 1000+1`; the
  client doesn't show its own on a server's enemy (it showed numbers for hits the server refused),
  and a refused hit shows as a miss. An enemy's hit goes to its victim as `kAffect` t 1 (skill
  -1), taken with the game's own hit reaction.
- **Deaths:** an enemy at 0 HP is listed dying (dead 2, animation 10); 90 frames later each player
  there gets `kAffect 2000` (experience, from the client's own table), and 30 frames after that it
  leaves the snapshots.
- **The ground:** the server has none yet, so a server's puppet stands on the client's own ground
  (`ccLandHitCheck` each frame, `net_enemies.cpp`).
- **HP is the server's** (wire-protocol 4.6): it sends `kHp` on each change and every 30 frames,
  takes its enemies' hits off its own copy, and judges the changes the client reports
  (`kHpDelta`): losses taken; heals up to the most HP's worth in each 45 frames (the engine
  server's one heal per 45 frames undid a second heal close after); a revival only when down;
  other gains from 5% of the most HP every 5 s. For the first 2 s in a field the game's own HP
  counts (what happened on the way, such as a town's healing, isn't the server's to undo: a
  player once arrived at 0). What it doesn't take, the next `kHp` undoes. SP stays the client's.
- **Status:** every 10 s the server logs each field's players and enemies (kind, position, act,
  HP) and its kinds.
- **Test switch:** on a server's field `IMOQ_TEST_AUTOHIT` steps Kite beside a target out of the
  skill's reach (its trigger range plus the target's width, less 100; at least 250; 4h) before
  swinging (next time, once his position reached the server).

**Tests:** `cargo test` runs bots over loopback against the server on made-up tables: a field's
opening, the snapshots, enemies hitting, a kill with its experience while still listed, and
characters and posts kept across a reconnect.

**Result (2026-12-06, Windows):** the real client (`IMOQ_TEST_GATE=0,13,26`,
`IMOQ_TEST_AUTOHIT=1`, `IMOQ_TEST_HP=9999`) joined the Windows build of `imoq_mmo`, gated to
field 13026, and followed the server's enemies (Maxwell, Miasma Wyvern, Forest Hsien): 13 kills
in four minutes, each with the client's experience, spawners refilling, enemies chasing and
hitting Kite, no hit refused; with `kHp` (run 8) Kite's HP was the server's, both sides agreeing within a hit
and every heal taken. With characters kept (run 9), the client's first visit sent its character
and the server kept it; on its return the server sent it back and the client played that copy
into the field. Fixed on the way, from seven runs: a missing attack animation
crashed the client (the animation masks above, and the client keeps a safe animation for any
number its kind lacks); enemies faced 90 degrees off; the hitter saw its own numbers for hits
the server refused; ranged kinds stood off; a player across the field's seam saw an empty
field.

**The go/no-go (2026-12-06):** go. Played by hand with level-appropriate gear, the fights felt
fine. The one complaint: enemies keep hitting while the player is in a menu (the game's menu stops
the world; here the world goes on, as planned under "Menus don't pause"). Something to weigh for
milestone 4: what a player in a menu should face.

**Left for later milestones:** the field's own enemy lists, spawn positions and collision
(milestone 4: enemies now walk through walls); the other races' movement (bats and the like are
left out); conditions, SP costs and the game's weighting of attacks; skills' special effects, Data
Drain (t 13) and protection (t 3000, ignored: the server works PP out itself); `kCond` authority
and SP; drops and boxes; dungeons (area 2) and event areas (zones < 0) aren't owned; checks on
kept saves.

## Milestone 4: every field enemy (plan, 2026-12-06)

A field is fully determined by its keywords and the game's server (Δ, Θ: `kState` byte 42), so
the server lays it out itself instead of trusting the client's report:

- **Keywords:** `WORLD_MAN::SimGenerateCode` (world_man.cpp) seeds `fieldrand` (seed * 109 + 1021
  mod 0xFFFFFFFE) with A * 1000000 + B * 1000 + C (the `zone` of `kState`), rolls the word
  parameters, and the keywords' own values (`TEXT/world_man.json`, `word_a1`..`word_c4`, by
  `pri`) and an event area's (`eventAreaInfo`) override them.
- **Enemies:** the field's three kinds are a window into `TEXT/enelist.json`:
  `[server][GetFieldAttrb()][(areaLevel - 1) * 25 + 10 + enemyOfs ..+3]`, clamped to the list
  (`ccRegisterEnemyList`, entctrl.cpp).
- **Layout:** reseeded with `fieldSeed`, `WORLD::Generate` (world.cpp) makes an 80 x 80 heightmap
  (40 x 40 chips of 1200), hills, the dungeon entrance, lakes, the key, sub, base and tree objects
  (`TEXT/world.json`), cover and the arrival point; then `EntryGimmick` places food points and
  the magic circles (`SetMagicCircle`: 4, 8, 12 or 0 portals by `circleOfs` in 16 sectors, the
  other picks free enemy groups). Every draw shifts the next, so the chain is ported whole.
- **Spawns:** what a portal holds is rolled with the game's other generator (`ccRand`), not the
  field's, so the server rolls its own: 1 in 8 a box, else a group of one of the three kinds
  (`entryCircleObject`, `entryObject`: count from `esize`, on a ring of 300). A portal fires once
  in the game (the server lets it fire again: a listed change, below).
- **Ground:** `ccLandHitCheck` tries the objects' hit meshes, then the heightmap
  (`WORLD::GetHeight`). Walls are only the objects' hit meshes (CCS `HIT_*` chunks).

Steps, each checked against the real client before the next:

- **4a, the field's kinds:** keywords, word parameters, event areas and the enemy window ported
  (`imoq_data::world`, `imoq_world::fieldgen`). The server spawns its own three kinds; the
  client's `kFieldKinds` only gives the animations its models have (and is cross-checked).
- **4b, the layout:** the generation chain up to `SetMagicCircle`, giving the arrival point,
  portals, free groups, the dungeon entrance and the heightmap. Checked by a client dump of its
  own (a test switch writing its circles, start point and sample heights) against the server's.
- **4c, spawns as the game's:** portals fire once on approach with the game's contents; free groups;
  respawning (`restoreEntry`). The spawners of milestone 3 go.
- **4d, collision:** ground from the heightmap and the objects' hit meshes, walls from the hit
  meshes, the enemy's step as `moveEnemy` (done: below).
- **4e, the shared AI exactly:** `selectAttack`'s weights (`setSkillRate`, and its draw from 0.5),
  `ski0`/`ski1`, SP costs, `selectTarget`'s weighing, `actEscape`'s curves, hits on the
  animation's note rather than a fixed frame.
- **4f, the other races:** the 21 race files (enemy2 .. enemyz; 223 of the 235 kinds in the field
  lists) ported, so no kind is left out.
- **4g, conditions:** enemies' and players' conditions, skills' special effects, `kCond`
  authority, SP on the server.
- **4h, Data Drain, protection, boxes and drops.**

### Done so far (4a-4d, 2026-12-06)

- **4a:** `imoq_data::world` loads `world_man.json`, `enelist.json` and `world.json`;
  `imoq_world::fieldgen` is `SimGenerateCode`, the event areas, `GetFieldAttrb` and the enemy
  window. Field 0-13-26 on server 3 gives the kinds the client showed (92 Maxwell, 276 Miasma
  Wyvern, 26 Forest Hsien); on server 0 the same keywords are event area 14. Live: the server
  spawned its own three kinds, and the client's `kFieldKinds` only filters them (a kind its
  game didn't load is logged and left out).
- **4b:** `imoq_world::layout` is the chain from `WORLD::Init` to `SetMagicCircle`: weather and
  smoke draws, the heightmap, hills (`FRACTAL2` splines), the dungeon entrance, lakes, the key,
  sub, base and tree placers (type 1's tree rows), cover, the arrival scan, the tobj, rain and
  firefly draws, food points (counted from the field archives' `OBJ_xgfood0a*` objects) and the
  circles. `kFieldKinds` now ends in a story byte (crisis, `isHacked`) since snow, fireflies and
  the hacked archive change the draws. `IMOQ_TEST_FIELDDUMP=<file>` makes the client write what
  its generator did (each stage's seed and draw count, the circles, food, start, dungeon, the
  heightmap and the chip grid); `real_fields::the_layout_matches_the_games_dump` compares. All
  12 dumped fields match exactly (types 0, 2, 3, 5-10; clear, rain, storm, snow, both firefly
  kinds): every stage's seed and count, heights within 0.0005, every occupied chip, the start,
  the entrance and every circle. Not dumped yet: type 1, type 4, weather 5, a save before the
  crisis, hacked 3.
- **4c:** the server's spawners are the layout's circles. A free group fills at once (the game's
  `entryObject`: 1..esize members, an esize-4 group never alone, an esize-3 one of one made two
  half the time, on a ring of 300 facing out, members after the first maybe of another kind of
  esize 3 or 4). A portal opens when a player comes within 3000: `kCircle` (11) to the field's
  players, whose games open their own circle there, and 50 frames on (gmcircle.cpp's 30 + 20)
  1 in 8 a box (logged until 4h), else a group turned the opener's way. The first arrival
  stands at the layout's start point. **Listed change, respawn:** a group all killed comes back
  `--respawn` seconds on (300; 30 until 2026-12-12), only once no player is within 3000
  (`Spawner::again`). A used portal stays cleared while anyone is in the field, as the game never
  brings one back in a visit (since 2026-12-20; before, it came back after the same wait, and
  round its own box if nobody had opened it: a portal that never opened). **A field nobody is in** has
  its cleared portals and groups ready again for whoever arrives next (`Field::refresh_spawners`,
  2026-12-18), as the game makes a field anew each visit: a player downed there and back from
  town at once (before the field closed, a minute after its last player left) found the portals
  they'd cleared gone and nothing coming for 300 s; the dungeon, always a new floor, had enemies.
  Event portals, dungeon rooms and a portal whose box isn't opened stay as they are. A player
  arriving while someone else is there and a portal is cleared is told so (kLoot 6, `what` 2: `send_used_portals`), and
  their game, which loaded the field fresh, takes that circle away (`PC_NetCircleUsed`). (`what` 3, a portal
  back while players are there, isn't sent any more; games still take it: `circle_back`.) Without a layout (a field the tables don't know) the old ring spawners stay. Live
  (`IMOQ_TEST_GOTO`): all four portals of 0-13-26 opened, two held boxes, the others' groups and
  the free groups died with experience, and groups came back out of sight.
- **The seams:** a field wraps every 48000 and each game reports its Kite in the copy nearest
  it, so the server keeps players' coordinates continuous. The zone now knows the wrap
  (`Zone::wrap`, from `kFieldKinds`): each enemy thinks with the players in the copy nearest it,
  hit reach and portal or sight distances go the short way round, and snapshots send each
  enemy in the copy nearest the receiver. (Found live: a test jump across half the field left
  Kite in another copy, so portals beside him stayed shut and his hits were refused.)

### 4d: walls and floors (2026-12-06)

The game's own way, not chip footprints: the archives' hit meshes are small, and the game's tests
port straight.

- **Which meshes:** a table row's animation or clump names objects; an object's model may carry a
  `Hit` chunk (`collisions/HIT_*.json`, its `parent` the model). Every placed object gets its own
  copy at its centre `wp` (z the ground there, 0 for flat ones), unturned and unscaled: field
  objects enter their hits with type 0, which tests take only the translation off. In every
  field archive the objects carrying hits are roots with no animation tracks, so nothing moves
  them. Floor, wall or ceiling comes from each triangle's normal (`ccSetHitData`), and the low
  bits say whom it stops (1 players, 2 enemies). Covers and the terrain mesh have none: ground
  is the heightmap.
- **The tests** (`imoq_world::collide`): `collisionLM` (a one-sided segment test, nearest kept),
  `collisionQM` (a one-sided sphere test: the face, else the nearest edge, else the nearest
  corner), `ccHitResultGrouping` and `ccModelHitCheckQ`'s flat push, and `ccLandHitCheck` (a ray
  from 105 above to 1000 below, else the heightmap, else the height it had). The game carries a
  normal into the world through the object's translation and back, rounding it in 32-bit
  floats; copied, since a push differs by up to 0.2 without it. Each test takes an object at the
  copy of the field nearest the point tested (the game: nearest the player).
- **The step** (`imoq_world::motion`): `moveEnemy`. Onto the ground, then `CollisionDetection`
  (other bodies: enemies by their table's type and width, players as type 7 of width 45; then a
  sphere of the enemy's width at half its height against enemy walls); on contact up to six
  tries, each turning toward the pushed point, slowing and shrinking; then a ray along the step
  at half height that cancels it at a wall; after sliding it turns the way it slid, harder the
  longer (`hitCnt`), by its group size. Turns use the game's 16-bit `ccSetDirc` at a fixed tick.
- **Checked against the game:** `IMOQ_TEST_HITDUMP=<file>` makes the client write every hit model
  it has entered (translation and mesh, with the attributes its loader gave) and, around Kite,
  sampled answers: the ground for enemies and players, a wall ray and a sphere push.
  `real_fields::the_hits_match_the_games_dump` builds the same field and asks the same. On six
  fields of types 0, 3, 5, 7, 8 and 10 every model the game entered is where the server puts
  it, every triangle's attribute matches, and all 19440 samples agree (about 930 touching a
  wall). Live, the
  client checks the server's enemy heights against its own ground every 300 frames: 0 of 450
  off, heights 36 to 212. The client now takes the server's heights as they come.
- **Found on the way:** the base and tree objects' hits are entered by the draw of a 12 x 12 chip
  window around `ofs_x/ofs_y`, which follows Kite's steps (`AddCenter`); a test teleport left it
  behind, so the test switches now move it too. Objects that leave the window stay entered at
  their last copy in the game; the server keeps every object at all times.
- **Also found:** `WORLD::GetHeight` is not an interpolation but a ray down onto the quad's two
  triangles (`collisionLP`); on a quad's diagonal it can round to just below 0, which the land
  check reads as "keep the height" (now ported as the game's, with `sceVu0DivVector`'s multiply
  by the reciprocal). A hacked field's archive (`FIELD_A` for `FIELD_A1`, ...) has different
  meshes for some types, so the server takes the story's `isHacked` (and the field dump now
  records it).
- **Not yet:** flying enemies' height (`zoffs`, per race: 4f); a player's own body width by
  character (45 for all).

### 4e: the shared AI exactly (2026-12-06)

`ccEnemy` (enemy.cpp) and race 1's `action` (enemy1.cpp) ported line for line
(`imoq_world::enemy`), tick for tick in the game's order: `routineEnemy`, `checkEnemy`,
`defaultThink`, `interruptThink`, the race's `action`, then `moveEnemy`, then `animEnemy`.

- **Draws:** every `ccRand` call the game makes for an enemy is made in the same place (the
  attack draw `0.5 + ccRandF(0.5)`, `eneRand`, the turn and escape scatter, the step's
  `optFlag1`), through one trait (`CcRand`) so a record's draws can be fed back in.
- **Attacks:** `initSkillList` (an attack only where the model has its animation),
  `setSkillRate`'s weights (x1.3, x1.5, x0 by skill), `checkSkillList` (reach, SP, the three
  kinds of spell target: an ally under half life, an ally without the spell's condition, the
  player with the least tolerance; revive), `selectAttack`. Spells and skills cost SP, and an
  enemy's SP comes back as the game's (1/50 of its maximum a second).
- **Animations:** each kind's eleven animations from its race file's table (which table a kind
  uses comes from the enemy table's source: `mmo/tools/gen_anm_tables.py` →
  `imoq_data/src/anm_tables.json`) and the admin's unpacked base (`animations/ANM_*.json`): their
  lengths, loop or end marks and notes, played in 1/256 frames at the game's speed
  (`anmSpd`, crisis, the moving speed). A hit lands on note 0x8005 and a spell or skill starts
  (and pays) on 0x8003, not on a fixed frame. A kind whose files the server lacks gets
  milestone 3's 45-frame stand-ins (logged).
- **Targets and running:** `selectTarget`'s weighing by distance and level, `actEscape` and
  `actEscapeX` (raceId 0 kinds think more simply), the crisis turn, `checkEnemy`'s forgetting,
  and being struck (`EntryAffect`: the target taken, the knock-back acts).
- **Checked against the game:** `IMOQ_ORACLE_THINK=1` (with `IMOQ_ORACLE`) makes the client
  write a "think" record per enemy tick: the enemy before, after `think` and after the
  animation, the players and allies it saw, the `ccRand` draws of the tick and of the step, and
  what it did (hit, cast, paid). `imoq_oracle diff --base DIR` replays each race-1 record in Rust
  and compares about 25 fields. `IMOQ_TEST_FIGHT=1` makes Kite tour the magic circles and fight
  what comes (to make records offline), and `IMOQ_TEST_GATE=A,B,C,S` now goes to server S's
  town first. On server 0's 7-79-30 (Heavy Metal, kind 5), 28965 of 28965 ticks agree: every act from
  0 to 9 and its changes, 99 hits, 774 ticks with draws. On server 1's 0-13-30 (Ochimusha, kind
  3, who casts on its own side), 17947 of 17947: 97 hits and 8 casts. (The step itself is checked without
  walls in the record; 408 steps met something the record doesn't hold, and their outcome is
  taken from the record.)
- In a live test on server 3's 0-14-299, the server logged enemy hits by kind each minute.
  Nightmare (race 1) landed 22 to 31 hits a minute with a few spells and no misses, and the
  three Kite fought died with their experience. Earthman Drill (another race, on race 1's AI
  until 4f) attacked and cast too, but seemed to take no hits: 4f found its ordinary hits do 0
  (below).
- **Found on the way:** a spell for an ally (type 0x10000) passes over allies that already hold
  its condition (`ccCheckTargetConditionBySkill`); the record now says which do, and the server
  counts none until 4g. `moveEnemy` eases `hitSpd` toward 0.8 per retry and back to 1.0 when it
  meets nothing, and draws `optFlag1`; 4d's step lacked both. Kinds of the field lists the
  server didn't load used fallback animations silently: now logged with their mask.
- **Not yet:** the other races' `action` and their own `think` (done in 4f); an enemy's hold on a player (`EntryAffect` type 5) is the player's game's.

### 4f: every race (2026-12-06)

The 21 other race files ported line for line, one Rust file each (`imoq_world::enemy::r2` ..
`rz`, by `ccEntryRaceTbl`: enemy2-4, A-I, K, L, P, S-W, z). Each sets its model type by kind and
ports `action` and its own move with the same `ccRand` draws in the same order; the shared
`ccEnemy` code keeps one copy.

- **Beyond `action`:** enemyG's gold carriers (kinds 131-138, 140-143, 147-150, 154-157) think
  their own way (`thinkGold`, `checkGold` with `ccRandS` and the member's place in its group);
  enemy3, enemy4 and G type 4 reweigh their skill lists; enemyA starts with its animation flag
  set; enemyC's drift stop; D type 3 (97-99) sinks while down and U and W bob (`zoffs`, which
  `moveEnemy` keeps above the ground); L type 3 (203-206, event areas) changes its spells while
  it fights (`setExtendSkill`) and has 999 SP. Breaths, weapons, dust and lights are drawing
  only: no race's `exclusive` or `note` hits anyone.
- **Shared fixes found on the way:** spells pay SP as `_ccSkillRequest` does (and it may go below
  0); a condition spell (0x20000) passes over a player who already has its condition or would
  resist it (`ccCheckTargetConditionBySkill`, `ccCheckConditionSkillSuccess`: the record now
  carries each roll's answer); animation tables have 13 slots, not 11; `actEscapeX` goes to an
  attack through `setAct(6)` (a second draw).
- **Records of chosen kinds:** `IMOQ_TEST_KINDS=a,b,c` makes a field hold those kinds and
  `IMOQ_TEST_SPAWN=1` spawns a group of each in turn before Kite (every 10 s while fewer than 4
  are near), so every race was recorded on field 0-14-299 without waiting for portals.
  The think record now also writes the race's own state
  (`pcOracleState`: drift, gold, L's), `zoffs`, the bob counter and each player's body, spirit
  and conditions.
- **Checked:** 25 runs of three kinds each, every race: about 500000 ticks, all the same but for
  two kinds of difference left on purpose. L type 3 picks its spells and refills its SP only
  while it's on Kite's screen in the game, and always on the server (23 ticks of kind 203's SP).
  A spell on an ally measures from where `checkEnemy` saw the ally, which the record's ally list
  doesn't always hold (3 ticks). Gold carriers appear only in events, so `thinkGold` is ported
  but not recorded.
- On 0-14-299 with `--no-dynamic-timestep`, Nightmare landed 30 to 52 hits a minute with 6 to 19 spells, Earthman
  Drill hit and cast, and the server now logs players' hits by kind too (landed, blocked,
  missed). Kite's hits on Nightmare landed (it died); all 15 on Earthman Drill were blocked:
  kinds 53 and 109 have `Exdefense` 1, so ordinary physical hits do 0 until their physical
  defence is lowered, as in the game.
- **Not yet:** an enemy's conditions and its effects on players (4g).

### 4g plan: conditions (2026-12-06)

What the game does (common.cpp, skill.cpp, enemy.cpp):

- **State:** each character holds `ccCondition` (16 timers in frames: poison, paralysis, sleep,
  confusion, charm, curse, speed with its `speedValue`, regeneration of HP and SP, hold; and
  critical, dying, drain, invincible, which `ConditionBattleEffect` refills each frame from the
  gear or the enemy table's `beff`) and `temp`/`time`: raised or lowered battle abilities,
  attributes and tolerances with their timers. `CalcReal` adds `temp` to the real stats every
  frame, so they change damage both ways.
- **Each frame** (`ConditionTimeCount`): the timers run down; poison takes 1/100 of the most HP
  every 90 frames, a curse 1/100 of the most SP every 90 (and stops SP coming back), the
  regenerations give 1/50 every 60. Each is a hit on itself (`EntryAffect` 3, 4, 9, 10).
- **The AI** (enemy.cpp): paralysis and sleep stop it (no attack, speed 0, back to act 0);
  charm makes it fight its own side (`ccSearchNearPerson` for the nearest enemy), confusion the
  nearest of anyone, both with its first attack only (`madFlag`); `speedValue` scales its pace.
- **Condition skills** (`_ccSkillModifyCondition`): a table of what each of skills 156-181 and
  296-303 sets (enemies' timers longer than players'); an ailment can be resisted by body or
  spirit tolerance (`ccCheckConditionSkillSuccess`), one already held fails, an area one
  (`targetRange` > 0) takes everyone of that side in range. The hit told is `EntryAffect` 0x11 (a
  buff) or 0x12 (an ailment).
- **Spells** (`ccSkill::Main`): heals (`HealingSystem`), cures (`RecoverySystem`), and the attack
  spells' systems (Tornado, Fall, Convergence, Upheaval, Summons), each hitting on its own
  frames, some more than once, some everyone near the spot (`ccSkillDamage` at a position).

The client already takes all of this from a server (the C++ server's): a condition skill on Kite
(`kAffect` 0x11/0x12, p1 the skill: its game sets the condition as the skill does), a damage tick
(t 3), and `kCond` authority over Kite's conditions (`kCondUp` with what changed them).

Steps:

- **4g1, enemies' conditions:** the state, `ConditionTimeCount`, `ConditionBattleEffect` and
  `temp` in the real stats, the AI's branches (paralysis, sleep, speed; charm and confusion with
  enemies as targets), every `EntryAffect` kind on an enemy. Conditions reach enemies from
  players' condition skills (`kAffect` 0x11/0x12 from the client, which rolled the success; the
  server checks the skill and the reach) and from their own side's buffs (next step). Checked by
  think records with the timers and `temp`, Kite casting condition skills on enemies
  (`IMOQ_TEST_CAST`).
- **4g2, enemies' spells as the game's:** `ccSkill::Main` for enemy casters: the condition
  system (on players and on allies), heals, cures, and the attack systems' frames and areas.
  Checked by records of each skill's effects (who, when, what).
- **4g3, players' conditions on the server:** the server keeps each player's conditions (its
  own skills' and the reported ones, judged by the claims as the C++ server did), poison and
  regeneration ticks, `kCond` authority, players' SP.

### 4g1: enemies' conditions (2026-12-06)

`imoq_world::cond` holds a character's condition timers and `temp`/`time`, runs them down as
`ConditionTimeCount` does (the ticks are hits on itself) and sets them as
`_ccSkillModifyCondition` does for each condition skill. An enemy runs it in `CalcReal`, adds
`temp` to its real stats (so a lowered defence lowers it for every hit), paces itself by
`speedValue`, mends its protection (`PPcount`), and reads its conditions in the AI: paralysis and
sleep stop it; charm (the nearest of its own side) and confusion (the nearest of anyone) set
`madFlag`, its target can be one of its own side or, with none near, itself, and it fights with its
first attack only. Every `EntryAffect` kind reaches it (`affectEnemy`: hurt, healed, SP, raised);
a death clears its conditions, as does no player being left. Race G's carriers shake conditions
off faster. A player's condition skill on an enemy (`kAffect` 0x11/0x12, the player's game having
rolled the resistance) is checked for its kind and reach and set on the server's enemy; the
snapshots carry an enemy's conditions (`cond_bits`), so everyone's copy shows them.

- **Checked:** the think records now hold every timer, `temp`, `time`, `madFlag`, protection and
  the target as a mark (`IMOQ_TEST_CAST=a,b,c` makes Kite cast condition skills on the enemies he
  fights). With Nightmare under charm (600 ticks), confusion (600), mad (689), sleep (900),
  paralysis (900), poison (3060), curse (2970), slowness (1800) and lowered stats (1890): 25785 of
  25785 ticks the same, and 48450 of another run's. The earlier records are unchanged (b, d, the
  per-kind runs).
- **Found on the way:** an enemy's death clears its conditions in the game (a poisoned one dying
  of its last tick showed it); a mad enemy whose side is gone turns on itself.
- A live run with `IMOQ_TEST_AUTOHIT` accepted 23 condition skills on the server's Sand Mountains (paralysis, charm,
  confusion, sleep, poison, lowered attack); the ones Kite's game rolled as resisted were never
  sent.

### 4g2: enemies' spells (2026-12-06)

`imoq_world::spell` is `ccSkill` for an enemy's spell: `_ccSkillRequest` makes it, and
`ccSkill::Main` steps it once a frame after the enemies (as the game: its skills thread runs
after the enemies and after the effects). Main forgets a caster that is down, ends a spell whose
target is gone (some go on at the spot), holds its targets each frame (`ccSkillHold`), and
runs the system for its kind:

- the condition system (on players, and on allies from a charmed or confused caster, each one
  rolling to resist);
- heals 75 frames on, the caster paying then;
- cures and revival;
- the five attack systems, timed to the frame:
  - Tornado: nine hits, from frame 35, every 5th frame.
  - Fall: meteors land 20 frames after they are made (thunder ones 22).
  - Convergence: charge pieces hit on 49.
  - Upheaval: pillars hit on 49 and 69.
  - Summons: a strike on 52.

At levels 3 and 4 the spell runs on an effect element from effect2.cpp: its hits and its end
are a schedule worked out tick by tick from the element's code. Some come from records: the
wind and thunder summons, and the soil summons' strike. A spell doesn't touch anyone itself.
It asks for the game's calls (`ccSkillDamage`, `ccSkillDamage2`, `ccSkillRecovery`,
`ccSkillModifyCondition`, `ccSkillHold`), and the zone (`zone_spells.rs`) works each one out
against everyone in its area (`DistXY`), in order.

- **Checked:** the client writes a "spell" record per spell begun and an "aff" record per
  `EntryAffect` by an enemy (who, on whom, which kind, which skill). `imoq_oracle diff` runs each
  enemy spell again in Rust over the recorded frames and compares whom it touched, on which
  frame, and how. Records are relative to the lead player, but a spell keeps its spots in world
  coordinates, so the think records now carry `pw`, the player's world position, and the check
  works in world coordinates. (Before `pw`, every hit missed while Kite ran from the cast spot.)
  Results over nine runs: 530 spells, 477 exact, 53
  within 3 frames (the draws below), none different. That covers condition skills, Healing,
  Restorative and revival, Tornado 2-4, Fall 1-4 (rock and thunder meteors), Convergence 1-3,
  Upheaval 1-3 and Summons (soil, fire, wind, thunder, dark). 14 more were cut off by a record's
  end. The think replays of the same runs are exact except kind 150 (below).
- **Within a frame or two, as the game draws them:** some timings come from libc `rand()` in
  the effects (a charge piece's distance, where rocks fall, the soil summons). The server takes
  the most common frame: Convergence's hit is on 49 or 50, level 4 rocks end on 74-77, the soil
  summons strikes on 91-94. The checker counts these apart ("within 3 frames"). The
  elements' own `ccRand` draws (where pieces fall) are not the server's to match.
- **Found on the way:** middle bosses (base type 0x40: kinds 58-60 and others) have no
  animation table of their own. They move as the kind in their gold field
  (`ccAddRequestFileListEntry` copies its table and model), and `Tables::enemy_anims` now does
  the same: kind 59's 16628 ticks went from 3816 different to none. Level 1 Fall's
  `(count - 20) % fsDelay[0]` divides by zero in the source (`fsDelay[0]` is 0); a level 1 spell
  makes its one meteor on frame 20 all the same. A cure only reaches the record when it took
  something off.
- On 0-14-299, kind 109's level 3 Upheaval hits Kite three times a cast
  through the server, now as 15-40 spell hits a minute, where 4g1's one-hit stand-in gave 5.
- **Known gap:** kind 150 healing a far ally: 31 ticks of 53753 aim at that ally from a slightly
  different place. This is the ally-target snapshot timing already known from 4f.

### 4g3: players' conditions on the server (2026-12-06)

Each player on the server now has a condition state (`Player::ct`, the same `cond::State` as
an enemy's). It is set in three ways:

- By enemies' condition skills, as `_ccSkillModifyCondition` sets them (the player's durations).
  Their game sets the same, told by the hit.
- By their game's reports (`kCondUp`), judged as the C++ server judged them (`cond::judge`, a
  port of `judge_cond`). Their first report is taken as it comes. After that, a new ailment or
  lowered stat is always taken. A gain (a buff, regeneration, haste) is taken only with a
  condition skill claimed, or while it was already on. An ailment or lowered stat is removed
  only with a cure claimed, or when it had under a second left.
- By running down every frame, as `ConditionTimeCount` does. A player going down clears them,
  as `player.cpp` does.

The server sends what it keeps (`kCond`, the 100-byte `ConditionNote`) when its signature
changes and every 30 frames, starting after their first report. Their game takes it when it has
differed for half a second.

What the state does on the server:

- **Stats:** raised and lowered stats go into the player's real stats, so an enemy's hit on a
  lowered defence does more and a lowered tolerance resists less.
- **Enemy AI:** an enemy passes over a player, or an ally, who already holds what its spell gives
  (`has`, `ccCheckTargetConditionBySkill`). `has` was always 0 before: enemies' conditions are
  now read the same way.
- **HP:** HP changes from ticks stay their game's to report (`kHpDelta`), as with the C++
  server: poison's losses are taken as reported, and the regeneration the server's copy had is
  allowed on top of the 5% allowance.

The gear's battle effects (critical, dying, drains, invincible) are in the note but are each
game's own: the server echoes theirs.

- **Checked:** unit tests cover the note (byte layout, round trip, the client's signature) and
  the judge (first report, a cure, a buff with and without a skill, a new ailment, down).
  With `IMOQ_TEST_FAKEBUFF=1` (Kite raises his attack by hand every 5 s, with
  no skill): the server refused it each time ("a raised stat no skill gave"). Kite's game took the
  server's conditions back each time, 8 of 8, and nothing else differed.
- **SP stays their game's word:** the protocol has no SP message, the client reports its SP in
  its presence, and only the player's own game spends or regains it (casts, a curse, `regeneSP`).
  The server takes it as reported, as before. Making it the server's would need a `kSp`/`kSpDelta`
  pair like HP's. That change is left for the milestone that changes the client's messages
  (milestone 5's menus).
- **Not tried live:** an enemy's condition spell on Kite through the server. Field 0-14-299 has
  no such caster. The path is the one the oracle checked (4g2) plus the unit test.

### 4h: Data Drain, protection, boxes and drops (2026-12-06)

- **Protection** was already the server's: its own hits wear it (`damage::calc`, as
  `CalcBattleDamage`), break it into a 300-frame count and mend it to half, and the snapshots carry
  `pp` and `ppcount`, which is when the client offers Data Drain. The client's `kProtect` (3000) is
  still ignored. Fixed here: the server's enemies always wore protection. The game skips it for a
  race's first kind (`ccCheckDrainEnemy`), which is what a drained enemy becomes
  (`Tables::drained_kind`).
- **Data Drain** (`kAffect` 13, a player on an enemy): taken when the enemy is up, its protection
  is broken, and the player is within Data Drain's reach (skill 2: 2000, plus the enemy's width
  and the usual slack). The enemy goes and its drained kind (`ccGetDrainId`: a middle boss's base
  kind, else the race's first kind) stands in its place facing the same way. It is held untouchable
  (`dead` 1, as `entryDrainEnemy`) for 60 frames, or 30 for a kind that isn't a race's first, and
  takes the drained one's place in its spawner. The player's game plays the scene and gives the
  rewards (its item roll and infection), as before: those move to the server with items in
  milestone 5.
- **Drops:** a dead enemy leaves a box 1 time in 4 as its death ends (`entryEnemyObject`: Treasure
  or Risky Treasure, half each), where it fell. A portal's 1 in 8 is now a box too
  (`entryCircleObject`, facing the opener), and that portal doesn't open again while its box is
  shut. Boxes go out as `kDrop` with params of -1, so each game fills its copy as the game does
  (a Risky one's trap is its own). Players who arrive later get the boxes still shut. The server
  keeps at most 64 per field.
- **Rolls (`kLoot`):** a player's game reports a box it opened and what it found in it. The server
  takes it only for a box it left, within 80 of the reported spot and 800 of the player. That box
  is then gone, and the opener and their party members whose games have it roll for the item (in
  everyone else's game there it opens without a roll: kLoot 6, `what` 4; until 2026-12-18 the whole
  field rolled), as the C++ owner ran rolls
  (`online.cpp`: offer, who chose what, need beats greed, the best choice's highest d100 wins with
  ties rolling again, closed after 30 s with silence as a pass). The item is still the opener's
  game's word (only its category and id range are checked). `AreaItem` moves to the server with
  items in milestone 5.
- **Checked:** a unit test drains an enemy (refused while its protection is whole; then the drained
  kind, held at `dead` 1 for 60 frames and shown so), leaves a box, refuses an opening where the
  server left none, and runs a roll to its winner. Tested on field 0-13-26 with
  `IMOQ_TEST_AUTOHIT`, `IMOQ_TEST_DRAIN`, `IMOQ_TEST_OPENBOX` and
  `IMOQ_TEST_AUTOLOOT`. The server broke protections with its own hits and took Kite's three Data
  Drains (Miasma Wyvern, kind 276, became kind 267, which Kite's game showed). Of three kills, one
  left a Treasure. Kite's game made it, opened it, and won the server's roll for its Spiral Edge.
  Field 0-14-299 is no use for this: kind 109 blocks all of Kite's hits there. Kite's auto-hit
  had swung only once a minute at enemies that keep away (Maxwell), so it now swings at the skill's
  own reach.
- **Not seen live:** a portal's box (1 in 8, at a portal Kite opens). It takes the same path as an
  enemy's box once made.

## Milestone 5: field menus that don't pause (plan, 2026-12-06)

What already exists, from the online branch: a UI mod can use Kite's skills and his fight items
without a menu (`input.use_skill`, `input.use_item`, `game.actions`: `port/game/actions.cpp`, the
same `ccSkillRequest` and `ccUseItemRequest` the menus finish with, the same targeting and checks).
Tools go through `menu.act("use_item")`, and a Data Drain from a mod opens only the drain's own
scene. `menu.act` also covers equip, discard, key items, gate out and the party, but only while the
game's own menu is open. So the plan's first step (proving the game's routines can run outside the
menu) is done. What's left:

- **5a, SP on the server.** `kSp` (44, server to player: `[44, sp i16, maxsp i16]`) and `kSpDelta`
  (45, player to server: `[45, amount i16, kind u8, skill i16]`), like `kHp` and `kHpDelta`. The
  server keeps each player's SP. Their game reports its own changes:
  - a skill's cost (kind 0, with the skill): checked against the table and the SP the server
    has, and remembered. A player's hit with a skill needs that skill paid for in the last few
    seconds, or the server refuses it;
  - an item's gain (kind 1, as heals are claimed);
  - anything else (kind 2).

  The server's own gains are allowed for: `regeneSP` ticks, a weapon's SP drain, a level up. The
  client takes the server's SP when it has differed for half a second, as with HP.
- **5b, the field's command window.** An interface in the game's look (aero's), with a fixed
  layout: skills, items, tools, Data Drain and the party's status, built on those actions. On a
  field run by the mmo server, the game's Personal menu button opens this window, and the game's
  menu, which would stop Kite's game, doesn't open.
- **5c, what the window still can't do.**
  - Equipping mid-fight, discarding and key items: new actions that run what `menu.act` runs, but
    without the menu open.
  - Party members' orders and their skills and items (the member menu, 21), where a party has
    NPC members.
  - Boxes: the box menus' still screen is dropped, as quick pickup does.
  - Field objects (springs, food, symbols) keep the game's own menus. They're out of a fight.
- **5d, Data Drain's scene.** It plays in the player's game while the world goes on. On the mmo
  server the default is the game's own "no Data Drain scene" option (`saveData->drainDemo`), so
  the drain is instant.
- **5e, items on the server.** The inventory the client reports (`kInventory`) becomes the
  server's, judged as conditions are: the first report is taken as it comes. After that a gain
  needs a source the server knows:
  - a roll it decided;
  - a box's contents, which the server rolls itself (`AreaItem`);
  - Data Drain's reward (`ed->item`, with the infection);
  - a shop (towns are milestone 2's, so a shop's sale is reported and checked against its list).

  A use needs the item, and a heal or SP claim needs a use.

Each step is checked against the real client before the next.

### 5a: SP on the server (2026-12-07)

The server now keeps players' SP as it keeps their HP. It takes their game's SP when they arrive
(and again on a new record, such as a level up), then sends its own (`kSp`) when it changes and
every 30 frames. Their game reports the changes it makes (`kSpDelta`):

- **A skill's cost** goes as the skill starts (`_ccSkillRequest`, type 0), with the skill. The
  server checks the cost against the table and against the SP it has, then takes it and remembers
  the skill. A hit with a skill that has a cost (`kAffect` 1, or a condition skill's 0x11/0x12) is
  refused unless that skill was paid for in the last 10 s. Skills a scroll casts are reported as
  costing nothing. Condition skills pay as they land in the game, so the client counts the told
  cost against that later drop.
- **Losses** are taken as reported. Data Drain's cost is one: its menu sets the SP itself.
- **An item's gain** is claimed as a heal is (`EntryAffect` 8 or 10 on Kite) and capped at the most
  SP in 45 frames.
- **Other gains** are taken only as far as the server's own copy regenerated. That copy runs at the
  game's fastest rate (standing still, out of battle: max SP / 20 a second), because the server
  can't tell those two states as the game does. It also counts `regeneSP` and a weapon's SP drain
  (both reported by their game), and banks at most three seconds' worth.

- **Checked:** a unit test (an unpaid skill refused, the attack free, a wrong cost refused, the
  right one taken along with its hits, a loss, a gain beyond the regeneration capped, an item gain,
  the server's word sent back). Tested on field 0-13-26 (Kite casting Gan Don, 10 SP, and
  Miu Lei, 40 SP, by auto-hit): no hit refused, no SP report refused, and the client never had to
  take the server's SP. The server's SP fell with each cast and climbed back (214 most, 2 a second
  as their game reported it). With `IMOQ_TEST_UNPAID=193`, the server refused all 18 of Gan Don's
  hits as "not paid for" and still accepted Miu Lei's.

### 5b: the command window (2026-12-07)

A UI mod can now claim the game's Personal menu button: `menu.claim("personal")` (and
`menu.unclaim`). On a field the mmo server runs, a claimed press doesn't open the game's menu
(`gamectrl.cpp`, after `CheckOperate(11, 0)`). The press goes to the mod as
`on("menu_claimed", "personal")`. Elsewhere, such as towns or a server that isn't this one, the
button opens the game's menu as before. Only "personal" can be claimed. `game.personal_ready`
(skills and items without a menu) is now also true in battle on those fields, since nothing pauses
there.

aero's hub window and Obsidian's character window claim the button while they're replacing the
game's menus, and toggle on the press. The fixed-layout window is aero's for now: skills, items and
the party. What it still can't do is 5c.

- **Checked:** the UI-mod selftest (claiming another menu is an error; the claim holds while the
  mod draws; a press comes as `menu_claimed`; unclaiming gives the button back). Live on field
  0-13-26 with a probe mod, Triangle in battle opened the mod's
  window, not the game's menu, and Kite kept fighting. A click then cast Mumyn Lei on a Forest
  Hsien through `menu.act("use_skill", ...)` with no menu open. The server took its cost (SP 214
  to 192) and its hits (three Forest Hsiens 570 to 287 HP), and refused nothing. Before the
  enemies came into reach, `menu.can` turned every enemy skill down, as the game's menu would
  (out of reach or off screen).

### 5c: what the window couldn't do (2026-12-07)

What the plan listed, as it turned out:

- **Equipping mid-fight and discarding** already ran without the menu (`menu.act("equip")`,
  `"discard"` with `game.personal_ready`). Since 5b they run in battle on a server's field too.
- **Key items:** every key item the page uses on Kite at once is a reading: the Epitaphs, Harald's
  Notes, the books, the class manuals. Each is a scene that waits for the player's presses and
  stops Kite's game, from the game's page or not, so a menu-less path gains nothing. What was
  missing was a way to that page at all, since a claimed Personal button never opens the game's
  menu. `menu.open("personal")` opens it, as its button would, past the claim (on a click, with no
  menu open, when `game.personal_ready`). aero's and Obsidian's windows have a "Game's menu" button
  for it.
- **Boxes:** quick pickup (the online branch's option, `menu.cpp` `PcQuickPickup`) is always on
  where a server runs the field. A box opens with no wait and no still screen, and the server's
  roll runs as before (`PC_NetLootOpened`, ahead of quick pickup). An item won in a roll goes
  straight into Kite's items with the toast; the item menu doesn't open (`PC_QuickTakeWon`). A
  Risky Treasure's trap box skips its still screen too, and its notice ("Set off trap!") is a line
  in the chat (see [Menus over the running world](#menus-over-the-running-world-2026-12-27)).
- **Party orders** wait. The mmo server has no NPC party members yet, so there are no orders to
  give. They come with the party instances (milestones 6-7).
- Field objects (springs, food, symbols) keep the game's own menus, as planned.

- **Checked:** the UI-mod selftest (`menu.open`: only the Personal menu, only when it could open,
  on a click). Tested on field 0-13-26 with a probe mod (`IMOQ_TEST_OPENBOX=2` opens a
  box near Kite the game's own way: the box made his target, then Action; `IMOQ_TEST_AUTOLOOT`
  takes Need):
  - the probe's click after the claimed press opened the game's Personal menu;
  - five boxes, item and trap boxes, opened with no still screen;
  - Kite's hits went on while the trap's notice showed;
  - each won item reached his items with no menu open.

### Menus over the running world (2026-12-27)

The game's own menus no longer stop the player's game online (`menu.cpp` `PcMenuLive`, `PcLiveBegin`):

- **Over the running world:** the Personal and Party menus and Start's Option menu, in towns too, and
  on a server's field the Spring of Myst's question and talking to a party member. Kite stands still
  (`gamectrl.cpp`: `pauseSW`).
- **Target lists** keep their rows while enemies move (`PcSteadyTargets`; the game sorts them by
  distance each frame). A dead or held Kite can't use what he had chosen.
- **Closed or stopped:** a menu closes when the party member it was open on goes. A scene that begins
  behind one stops the world until it closes, since both would read the same presses (`PcLiveCheck`).
- **Notices in the chat** on a server's field, not boxes (`PC_FieldNotice`): a sprung trap, a disarmed
  one, a symbol's effect, a Zeit Statue's time, the Fairy's Orb, a raised stat and the bracelet's
  evolution. Questions (a full bag, the spring) keep their boxes.
- **Still a still screen:** shops, trades, presents, gruntys, save points, races, books and scenes.

### 5d: Data Drain without its scene (2026-12-07)

On a field a server runs, the Data Drain menu (`menu.cpp` `DataDrainMenu`) works as the game's
"no Data Drain scene" option does (`saveData->drainDemo` 0), whatever the save says. The rest of
the drain doesn't stop Kite's game either:
- the infection's warning and its effect's notice are lines in the chat window, not boxes (since
  2026-12-22). Only the system error, which ends the game, keeps its box: no still screen, and it
  goes by itself after two seconds;
- the bracelet's evolution pages are lines in the chat window too (since 2026-12-27);
- the drained items go straight into Kite's items with the toast (`DataDrainSubMenu`, as quick
  pickup), instead of the item menu for each.

The drain's own short fade and Kite's pause while the infection rolls (about a second) stay as the
game has them. The items and the infection are still the client's own; the server's take on them
is 5e's.

- On field 0-13-26, a probe mod used `input.use_skill(2)` to open the Data Drain menu once an enemy
  was drainable. A
  Miasma Wyvern was drained with no scene, and the server took it (enemy 23 became kind 267). "Viral
  infection has spread!" went by itself, and the drained Rock'n Roll reached Kite's items with no
  item menu. Kite went on fighting after: enemies kept losing HP, and two died.

### 5e plan and 5e1: items kept on the server (2026-12-07)

Towns are relayed, not run (shops, storage, trades and mail stay their games' own), so the server
judges items only in a field it runs. 5e comes in three steps:

- **5e1:** the server keeps each player's items while they're in its field and checks gains (below).
- **5e2:** the server rolls what a box holds itself (`AreaItem`: the box lists by server, the
  area's level, its keyword's item offset and the floor). The unpacked base already holds the
  lists (`TEXT/itemlist.json`, `TEXT/trapitemlist.json`).
- **5e3:** a skill an item cast and SP an item gave need that item's use: a loss in their bag
  (below; heals as such stay capped, not traced to items).

**5e1.** `kInventory` (34) now counts what Kite wears with what he carries, so changing equipment
is neither a loss nor a gain. Their game sends it on a change and every 5 seconds anyway: a field
just opened for them hasn't had one. A field takes a player's first report whole: what they
brought. After that, losses are taken (a use, a discard, a box's swap) and every gain needs a
source there (a credit, for 60 s):
- a roll the server decided, for its winner;
- a Data Drain the server took, for one of the drained kind's three items (`item[0..2]`, as the
  Data Drain menu draws one).

A gain with no source is taken back (`kTakeItem`, 36). Their game hands it over with a notice.

- **Checked:** a unit test (the first report taken; a loss taken; a gain from nothing taken back;
  a roll's item once; one of a drain's three, not two; credits running out). Live on field
  0-13-26 (boxes opened the game's way with Need taken, the drain probe, and
  `IMOQ_TEST_FAKEITEM=60`: a Health Drink from nowhere each minute):
  - the first report held 93 kinds of item;
  - two rolls won (a Fortune Wire, The Death) and the drain's Virus Core H were taken as gains
    from their sources;
  - each of the four Health Drinks from nowhere was taken back;
  - nothing else was refused.

### 5e2: the server rolls what boxes hold (2026-12-07)

The world tables now load the box lists from the base (`TEXT/itemlist.json`: `ItemBoxList`;
`TEXT/trapitemlist.json`: `DangerItemBoxList`, `SukaItemBoxList`). Each label ("D020 Leafblight")
becomes category << 16 | id by its letter in "123456HAGBRDUXTE", and keeps its name. A base
without them leaves the lists empty, and the opener's game rolls as before.

When a box is left, the server rolls it as the opener's game would:
- **Its list.** A Treasure box draws from `ItemBoxList[server * 6 + attribute]`, or 1 in 8 from
  `DangerItemBoxList` (`ItemBoxMenu`). A Risky Treasure draws as it is opened (`TrapBoxMenu`):
  disarmed, from `DangerItemBoxList[server]`; its trap sprung, from `SukaItemBoxList[server]`.
  (Until 2026-12-12 always the second: Fortune Wires and the like, however well it was disarmed.)
- **Its place in the list (`AreaItem`).** An event area uses its own item rank; other fields use
  `(areaLevel - 1) * 25 + 10 + itemOfs`. The roll adds `floor + 1` (-1 in a field) and 0-4, and
  stops at 129 (`FieldCode::box_item`).
- **Its trap.** A Risky Treasure's trap kind is 0, 0, 1 or 2, picked as gmbox.cpp picks it.

`kDrop` sends the item in `param[1]` and the trap in `param[2]`. Clients already copy the params
into the box, and `ItemBoxMenu` and `TrapBoxMenu` keep an item that isn't -1. So every game shows
the same item and trap, and the client needed no change. When a box is opened, the roll is for
the server's item, under its name. If the opener's game reported something else, that is logged
and the server's item still goes.

- **Checked:** a unit test (200 boxes in a field with test lists: Treasure boxes from 10-14 of the
  normal list, sometimes the Danger list, never with a trap; Risky ones from the Suka list with a
  trap 0-2; the params sent; a different reported item replaced by the server's). The data test
  parses the labels. On field 0-13-26, the server rolled a Leafblight
  (Treasure) and a Fortune Wire (Risky Treasure). Both games' boxes held them, with no mismatch
  logged, and both wins were credited as 5e1 gains.

### 5e3: an item's effects need the item used (2026-12-07)

Two of the claims a player's game makes name an item's effect:
- `kSpDelta` kind 4: a skill an item cast. Their game sends it as the skill starts. A Health
  Drink casts Repth, a scroll casts its spell.
- `kSpDelta` kind 1: SP an item gave (`EntryAffect` 8, useitem.cpp: the souls, Noble Wine, Risky
  Coffee).

Once a field has their bag (5e1), each of these waits for a matching use: one item gone from the
bag. For a skill, that is an item of category 10 or 11 whose table skill it is. For SP, it is one
of 10:18-22. A use may come before its claim or up to 2 s after (`USE_FRAMES`), and each use backs
one claim. When the use comes, the skill counts as paid for (its hits are taken) or the SP is taken
under the old cap (the most SP in 45 frames). A hit or condition of the skill that lands while its
claim still waits (a tarot's can, between two bag checks) is held (`Bag::held`) and taken with it.
A claim with no use is refused and logged. The skill's
hits then aren't taken, and the next `kSp` puts the SP back.

The client changed in two ways:
- **Every 10 frames.** It now checks Kite's bag every 10 frames, not every second, so a use
  reaches the server before its claim runs out. It still sends the bag only on a change, and every
  5 s anyway.
- **Kind 5.** SP a skill or condition gave (`EntryAffect` 10: a weapon's drain, SP regeneration)
  now has its own kind, 5. The server judges it as kind 1 was judged before.

**Not done: heals.** A heal (`kHpDelta` 1) isn't traced to an item. The game's heals come from
Repth cast by anyone, Noble Wine and Risky Coffee, queued recoveries (`recoveryReq`), and the test
aids (`IMOQ_TEST_HP`, `IMOQ_TEST_SELFHEAL`). The client can't tell the server which one landed.
Heals stay capped at the most HP in 45 frames. An item's Repth is itself a kind 4 claim, which
now needs the drink.

- **Checked:** a unit test:
  - a claim before its use and after it;
  - an item's SP with no use refused once it has waited;
  - a drink's use doesn't back an SP claim; a soul's does;
  - kind 5 needs no item.

  Live tests on field 0-13-26 covered these cases.
  - `probe5e` claims the Personal button. It then alternates an SP skill and an item through
    `menu.act("use_item")`. Kite carries Noble Wine.
  - `IMOQ_TEST_FAKECLAIM=45` sends a Repth and 20 SP for no item every 45 s.
  - Every fake Repth was refused, and so was the fake SP whenever Kite was below his most SP.
  - A real Noble Wine's SP was taken (`used item 10:21 for 9 SP`).
  - No real use was refused.

### Milestone 5 done (2026-12-07)

5a-5e3 are in. Two pieces are deferred:
- **Party orders**, because the mmo server's parties have no NPC members.
- **A shop's sales**, because towns are relayed: shops stay their games' own.

## Milestone 6: dungeons (plan, 2026-12-07)

**How the game does it.** `WORLD_MAN::GO` builds a keyword dungeon once per visit, all floors at
once (`new DUNGEON(code)`, `Generate`, world_man.cpp:2142).
- **Inputs:**
  - `dungeonSeed[0..2]` (`fieldrand`, already in `FieldCode::dungeon_seeds`).
  - The size, which picks {floors, rooms} from `dungeonData` (world_man.cpp:364): {2,5} {2,5}
    {2,7} {3,7} {3,9} {4,7} {4,9} {4,11} {5,7} {5,9} {5,11}.
  - The dungeon type, from the field type (`SetDungeonTypeFromField`).
  - The volume and server, which change the room-size odds.
- **Floors:** each floor's rooms grow on an 80 x 80 grid of 750-unit cells from a centre room
  (`MakeFloor`, `FOOT`, dungeon.cpp:3343-3700). Room 0 is the way in. A dead end is the way down,
  and on the last floor one dead end holds the Gott statue.
- **Rooms:** each room's model comes from the `ROOM_INFO` tables by its door mask (dungeon.cpp:397-892).
  Its dummy nodes place the boxes (`OBJ_0ppi`), circles (`OBJ_0ppm`), the statue (`OBJ_0ppg`) and
  the stairs' start (`OBJ_0ppp`).
- **Positions:** rooms keep their place on the floor's grid (`pos[level][room]`), which is what
  lets the floor-scene branches draw a floor whole.
- **Population:** once per dungeon (`EntryGimmick`):
  - boxes: 1 in 5 markers left empty; 10% food (forest), 20% food, else a box;
  - a circle at every circle marker, its enemies ranked `(level-1)*25 + 10 + enemyOfs + floor+1`;
  - the statue: an idol whose items are `idolItemList` and `idolSubItemList`.

  Breakables are picked on each room entry.
- **What doesn't match between games.** Every game builds the same layout, but box, trap and idol
  contents are each game's `rand()` at opening. Rendering code (`SetRoom`: lights, objects, forest
  fireflies) draws from the same `fieldrand` stream. So a server that places boxes and circles as
  the game does has to draw those too, from the light patterns' counts and the models' markers.

**Floors as zones.** The server runs each floor as one zone, with the rooms in floor coordinates:
- The floor's hit meshes are the rooms' meshes at their places.
- Players and enemies keep the room they are in (`game->block`).
- The client is main's room-by-room game: each player is sent only their room's enemies, boxes
  and circles, and changes room through the game's own doors.
- The floor-scene branches (a floor as one scene) stay experimental: out-of-bounds gaps between
  rooms, and NPC members who can't follow through doors. Nothing here depends on them. A served
  floor could help their missing-enemy problem if they're picked up again.
- Doors keep a fight in its room, as each room's walls do now.

**Steps:**
- **6a, the layout.** `imoq_world::dungeon`: `Generate` in Rust (`dungeonData`, `MakeFloor`,
  `FOOT`, `MakeRoom`, the `ROOM_INFO` tables exported from dungeon.cpp). It also reads the room
  models' markers and hit meshes from the base. Checked against the game with a dump switch, like
  4d's `IMOQ_TEST_HITDUMP`: every room's model, place, rotation and markers, per floor, for many
  keywords and every dungeon type.
- **6b, served floors.**
  - `area 2` places become the server's: one zone per floor, with enemy and player positions
    across rooms.
  - Room-filtered snapshots, drops and circles; the stairs move a player between the floors' zones.
  - The gateway hands a player over as for fields.
- **6c, circles and enemies.** A circle per marker, ranked by floor, fought as fields' are (4e-4h).
- **6d, boxes and the statue.**
  - Boxes per marker, with their `fieldrand` draws mirrored, and contents rolled by the server
    (5e2's roll, now with the floor).
  - The idol's three items, credited as gains (5e1).
  - Breakables per room entry.
- **6e, party instances.** Who shares a dungeon (below).

**Decided (2026-12-07, the user): party instances.** One copy of a dungeon per party: a party's
statue and boxes are its own, and strangers with the same keywords get their own copy. A floor's
zone is keyed by its place and the party's leader (a player alone is their own leader).

### 6a: the layout (2026-12-07)

`imoq_world::dungeon::Dungeon::generate(tables, code, index, volume)` is the game's `Generate`
for a keyword dungeon (None for an event area's hand-made one). It builds every floor at once from
`fieldrand` seeded with the dungeon's seed, as `WORLD_MAN::GO` does.
- **Floors:** `dungeonData`, the size and A==131 rules, forest types making one floor, rooms per
  floor (`roomNum + fieldrand(5)`, 12 at 15 or more), and `MakeFloor`'s grid of `FOOT`s with the
  ways up and down.
- **Rooms:** `MakeRoom`: the first `ROOM_INFO` row whose exits match the doors, then
  `fieldrand(num)` into that row's room list (TEXT dungeon.json). The tables are exported from
  dungeon.cpp by `tools/gen_dungeon_rooms.py` into `dungeon_rooms.rs`. The statue room
  (`SYM_ROOM`) is a one-door medium room on the last floor (any floor in a forest).
- **What rooms place:** `SetAllGim` reads the room models' markers (the first frame of each
  `ANM_*` animation in the type's `SD?.CCS`, `imoq_data::world::RoomModel`):
  - boxes (`OBJ_0ppi`, 1 in 5 dropped);
  - circles (`OBJ_0ppm`);
  - the statue (`OBJ_0ppg`, `OBJ_o_fountain_l0_`);
  - forest spots (`OBJ_0ps0`-`3`, 3 in 10 dropped, each with its offset);
  - the stairs' starts (`OBJ_0ppp`).

  Each one's place and facing are worked out as the game does:
  - A marker's matrix is `sceVu0RotMatrix`'s: scale, then Z, Y and X turns post-multiplied
    (`v * S * Rz * Ry * Rx`), then the room's turn and place.
  - Boxes face `atan2(dx, -dy)` of the point 150 ahead.
  - Circles face the game's `atan2` of that point's absolute position (a slip in the game, kept).
  - The statue and forest spots face where the marker's X axis points (`MatrixZDirection`).
- **What's left for later:** the rooms' hit meshes come with 6b, when a served floor needs them.
  `Dungeon::rand` is `fieldrand` after `Generate`, for 6d to go on drawing from (`SetRoom`'s
  lights and objects, `EntryGimmick`).

**Checked against the game.** `IMOQ_TEST_DUNGEONTOUR=A,B,C;...` takes the client from a town
into each keyword field's first dungeon and logs the layout as the game makes it
(`PC_DungeonDump`, called from `WORLD_MAN::GO`). The `dungeon_dump` example prints the server's
for the same keywords, and `tools/mmo_dungeon_check.py` compares them line by line (positions
within 1 unit, facings within 0.01 modulo a full turn).
- Result (2026-12-07, Windows, server 3, volume 4): 12 dungeons of types 0-3, with 2 to 5 floors,
  are the same in every floor, room, model, place, turn, stair start, box, circle and statue.
  6 forests (type 8, one floor) are the same too, with their statues and forest spots. A
  forest's first `ChangeArea` back to the town may not take, so the tour tries again.
- Tests without game data (`dungeon::tests`): made-up room lists and a box marker. The box faces
  as the game has it in every room turn, a seed always makes the same dungeon, every floor has
  its ways up and down, and every door leads to a room.

### 6b: served floors, one copy per party (2026-12-07)

The server owns a keyword dungeon's floors as it owns fields: each floor is a `Field` (`place`
with block -1), keyed by its place and the party's leader (`Key` in main.rs; a field's key has
`SHARED`).
- **Parties:** the host now surfaces the guest-to-guest messages it relays
  (`imoq_net::Event::Relayed`). The server reads kParty (taken only from the leader it names) and
  kLeave from them; a player gone leaves every party. A player's floor is their leader's copy,
  and a party change moves them at once (logged: "player P's party is now player L's").
- **Rooms:** the client takes one place per server peer, a dungeon's with its room. So a floor's
  peer sends each player a kServe of their own room, to them only: as they arrive, as they change
  rooms and every 2 s. Leaving the floor (stairs, the field, the party) brings a kServe with `on` 0
  for that room. Nobody else hears of a party's floors (a newcomer is told only the shared fields).
- **Layout:** kFieldKinds from a dungeon also carries the volume and which of the field's
  dungeons (wire-protocol), and the first one lays the dungeon out (6a's `Dungeon::generate`).
  The floor checks each player's reported room against the layout's cell at their position
  ("the layout has room R at x,y").
- **kEnemies** from a floor carry the player's room, as the client checks (6c fills them).
- A floor nobody is on closes after a minute, as a field does, and is laid out again on return:
  6d keeps a dungeon's boxes and statue for its party across floors.
- Not handled: a field type 4's second dungeon shares the first's floor zones (kState doesn't say
  which dungeon; the first kinds message's index lays it out, and a different one is logged).

**Test aids:**
- `IMOQ_TEST_INTO_DUNGEON=1` takes Kite into the gated field's dungeon, fight or no fight.
- `IMOQ_TEST_DUNGEON_HOPS=F:R,...` walks him through rooms and floors (the overlay's warp).
- `IMOQ_TEST_PARTY=lead` makes a guest invite as a host would; `IMOQ_TEST_GATE` waits for the
  party and takes it along (`PC_PartyGateOut`).
- `IMOQ_TEST_FOLLOW_IN_BATTLE=1` lets a member follow while the field's enemies are on them.

**Windows test results (2026-12-07)**

- One client entered the 1-14-28 dungeon, visited rooms 3 and 5, went down to floor 1 room 2, then returned.
  Its game took each floor's peer as the owner of each room ("server 17 runs area 2 zone 1014028
  floor 0 room 5"). The layout put every room Kite was in at his position, the stairs' starts
  included, and the old floor's peer said it ran nothing as he left.
- In 0-13-26, a party member followed the leader through the gate, into the dungeon,
  down and up, and was on the leader's copy each time (one floor zone, "2 there").
- Server test `a_party_shares_a_dungeon_floor_and_strangers_get_their_own`: three players alone
  get three copies; a kParty moves the member to the leader's copy (and its old copy says it runs
  nothing); a room change is served by the same copy; a stranger hears nothing of it; leaving
  the party gives a copy of their own again.

### 6c: circles and enemies on served floors (2026-12-07)

A floor is fought on now, as a field is (4e-4h), with its rooms kept apart.
- **Terrain:** each room's object hits (`RoomModel.hits`) are baked into floor coordinates
  through their markers' matrices and the room's turn and place (`Dungeon::floor_terrain`; a
  mirrored marker's triangles are turned back round). `Terrain::floor` doesn't wrap and has no
  heightmap: where no floor mesh is under a point, `land` keeps its height, as the game's test
  misses.
- **Copies:** a room's copies (`OBJ_w_2s10_09`) are ExtObj chunks. Under each room's root object
  each one links to the object whose model (and hit) it shows, and that differs between rooms:
  `OBJ_w_2s10_09` is `OBJ_w_2s14_`'s 900-wide wall in ANM_sd1m2n00. Taking the name's own
  `OBJ_w_2s10_` (300 wide) left gaps in the walls, and small enemies (a Forest Hsien, width 60)
  walked through them onto no floor. A test aid that steps Kite beside his target then put him
  under the room's floor (an empty screen).
- **Doors:** each doorway (`OBJ_0pae0_*`) gets its door (`ANM_sd?ae0_a` by type) as on its
  first frame, shut. Its frame (`w_9g10_`) holds an enemies-only wall across the doorway, so the
  game's enemies never leave their room, and a served floor's don't either. (A door's leaf is the
  one keyed track in the dungeon archives: the parser takes a keyed track's first key.)
- **Rooms:** the zone keeps the floor's room grid (`Zone.rooms`). An enemy sees only players and
  allies in its own room, and a player's kEnemies holds only their room's enemies.
- **Circles:** a portal spawner per circle marker on the floor, which opens once (for the first
  player to enter its room) and doesn't come back. Its enemies are the field's kinds ranked one
  higher per floor (`FieldCode::enemy_kinds_at(bonus)`, floor + 1; a forest's none).
- Boxes and drops respawn on fields; on a floor they don't (6d keeps them per dungeon).

**Checked:**
- `IMOQ_TEST_HITDUMP` in room 2 of 0,13,26: the game's ground, wall-ray and wall-sphere answers
  on 729 points round Kite are the server's. Its hit models showed the copies' wider walls.
- `floor_terrain_check` (example): per room, the floor under its centre and the wall toward +x;
  with points, the floor under each and any wall between it and its room's centre.
- `floor_escape` (example): a player in a room (`WALK=1`: walking round its middle) and enemies
  out of its circle for 3 minutes, each step onto no floor reported. Before the ExtObj fix,
  Forest Hsiens left rooms 2, 3 and 6 through the walls, and before the doors through the
  doorways; now none leave rooms 2-8. (Room 1 has no circle: its centre is a fenced magma pool.) `SWEEP=1` maps a room's arm walls,
  `PROBE=x0,y0,x1,y1` line-tests along a segment, `SAMPLES=file` compares a hit dump's samples.
- In 0-13-26, a portal opened as Kite entered each of
  rooms 2, 4, 3 and 6, and their enemies were fought and killed there, Forest Hsiens included.
  Every enemy left at the end stood on its room's floor. (Before the fixes, Hsiens stood off
  past a wall or a doorway, out of reach, and the test aid's step after them left Kite with no
  floor: the room went from the screen.)

### 6d: boxes and the statue on served floors (2026-12-07)

A party's boxes and statue are opened once, for the party, and stay so while any of its floors
is open.
- **Boxes:** the client's `Opened` (kLoot 3) on a floor names a box place (a `Box` gimmick
  within 80 of it). The server marks it open in the floor's `FloorState`, rolls what it holds
  (5e2's `ItemBoxList`, with the floor), tells every player on the floor it is gone (kLoot 6,
  `LOOT_GONE`) and starts a roll for the players in its room.
- **Statue:** `ItemIdolMenu` says it is used (kLoot 7, `LOOT_STATUE`) and gives nothing itself.
  The server draws its three items, one from `AreaItem` list 4 (`idolItemList`, server x 6 +
  attribute) and two from list 5 (`idolSubItemList`), each one of five ranks from the dungeon's,
  and the party's players in its room roll for each (since 2026-12-21; before, its user got all
  three). Everyone hears it is used.
- **A quest's item:** an event dungeon's statue may hold its room's own item in place of the
  list 4 one. When an event script asks Kite for that item or takes it (`story::wanted_items`),
  every party member on the floor whose own story is on that event gets a copy, with no roll:
  the event's header lets it run, a step of it is done and it isn't finished
  (`story::on_event`). A member who reaches the floor after the statue is used gets theirs then.
  With nobody on the event the item is rolled for, or is its user's if it is a key item. The
  statues that hold one: events 58, 61, 157, 160, 260, 261 and 355.
- **Reach:** an opening counts when the opener's last position is within 800 of the place or
  the room their game last reported is the place's room. Positions lag a warp or a run-up; the
  room is told on entry.
- **Clients:** a `LOOT_GONE` box or statue in the player's room is shut in their game: its
  gimmick id is cleared and Affect 11 runs, as for an opened box or a used idol. Gones for
  other rooms are kept (32) and applied on entry.
- **Kept per dungeon:** a floor that closes leaves its `FloorState` with the server
  (`floors_used`, keyed as the floor). Reopened, the floor gets it back and arriving players
  hear it again. When none of the dungeon's floors is open, its states are dropped: a new visit
  is a new dungeon, as in the game.
- **Portals once a visit:** `FloorState.portals` holds the floor's portals that have opened (by
  spawner index; the layout is the same each time). A reopened floor opens none of them again,
  and arriving players hear them as cleared (kLoot 6, what 2). The games keep a visit's cleared
  circles gone, so before 2026-12-21 a party back from another floor met enemies and boxes coming
  out of portals it couldn't see.
- Drops on floors go only to players in the drop's room, and again when a player comes back to it.

**Limits:**
- Whether a place held a box or food in each game (`SetItemBox`'s draw after the rooms' own)
  isn't mirrored: any box place takes an opening.
- Breakables (per room entry) and the time statue (gimmick 44) aren't served yet.

**Checked:**
- Tests: proto `statue_use_and_gone_notices`; server
  `a_floor_box_opens_once_for_the_party_and_the_statue_is_used_once` (a box opened once with
  its room rolling, a stranger's spot refused, the statue refused from another room and used
  from its own, a late arrival hearing both).
- In 0-13-26, before the room rule, room 2's box and the
  statue were refused (the statue's user had been warped to its room's centre, exactly 800 off).
  Now the box opens and its roll is won and credited, and the statue's three items are counted.
  With hops `0:2,3:6,0:2,3:6`, floor 3 closed and reopened, and its arrival heard the statue was
  used. The game remembers its own opened box and used statue within a visit, so a revisit
  by the same player shows the server's state only in its log ("told player N ..."). Seeing
  it in another game needs a second party member (6e).

### 6e: party instances (2026-12-07)

6b already gives each party its copy of a dungeon (floors keyed by the leader). 6e covers what a
party does inside it.
- **Party changes in a dungeon:** a player who leaves the party, is dropped, or loses their
  leader (who leaves the server: the party ends) moves to a copy of their own. Unless their new
  party is playing a copy of that dungeon, that copy takes every floor's opened boxes and used
  statue from the old one, added to any it had (`carry_dungeon`). So leaving a party doesn't
  shut its boxes again for more loot. The new copy's enemies and drops start anew.
- **A member's game:** a box or statue the party used is shut there too (6d's kLoot 6, kept
  for other rooms and applied on entry). Players in the room roll for the room's boxes and drops.
- **Client fix:** a member's game kept its puppets of the leader's enemies across a scene
  change, and the new scene freed those enemies. A kill or hit for one of their ids then read
  freed memory: the member crashed going into the dungeon (`take_affects`, kKilled). Each
  puppet slot also stayed taken for good. Now a new place (area, field, floor or room) forgets
  every puppet without touching it (`forget_all_on_move`, net_enemies.cpp). The online branch's
  player-hosted parties have the same code.

**Limits:**
- Breakables and the time statue still aren't served.

**Checked:**
- Server test `a_party_shares_a_dungeon_floor_and_strangers_get_their_own`, extended: the party
  opened a box on floor 0 and used floor 3's statue (closed since); the member who leaves
  keeps both in their own copy. The party's copy is unchanged, and a stranger's copy is the
  stranger's own.
- Two clients in a party tested 0-13-26 across rooms 0:2 and 3:6.
  - A drop in room 2 was rolled for by both players, and the member's open of it just after
    was refused.
  - The leader used the statue. When the member reached its room later, their game logged
    "the statue at 18000 30800 is used already".
  - The leader opened room 2's box. When the member came back to that room, their game logged
    "the box at 31650 42300 is open already".
  - When the leader quit, the server logged "player 2's copy of dungeon 13026 keeps 2 floor(s)'
    opened boxes, portals and statue".
  - Before the client fix, the member crashed entering the dungeon.

### 6f: breakables, the Zeit Statue and a field's second dungeon (2026-12-08)

The rest of milestone 6.
- **Breakables:** each player's game puts barrels, pots, bodies and eggs at a room's
  `OBJ_0pr2*`, `OBJ_0pr4*`-`OBJ_0pr7*` markers on every entry (`EntryBreakObject`; none in a
  forest), and breaking one gives an item one time in three (`ItemObjMenu`: `AreaItem(-1, 3)`,
  `areaItemList`). The layout now keeps those spots (`Dungeon::breaks`). The client reports an
  item it gave (kLoot 8). The server counts it as a gain (5e1) when a spot is there, in the
  player's room, not broken by them since they came in, and the item is one the list gives on
  the floor. Breakables are each player's own: no roll, and nobody else hears. The server used
  to take those items back ("from nothing here").
- **The Zeit Statue:** keywords with A 131 put the Zeit Statue (gimmick 44, type 0x200000) where
  the statue goes. Using it is a time trial (`TimeIdolMenu`): the time since leaving town
  (`gameCnt[2]`) against the five best times in the player's save. A prize is given for each
  place gained, a fixed item for a time in the list but no better place, and another for one
  off the list.
  - The client sends the time and the prizes (kLoot 9).
  - The server keeps its own copy of each player's best times (`Account.time_ranks`, starting
    from the game's list, `timeIdolRankDefStr`) and judges as the game does (`TimeRanks::judge`).
    A time shorter than the server saw since the player left town (2 s slack) is judged at the
    server's.
  - Prizes that match the judgement count; it is used once for the party, as the other statues
    are.
- A Spring of Myst's gift (kLoot 11) counts when the player was within its reach, the item is one
  a spring gives for the one thrown in (`FountainMenu2`), and up to three a visit. The server keeps
  each character's used springs (`Account.springs`: the field's zone and the game's server, the
  newest 100, as the game's `fountainRecord`); a spring used on an earlier visit gives nothing,
  whatever the player's game says (its save keeps its own record and hides the spring).
  - The client shuts a used Zeit Statue in members' games too (type 0x200000 in `open_used`).
- **A field type 4's second dungeon** had shared the first's floor copies (kState doesn't say
  which dungeon). A floor's key now carries which dungeon (`story` -1 - dungeon in the key,
  -1 as the games see it). A player moves to the other dungeon's copy when their kinds message
  names it, and their game then takes the new copy's peer as the owner. No protocol change.

**Limits:**
- A trapped object (type 0x20000, `TrapObjMenu`) isn't one a room places; it isn't handled.
- The Zeit Statue's best times are the server's: a player whose save's list differs (from
  playing elsewhere) may see prizes the server doesn't count, or the other way round, until
  their save catches up.
- A player moving from the second dungeon back to the first is in the second's copy until
  their next kinds message (a moment).

**Checked:**
- Tests:
  - store `the_zeit_statue_judges_as_the_game`: places gained, the list moving down, the held
    and off-list prizes.
  - server `breakables_count_once_a_visit_and_the_zeit_statue_judges_its_prizes`: once per room
    entry, the list's items only, the spot needed; the statue's prizes, once for the party, and
    a time shorter than the server saw judged at the server's.
  - `a_party_shares_a_dungeon_floor_and_strangers_get_their_own`: a kinds message naming the
    second dungeon moves the player to its own copy.
  - proto `breakable_and_zeit_statue_notices`.
- `breaks_check` (example) lists a floor's breakable spots: 0,13,26 floor 0's two in room 1
  are where the game put them in 6d's runs.
- Tested on 131-13-26.
  - Hops `0:7,0:9,0:7,3:5`. Every breakable item Kite's game gave in rooms 7 and 9 counted,
    again after re-entering room 7, and none was taken back.
  - At the Zeit Statue 30004 frames (8:20) after leaving town, both the game and the server
    gave the off-list prize.
  - Hops `3:5`: at 8176 frames (2:16) both gave place 1's four prizes.
  - A rerun at the same time showed the limit above. The server had kept Kite's place 1, and
    his save hadn't, because the run never got past the message. The game gave the four
    prizes again; the server judged the held prize and counted none.
  - The results message used to wait for a button, so on a served field it now goes by itself
    after 4 s with no still screen. The prizes are reported as it closes, which is when they go
    into the bag, so a player reading the times past the credit's minute keeps them.
  - Not seen live: the prizes reaching the bag. The test save's bag is full of kinds, so a new
    prize opens the game's item menu, which waits for a button.

## Milestone 7: the story (plan, 2026-12-08)

**Decided before (2026-12-06):**
- A party's story runs in its own instance.
- The server reads the event scripts' state changes; the players' games play the scenes.
- The Lua scripting API is ported.

**How the game does it** (evmng.cpp):
- **Scripts:** `short` arrays in `evtbl.cpp`, grouped as `eventTbl[bank][50]`. Each group is a
  header condition block, then events, each a condition block (`CheckOpen`) and an execute
  block of `tag, struct` pairs. `eventSub` runs every group every frame.
- **Done events:** bits in `eventFlag[grp]`; steps past 61 go in the save extension.
- **Run levels:** `Execute(…, lv)` runs at three levels:
  - 0 skips;
  - 1 is "flags only" (`eventCatchUp`, `ccEventFlagSet`): exactly the state changes, listed in
    the table below;
  - 2 is the full play: scenes, talk, spawns, warps, holds.
- **Conditions** read the flags, the scene's load phase, the place (scene, town, field,
  dungeon, room), Kite's distance to a marker, items, an action or menu tried (`operate`), a
  question's answer, BBS and mail, party members, friendship, statuses, and whether an enemy or
  boss is there (28, 29). Conditions 28 and 29 are how the story moves on after a fight.
- **Bosses** are hand-written threads (`ccBossEntryStart`, `boss01`-`kyvia04`, about 24k
  lines), not `enemyTbl` families.

**What exists already:**
- The online branch's party story (`net_story.cpp`): the leader's game plays and members replay
  its events from their own copies of the scripts, so every save takes the same flags and items.
  - Load phases are held until the leader passes them; questions take the leader's answer.
  - A member at another story point borrows the leader's story for the party's life (the
    "STB1" capture, about 17.7 KB).
- The engine server (docs/server.md, milestone 6) runs this design whole, with a game process
  per instance:
  - the leader's story arrives as kStoryState;
  - the leader's actions as kOperate;
  - every game, the leader's too, follows the instance's events;
  - the instance owns event enemies and bosses; players' copies of a boss mirror its HP and
    place.
- So the client side of milestone 7 is mostly built: a game that follows an owner's story, and
  holds, answers, puppets and boss mirroring. What the mmo server lacks is the instance itself.

**The state changes (lv ≥ 1):**

| What | Opcodes |
|---|---|
| step and end bits | 0x1-0x3 |
| unlocks (wallpaper, BGM) | 0x66, 0x67 |
| BBS | 0x68-0x6a |
| mail | 0x6b-0x6e |
| news | 0x6f, 0x70 |
| party members | 0x4f-0x57 |
| gates and keywords | 0x59-0x5c |
| items given and taken | 0x5d-0x5f |
| gold | 0x60 |
| desktop items | 0xa7 |
| crisis | 0x73 |
| virus cores | 0x7c |
| towns open | 0x7d |
| colour and skill | 0x7e |
| barred areas | 0x80, 0x81 |
| statuses | 0x8a-0x8c |
| protect break | 0x8d |
| talk counts | 0x8e |
| friendship | 0x95 |
| last town | 0x9b |

The world actions a server must also run (lv 2): spawns (0xb, 0xc), warps (0x64, 0x65, 0x82,
0x83), holds and waits, and the volume's end (0x93, 0x94).

**The plan:** port the interpreter to Rust, for conditions, state changes and world actions;
scenes stay on the clients. The instance is a server zone, as fields and floors are, and every
player's game follows it as it follows the engine's instance.

**Steps:**
- **7a, the scripts.**
  - The base exporter wrote `TEXT/evtbl.json` with only the names (`"tbl": "?"`). It
    gains the bodies, so the server reads them from the player's base and none are committed.
  - `imoq_data::events` parses every group into blocks of typed commands, with a length per
    opcode taken from evmng.cpp's structs.
  - Checked: every group parses to its end, with lengths as `evtbl_registry.inc` gives them;
    the parodies' and volumes' banks too.
- **7b, the story state.**
  - The server reads the save's story regions (the STB1 capture's: `eventFlag`, statuses, words,
    gates, mail and BBS, members, towns, barred areas, key items and the extension's bits) from
    the save it keeps, and keeps them per character.
  - An instance runs on the party leader's story. Members borrow it as on the online branch, and
    take its flags when their progress matches.
  - Checked: the capture read in Rust matches the game's own (`capture()`) for saves at several
    chapters.
- **7c, conditions and state changes.**
  - `CheckOpen` in Rust over the instance's state: the place, the zone's players (Kite's
    distance to markers, from the rooms' and fields' markers 6a reads), the leader's actions
    (kOperate, as on the engine), answers, and conditions 28 and 29 against the zone's enemies.
  - `Execute` at lv 1 changes the story state.
  - Checked as milestone 4 checked enemies: the game logs which events open and what they set
    (`IMOQ_LOG_EVENTS`); a recorder plays a stretch of story (the story runner,
    `tools/runner/port_test.py`) and the Rust interpreter replays its inputs and must open the
    same events with the same flags.
- **7d, players follow the server, everywhere** (the user, 2026-12-08: the server runs every
  player's story, the desktop and towns too, not only event areas).
  - **7d1, the runner** (server side): a story runner per story owner, a party's leader in a field
    or dungeon and each player alone elsewhere (towns, the desktop). It runs the event thread's
    passes (7c) as the game does, over the owner's story: a pass at each load phase the owner's
    game reports reaching (0, 2, 4: then the phase after it goes out), then every frame once the
    scene is up. A step whose actions are all story changes plays at once; any other (a scene,
    a message, a wait, a spawn, a notice) holds the pass until the owner's game says it has
    played it, as the game's event thread waits inside `Execute`, and the pass goes on after it.
    Steps that open go to the players following the owner, with the place they opened at.
    Checked on the recordings: each step's level-2 story changes against the game's (the next
    record in the same frame).
  - **7d2, the client follows the server.** A new `kServer` flag (`kServerStory`): every game,
    the desktop and towns included, runs none of its own script groups (not 400-499 either) and
    plays the server's steps (the follow path the online branch's members and the engine's
    instances use, `net_story.cpp`, widened beyond fields). The owner's game reports what the
    conditions read that only it sees (the scene's facts: its load phase, markers, Kite's place,
    the zone's cast, gimmicks, the open menu, the bag; the recorder's set) when they change, the
    steps it has played (done), its actions (`kOperate`) and its answers. Story changes the player
    makes outside events go to the server too: a BBS post or mail read.
  - **7d3, saves and parties.** The server's story is kept per character as it changes (the
    `Store`, then milestone 9's database) and written into every save it hands back. A member at
    the leader's progress takes the leader's steps into its own story; one elsewhere borrows the
    leader's (as on the online branch). The zone key becomes a struct (party, place, dungeon) in
    place of the floor key's story byte.
  - **7d4, checked live:** the story runner (`tools/runner/port_test.py`) plays a stretch of
    chapters against the server, the desktop's included, with the same saves at the end.
- **7e, world actions and rewards.**
  - Warps move the party between places, including event areas no gate reaches.
  - Spawns make the zone's enemies (event enemies as any others: puppets in the players' games);
    NPCs and merchants stay the players' games'.
  - Items, gold and keywords an event gives are the server's own gains, credited as 5e1's are;
    anything else gained in a scene is taken back.
- **7f, bosses.** The boss threads ported one by one (Skeith first), on the instance; players'
  games keep the boss mirror (`kBossState`/`kBossPos`, Kite's hits and drains to the server), as
  the engine's do.
- **7g, the tutorial and the volume's end.** The first field's lessons are each player's (the
  engine's way); a volume's end (0x93, 0x94) and the ending play for the party.
- **7h, scripting.** docs/server-scripting.md's API on the mmo server (hooks, NPCs, talk, items,
  shops, warps, data, BBS, mail), with the engine's principle: scripts never change the story's
  flags.

**Decided (2026-12-08, the user):**
1. **The server checks:** it runs the conditions itself (`CheckOpen` in Rust), fully
   authoritative. The leader's game doesn't say which event opened.
2. **Bosses wait for 7f:** until a boss is ported, the story stops at its fight.
3. **The server's story from the start:** a character's story is the server's copy from its
   first upload; a save from elsewhere can't skip chapters.
4. **Lua may read the story** (a chapter, a flag), never change it.

### 7a: the scripts (2026-12-08)

- **The export.** evtbl.cpp's 206 script arrays are named in tools/text_tables_extra.txt, so the
  registry (`evtbl_registry.inc`) holds them and `imoq --unpack` writes them to
  `TEXT/evtbl.json` as lists of shorts. The banks' rows now name their scripts (`"tbl":
  "eventTblM102"`), not `"?"`. A base unpacked before this has no bodies: the server needs a
  re-unpack with a current `imoq`.
- **The layouts.** tools/gen_event_layout.py reads evmng.cpp the way tools/runner/evdecode.py
  does and writes `imoq_data/src/event_layout.rs`: for each `CheckOpen` condition (40),
  `SetCurrentOpen` context (10) and `Execute` opcode (168), the struct its arguments are read as,
  with field names and counts. Tags reading nothing have an empty layout. A tag missing from the
  tables is an error: the game has no default case for one, so it would misread the rest.
- **The parser.** `imoq_data::events` loads `TEXT/evtbl.json` from the base and mods (the last
  folder holding it, as other units) and parses each of the ten banks (`eventTbl`'s order: the
  volumes' M and S banks, then `eventTblM`'s halves) into `Script { header, steps: [Step {
  contexts, conditions, actions }] }`. Each `Command` has its tag, its shorts, and `arg(name)` and
  `field(name)` by the struct's field names. A script that doesn't parse is left out and named in
  the problems the loader returns.
- **Checked:** `IMOQ_MMO_BASE=<base> cargo test -p imoq_data events`. All 206 scripts in all ten
  banks parse to their -1, and the -1 is their array's last short (2139 steps). The parodies
  change only messages (`evMsgTblp`), not scripts, so their banks are the same scripts.

### 7b: the story state (2026-12-08)

- **The reader.** `imoq_data::story::Story::from_file` reads a character's story from the save
  the server keeps (the PS2-layout save, ccSaveDataEx, then the save extension: net_saves.cpp's
  `pack_current`). The story is the online branch's borrowed story (net_story.cpp: `kRegions`
  and `capture`): eight regions of the save at fixed file offsets (key items; members,
  addresses and towns; the desktop's unlocks; mail, news, BBS, gates, keywords, event flags,
  statuses, bans and protects; erosion; `clearFlag`), and the extension's keyword bits, event
  step bits past 64, event words past 512, key items, table values (trade counts left out) and
  event statuses. `clearFlag` is past `playTime`, where the file is 0xD8 bytes shorter than the
  port's struct (0x842A in the file). `Story::capture` writes the game's "STB1" bytes, and
  `from_capture` reads them back. The queries 7c needs: `event_word`, `event_bit`,
  `event_status`, `keyword_known`, `volume` (clearFlag + 1: 5 once Vol. 4 is cleared) and
  `completed`.
- **The server keeps it.** `Account.story` (hex STB1) is the story of the character's first save
  here (decision 3). A later save is kept whole as before, but its story isn't taken: the log
  says when it differs ("has a story of its own ... the server keeps its own"). An account kept
  before 7b takes its story from the save it keeps, once. A save whose story doesn't read is
  refused. `Conn.story` holds it while they're on. Until 7c and 7d run the story here, players'
  games still play it, so their saves' stories move on while the server's stays: 7d writes the
  server's into the save it hands back.
- **Party stories:** the leader's story for an instance, and members borrowing it, come with the
  instances in 7c and 7d.
- **Checked:** `IMOQ_STORY_DUMP=DIR` (a test aid) makes the game write each save quick-start
  loads as the server keeps it (`.save`) and its own `capture()` (`.stb1`).
  `IMOQ_STORY_DUMPS=DIR cargo test -p imoq_data the_capture` compares them. The 11 runner saves
  from build/story-saves-full (Vol. 1 G01, G28, G60; Vol. 2 G107, G152, G163; Vol. 3 G204, G256;
  Vol. 4 G301, G317, G360) and two of the user's card's files are byte for byte the same. The
  server test `characters_and_posts_are_kept` checks that a later save doesn't change the
  server's story. The first live upload logged "story
  is now the server's: volume 4, 124 events complete, the last 361". An account from the 6f runs
  logged "story taken from the save it keeps" with the same summary, and its file gained `story`.

### 7c: conditions and state changes (2026-12-08)

- **The interpreter.** `imoq_world::story` ports evmng.cpp's event thread over a `Story`:
  - `execute`: a step's actions. `Level::Flags` is the game's level 1 (`ccEventFlagSet`, the
    online catch-up). `Level::Play` is level 2's story changes, as the leader's game makes them
    when the step plays. They differ for BBS posts (0x68, 0x6a: unread, not read), mail
    (0x6b-0x6d: new, not read), 0x5e (the GetItem menu gives the item) and 0x7c (at level 2 the
    player's gate hack breaks the protect, a world action for 7e). Changes outside the story
    (items other than key items, gold, the bracelet, the crisis, the last town, talk counts,
    friendship) come back as `Effect`s for the server to apply to the character (7d, 7e).
  - `condition` and `check_open`: every `CheckOpen` condition, over the story and a `Facts`:
    what the game knows besides the story (place, load phase, gate words, the leader's
    operation, Action target and answer, event points, markers and Kite's position, the party,
    the zone's cast, enemies, gimmicks, circles and boss, active objects, the open menu, Kite's
    bag, friendship, the volume). `CurrentOpen` is `SetCurrentOpen`/`CheckCurrentOpen`.
  - `event_sub`, `frame_groups` and `frame`: a frame of the event thread (the sub banks, the
    volume's main bank, 350-399, then 400-499 outside parody mode with the game's chapter
    gaps). `would_open` lists what would open without playing it.
  - The server fills `Facts` from its zone in 7d, when players follow the server's instance.
    Until then the interpreter runs only in tests.
- **Event areas** gain `protect` (the key items a broken protect takes) and the two stand-ins
  `FindEventAreaInfo` uses (area 71 once event 217 is complete, area 47 from Vol. 3), with
  `event_area_word` for an area's keyword IDs. `Story` gains the setters the opcodes need, each a
  port of the savext.cpp or sdmng.cpp function it names.
- **Checked, level 1:** `IMOQ_STORY_FLAGSET=DIR` makes the game run its own `ccEventFlagSet` on
  each group of a save, on a fresh copy each time. For four runner saves (Vol. 1 G01, Vol. 2
  G107, Vol. 3 G204, Vol. 4 G301), all 2000 group runs make the same story in Rust (583 changed
  it), and every one that changed the save outside the story reports an effect.
- **Checked, conditions:** `IMOQ_LOG_EVENTS=FILE` makes the game record each step that opens and
  a sample every 30th event frame where none did, with the facts and the story. The Rust
  conditions replay them: where the game opened a step, it's the first to open here (steps the
  game opened earlier in the same pass aside); where it opened none, none opens. The recording
  of the runner's Vol. 1 G1-G29 (4152 opened steps, 1103 quiet samples) replays with no
  differences, and so does Vol. 3 G205-G217 from the G204 save (13104 opened, 617 quiet).
  - One game quirk is left out: the event thread can yield inside a step (a notice, a wait)
    while the main loop starts a new scene. That scene's `ccStartThEvent` clears the
    current-open context, so the rest of the pass checks the group's later steps with none. In
    G14, step 2 (a keyword notice) opened in The World this way, right after step 1's notice
    took the player there from the desktop. The server keeps a step to its context, so step 2
    opens on the next desktop pass instead. The replay accepts such a step by name: a later step
    of a group that opened in the same pass, after the place changed, with a cleared context.
- **The runner** gains `--game-args`: on the online-based branches a game with no session waits
  at The World's sign-in, so runs pass `"--game-args=--host --port 47950"`.

### 7d: players follow the server (2026-12-08, in progress)

- **7d1, the runner** (`imoq_world::story_runner`): the game's event thread over a story owner's
  story.
  - A pass at each load phase the owner's game reports (0, 2, 4), once per place, then
    `Note::Phase` with the phase after it; every frame once the scene is up (5).
  - A step whose actions are all story changes plays at once. Any other (`waits`: a scene, a
    message, a wait, a spawn, 0x5a's notice, 0x5e's menu) holds the pass inside its group until
    the owner's game has played it (`done`), as the game's thread stays inside `Execute`. Its
    story changes count only then (a player who quits mid-scene sees it again).
  - A load's set-up steps (opened at phases 0-4: Orca placed at Mac Anu's gate, the tutorial
    trap room's magic portal) are taken back when the owner leaves while a step of the same event
    still plays (`abandon`): the next load sets the scene up again, as the game always plays such
    a chain within one load. Found live: a run that quit inside 2.2 left 2.0 done, so the next
    login's scene had no Orca at its marker; the same left a later run's trap room without its
    portal.
  - A pass remembers where it started. A step's scene can take the owner elsewhere while the
    pass waits on it (2.2, Orca's gate scene, ends in the tutorial field); the rest of that pass
    then says nothing of the new place's load, which gets its own passes from phase 0. Found
    live: the old pass's end said phase 5 for the field, so the field's phase-0 pass (3.1, 3.2:
    the four magic portals) never ran and the tutorial stalled.
  - A repeating step (0x4: no flag of its own) goes out once per place, and again only after a
    pass where it didn't open.
  - At a scene change, an event finished (0x1 with -1) becomes complete (`ccStartThEvent`).
    Level 2's 0x58 records the party's members (the cast in slots 1-2, other players aside).
  - Fixed on the way: 0x6a at level 2 sets a post's state to 7 (0x68: 1).
  - Checked on the recordings: 8508 steps' level-2 story changes against the game's, where the
    next record is in the same frame. A step that waits holds the game's thread over real
    frames (the recorder's frame stands still), so only the bits it changed must match there.
    No differences.
- **What a player's game changes outside events** (`examples/story_outside.rs` over the
  recordings): BBS, mail and news reads (the desktop); an event finished becoming complete (the
  runner's); key items, protects and event entries from play in fields (Data Drain, gate hacks,
  event enemies: 7e); and 0x58's members (the runner's).
- **The server** (`story.rs`, `main.rs`): a story owner per player with a story (`Owner`: the
  runner, the facts their game last reported, their actions). In a field or dungeon a party
  follows its leader's (both there); anywhere else each player owns their own. Each frame each
  owner's runner runs and its notes go to the followers as party notes from the server (kMember:
  StoryNote, PhaseNote; the owner's answers passed on). Story changes are kept at once (the
  connection's copy and the account's). Without event scripts in the base the server leaves the
  story to the games, as before.
- **The protocol** (proto.rs, online.cpp): kServer's `kServerStory` (8); `kStoryOn` (49: the server
  runs a player's story from now: once it has their character, a new one's from its first save);
  `kStoryFacts` (46: what the conditions read that only the game sees, in six sections sent as
  they change: the core, event points, markers, the bag, enemies, gimmicks); `kStoryDone` (47);
  `kStoryInput` (48: a BBS post, mail or news item read, taken only for one the story has);
  kOperate and the answers to the server.
- **The client** (net_story.cpp, evmng.cpp, ccSaveData.h): under `kStoryOn` the game follows the
  server everywhere (the online branch's follow path, with towns and the desktop): none of its
  own script groups run (400-499 neither), it plays the server's steps and says each one played
  (with the facts first). `PC_StoryFactsSend` lays the facts out beside the recorder; it runs at any moment (a load's phases, right after a stream), so it reads the object lists (active objects, enemies, gimmicks) only once the scene is up: during a load's phases they are being rebuilt (a crash after the tutorial dungeon's 4.2 stream, at phase 2). The BBS,
  mail and news setters report the player's own changes (not an event's: `Execute` flags its
  story-change opcodes, which never wait).
- **7d3, saves and parties.**
  - Every save the server hands back (kCharKept) carries the server's story
    (`Story::write_into`): the regions written over the save's and the extension rewritten with
    the story's lists, keeping the save's own storage, enemy records and trade counts. A save the
    game uploads later keeps its own bytes; its story is never taken (7b).
  - A member shares its party's leader's story when it's in the leader's chapter (`Story::progress`,
    as `PC_StoryProgress`: volume and first main group not done) as both are in the party
    (`Owner::agreed`). Steps of the chapter the leader has played and it hasn't go into its story as
    done (`Owner::fill`: then, and when it starts following into a field, where the leader may be
    one chapter on). From then on each of the leader's steps sent to it goes into its own story when
    its game says it played it. (Until 2026-12-20 the steps had to be the same too: one BBS post
    read first, and the member borrowed.)
  - Otherwise it borrows: its game puts its own story aside and takes the leader's in
    (docs/online.md: A borrowed story), and says so (kStoryInput's `INPUT_BORROW`). Its story here
    stays as it was, and none of its own steps open (`Runner::quiet`), until its game has its own
    back. The invitation's "catch up for good" isn't offered here: the story is the server's.
  - A member whose game is loading a town no longer follows its leader (`story_owner`): its load
    waited there for the leader's phases, 30 s, as where it stands is told only once it's up.
  - The zone key is a struct (party, area, zone, floor, which dungeon) in place of the game
    place with the dungeon in its story byte.
  - Checked live: after a first run that left during 2.2 (2.0's story changes stand), a second
    login's kept character carries the server's story byte for byte (`IMOQ_STORY_DUMP`'s
    `_kept_` dump); the card's own differs in 8 bytes. Party sharing is checked by tests only so
    far (two players in a party: with 7e's live party runs).
- A client using the runner's key uploaded the save before the run. At the time, the runner
  skipped `PC_WorldEnter`, which sends the character. With the server running the story, G2 to G4
  passed through Orca's scenes, the tutorial field and dungeon, and the return to the desktop.

### 7e: world actions and rewards (2026-12-08, in progress)

- **7e1, gains.** A step a player's game says it played (only one the server sent them) that
  gives Kite items (0x5d, 0x5e to character 0; not key items: those are the story's) credits
  each one in the field the server runs for them (5e1's `credit`, "an event"), so their bag's
  report takes it. Elsewhere (towns, event areas: not run here) their bag isn't the server's to
  judge, and the server logs it. Gold isn't kept by the server yet (logged, as before).
  Keywords, key items and the desktop's unlocks are the story's (7d). A gain in a run field
  with no source is still taken back (5e1).
- **Warps** need nothing more: a step's scene change (0x64 change scene, 0x65 change request)
  is played by each following game, so the party moves together.
- **7e2, event areas on the server** (the user, 2026-12-08: run them, as 7f needs them too).
  Event areas come in three kinds: generated fields (106 of 127: model 0, `WORLD_MAN::SetABC`
  makes the area's keywords' field with its overrides), hand-made maps (20: model 1, `SE*.CCS`
  in event.bin, static models with their own hit meshes) and event dungeons (fixed layouts,
  `EditDungeon`). 7e2a, done: the generated fields.
  - **Owned:** `FieldCode::of_event_area` / `of_zone` (zone -code); `ownable` takes them. The
    games report an event area with the story it follows in the place's story byte (the party
    leader's peer, or their own): the zone key's party is that byte, so each party has its own
    copy, run as a shared field and announced (kServe) with that story.
  - **The tutorial's field** (area 14) lays its circle spots out but puts nothing on them
    (world.cpp); the server leaves them empty.
    Nobody is downed there (`Zone::no_death`, 2026-12-17): enemies' hits leave a player at 1
    HP. A weak created character had gone down mid-lesson (the server refused its hits and the
    lesson's hold from then on, Orca's party stands by with boot status 4, and nothing gated it
    out). The cause was the Goblin hitting back (2026-12-18, below); the floor stays as a safety.
  - **Scene holds** (2026-12-18): the game's thinks keep a held enemy still, struck or not, only
    in a puppet show (enemy.cpp: `mycon->hold && eventMng->puppetShow`, also enemyG.cpp); out
    of one, a held enemy struck hits back. Orca's lesson holds its Goblin (evmng.cpp `ccThEvHold`)
    inside the show for the whole fight, so in the game it never swings (checked offline: struck
    over and over, never act 6). A hold message (type 5) says it is a scene's with p1
    `proto::HOLD_SCENE`, which the client sets while its puppet show plays; the server's enemy
    then stays still where the game's would (`Enemy::stilled`). In the tutorial's field every
    hold counts as the lesson's, for games from before the flag.
  - **Event entries:** the interpreter now reports 0x75 (`EventPos`: event positions, the
    script's times 10), 0xb (`Entry`) and 0xc (`Portal`) at level 2. The owner's event positions
    are kept until the scene changes; an entry stands at the first position with its marker,
    from the player when its floor and block are 9999 or more (`ccEntryEventMng`). A portal
    (`entryCircleObject`'s params) opens as any portal does and holds `param` of kind `code`
    (or the box `code`), once; enemies (types 5, 6) are made at once. Entries made before the
    field opened here (a load's phase-0 steps come before the game says it's in the field) wait
    for the owner to enter it.
  - **Off the target list:** the facts core ends with Kite on the target list or not
    (`PC_StoryPlayersTargetable`: an event holding the scene takes him off). Enemies don't
    choose a player who is off, and portals don't open for one (the tutorial's nearest portal,
    1500 away, waits through Orca's lessons, as in the game).
  - **Checked live** (G2-G4 runner): the tutorial field run by the server with no enemies of
    its own, its four event portals at the script's places round Kite, the nearest opening
    when the lessons gave Kite back and holding its Goblin. Before the fixes: 46 free enemies
    (the spots filled), no portals (made before the field opened), and a portal opening in the
    first scene whose Goblin downed Kite.
  - **7e2c, event dungeons:** `tools/gen_edit_dungeons.py` exports dungeon.cpp's `EditDungeon`
    (90 dungeons: `ROOMDATA` and `GIMMICKDATA`) to `mmo/world/src/edit_dungeons.rs`.
    `Dungeon::of_field` lays out any field's dungeon: a keyword field's as before, an event
    area's from its edit data (`Dungeon::event`), or an event forest's first dungeon from its
    keywords (`FindEditDungeon` has none for field type 4's dungeon 0).
    - **Type:** `event_dungeon_type` is `SetDungeonTypeFromField` for an event area: the
      hacked looks (4-7, 9) unless the story has event flag 314.62. The server reads the flag
      from the story owner's copy when the floor opens (`Field.unhacked`).
    - **Layout:** `MakeRealMap` for each floor's grid (the rooms' cells and doors). Each room's
      model is picked by its doors from the event tables (`*_infoE0/E1/E2/E4`, by type mod 4)
      and its type: 0-5 that model, 12-13 the first, 14 the statue's room, 16-24 and 34 no
      model (the event's own), 25-35 a special room from an event archive
      (`SPECIAL_ROOM_ARCHIVES`, loaded into `WorldTables.event_rooms`). A room 16 cells wide
      for types 16 and up. The way down is the floor's room with door bit 32.
    - **Gimmicks:** `SetAllGim` (now shared with keyword dungeons) runs for each modelled room,
      with the edit checks (`CheckEntryItemBox`, `CheckEntryCircle`): a room with an event
      point or an edit gimmick gets no marker boxes, nor marker circles unless its gimmicks are
      all boxes. The game's box draw isn't known here, so a marker box that passes is kept:
      any box the game shows is one the server has. Then the edit gimmicks: type 0 boxes (at
      250 up) and type 1 circles. The tutorial dungeon has only its edit ones: 4 boxes, the
      trap room's 2 circles and the statue.
    - **Owned:** `ownable` takes an event area's dungeon floor (area 2, zone -code, story byte
      set) when the area's keywords make a code (`FieldCode::of_event_words`: hand-made areas
      too). Its key's party is the story byte, as an event field's: each story has its own copy,
      announced per room with that story (`Key::event`).
    - **Event positions:** at each place change in area 2 an owner's `ev_pos` starts with the
      area's edit gimmicks of type 2 (`SetEventData`, which takes the area's first edit
      dungeon), before any script's 0x75.
    - Tests: `event_dungeons_lay_out` (IMOQ_MMO_BASE: the tutorial dungeon's 2 floors of 5
      rooms with walls, its way down and statue, and every event dungeon's models found; event
      area 67 has no keywords) and `an_event_dungeon_floor_is_its_storys_copy`.
    - **Checked live** (G2-G4 runner, G4 PASS): both tutorial floors run by the server, its
      layout agreeing with the game's room by room; the trap room's script portal (room 3)
      opened with its Goblin, which was drained and killed; floor 1 with its 2 edit circles.
      The runner's game attacks from anywhere (debug build), which a server refuses beyond
      reach: the test hook (testworld.cpp `Attack`) now stands Kite by the enemy when a server
      runs the place (the drained Data Bug never comes to him).
  - **7e2b, hand-made maps:** the event areas whose field is an archive's static models
    (world_man.cpp `eventAreaCCS`, the `EVENTAREA0x` classes). `imoq_world::handmade` lists each
    class's model table (areas 13, 15, 16, 43, 66, 67, 91; 15 and 16 change map in block 1),
    and `WorldTables.map_hits` holds the hit meshes of their archives (`HAND_MADE_ARCHIVES`,
    by model). A `STATICMODEL` never sets its hit matrix, so a mesh stays where the archive has
    it. The archives hold few: a floor or a few walls each (area 16's first part has one), and
    elsewhere the ground is flat (the server's movement keeps a height with no floor under it).
    - **Owned** (`ownable`) with the story byte set, as a generated event field: each story its
      own copy. The field has its walls from the start (`Field.map`), no circles or rings when
      its players' kinds come (its enemies are its events'), doesn't wrap, and its walls follow
      the players into block 1 where the map changes (`Field::map_block`, by the owner's
      story facts: a player's state says a block only in a dungeon).
    - A story's key item gift there (11.24, the bracelet's) is credited in the field like
      any other (`story::gains` takes key items now, one each), not taken back.
    - Area 126 has no static models and the boss stages (areas 1-12, `EVENTAREAB0`/`B8`, whose
      stages move their hit meshes) are left to 7f.
    - Tests: `hand_made_maps_have_walls` (IMOQ_MMO_BASE) and
      `a_hand_made_map_has_only_its_events_enemies`.
    - **The desktop after The World:** the top page and the desktop are one place to the
      story, yet each scene's load runs its phases again (mail 6 opens at the desktop's phase
      0). The facts now count scenes (`ccStartThEvent`, a byte after the target list's), the
      runner's place includes it, and the game forgets the leader's last phase at each new
      scene (net_story.cpp `PC_StoryHold`), so it holds the new load for the server's own.
    - **Checked live** (G2-G11 runner against the server, PASS): G10's mail at the desktop,
      and G11 in event area 15 run by the server as a hand-made map.

### 7f: bosses (2026-12-08)

The story's boss fights on the server (boss.cpp `ccBoss`, each boss's own thread), one boss at
a time: Skeith (boss 0, boss01.cpp, Vol. 1's group 30) first.

- **The stage.** A boss stage (event areas 1-12, `EVENTAREAB0`/`B8`) is owned (`ownable`) with
  the story byte set, each story its own copy, like the event fields: no circles, no rings, and
  its ground flat for now (the stages move their hit meshes: later). `Field.stage` is its event
  area; `boss::stage_archive` its archive, whose `DMY_center01` (`imoq_data::world::dummy_pos`)
  is the fight's centre.
- **The boss.** The event's `AddEntry` type 7 (`Effect::Entry { ty: 7 }`) brings it in
  (`Field::spawn_boss`, `Zone::spawn_boss`) where the player stands, 500 units back, as the
  thread's constructor puts it. A boss not ported yet stays their game's (logged).
  `imoq_world::boss` ports the base: pattern tables (`ExecPatternIndex`, `ChangeNextPattern`,
  Skeith's `SetPatMode` dropping its first index as the game does), stop times, targets
  (`SelectTarget` 0-3), moving, `ChangeAction`'s forbid levels, HP with the cheat floor (a tenth
  of each hit, never below half) and the protection gauge (300 ticks broken, back at half then
  3/4; Skeith's count holding while it locks the players or hides). Skeith's think and attacks
  are boss01.cpp's, its timings the animations' (DATA.BIN/boss/X11.CCS, XEFFECT's wave:
  `KindAnims::load_boss`), and the waits on effects the game draws (its magic's three effects,
  its death, the drain scene) the measured ticks in `boss::ticks`.
- **What it does** (`zone_boss.rs`): its boss skills (`BossSkillTbl`, now in `Tables.boss_skills`)
  land as `_ccBossSkillDamage` (a place and a range, all, or one player); its spells go through
  the zone's (`ccItemSkillRequest`: the boss is enemy id 9999, its wire number, which ordinary
  enemies skip); it holds players (affect 5/6) and drains one (kBossDrain, then affect 13).
- **The players' copies.** Each game runs its own copy (its event spawns it), now a puppet: its
  actions come from the server (kBossAct 6002: boss.cpp `ChangeAction` takes no other while a
  server's boss is followed, `PC_BossFollows`; `ChangeNextPattern` and `ExecPattern` do
  nothing), its place and facing (kBossPos 6001, kBossFace 6005) and HP (kBossState 6000) every
  10 frames, its drain's scene on Kite (kBossDrain 6003: boss01.cpp opens it only when told),
  its spells shown (kBossSkill 6004). Kite's hits on it go to the server, which works them out
  (`Zone::player_hit_boss`) and shows the number; Kite's Data Drain (affect 13) is taken while
  its protection is broken (`Zone::drain_boss`: Skeith's Epitaph).
- **The story.** The fight's "target gone" (type 7) reads the server's boss for its owner
  (`facts.boss` from the field's boss), not their game's.
- `IMOQ_LOG_BOSS=1`: the game logs each change of a boss's action, step or pattern with the ticks
  since it came (boss.cpp), for `boss::ticks`; the server logs the actions it sends.
- `IMOQ_MMO_TEST_MERCY=1` (the server's environment, for runner runs with a debug build): the
  debug build's party takes no damage and its hits kill (`DebugAffectAmount`), which the server
  didn't know: it knocked Kite out by its own count, the game couldn't follow (the knock-out hit
  zeroed too) and Kite stood at the last HP he was sent, his every hit refused ("down"). With
  it the server does the same: no damage to players, their landed hits 9999 (a boss's cheat
  floor still takes a tenth), and a boss's protection breaks at once and stays broken
  (`DebugHoldProtectBreak`: without it the game drained again and again, the server refusing
  each).
- The boss's event step comes on the floor the warp leaves from: the server holds it
  (`held_boss`, kept through the change of place) until the player is on a boss stage, then
  brings the boss in where they stand there (before, it came in on the dungeon floor, and the
  game's copy followed it out of the stage's bounds). A drain the server takes credits the
  boss's item (`ccGetBossParam` item[0], Virus Core F for Skeith).
- **Event areas' generated fields** (found on the way to Skeith: field 27's portals were the
  game's, not the server's). Where `game->field` is set (an event area, `Story::numbered`, the
  place's zone below 0) the game's generator does four things a keyword field doesn't: it keeps
  the centre's 3 x 3 chips clear and flat (makefield), puts the dungeon's entrance at least 8000
  from that centre (within 8000 in the tutorial's, 14), starts the player at the centre (after
  the same draws), and makes every magic circle a portal (none a free group). The start scan
  also passes over spots within 7000 of the entrance when the area's protect takes key items
  (`IsProtectArea`). `layout.rs` does all five now; field 27 matches the game's
  IMOQ_TEST_FIELDDUMP stage by stage (the dump is now written for event areas' fields too:
  world_man.cpp; `the_layout_matches_the_games_dump` matches stages by name, as those have no
  "seeded" or "init" marks). Test: `an_event_areas_field_is_laid_out_as_the_games`.
- The server logs where it put a field's portals, and why a portal a player stands at stays
  shut (its enemies alive, its box not opened, or when it opens again), every 20 seconds.
- Tests: `skeith_fights_is_drained_and_goes` (IMOQ_MMO_BASE: its patterns, a hit landing, the
  cheat floor until the drain, the Epitaph, its death and going) and
  `a_boss_stage_runs_the_storys_boss`.
- **Innis** (boss 1, boss02.cpp `ccBoss02`, Vol. 2's group 107; 2026-12-09), `boss_innis.rs`.
  It runs none of the base's pattern tables: its own list of moves (`Pattern`, three parts ended
  by a 29 and chosen by its gauge: to a fifth, to 7/10, beyond; then `EPITAPH_Pattern`), each a
  `MoveFlg` that `SwitchActionPattern` runs until `ResetData`. Ported: its chases, strafes, back
  steps, circling, zigzag and retreat; its escape (spin, fade, back 1100 from the stage's middle);
  its spin attack (`AllAttack`, boss skill 4); its magic square (an element, then the missile at
  the target: boss skill 5, 6 or 7, landing when the effect's own steps say, `missile_ticks`); its
  three summoned monsters (`ccBoss02Slave`: from 500 above it, flying at the target's place,
  bursting within 70: boss skill 8; their shards' fall `ticks::MIRROR`); its spells (156-174, its
  list's next entry the kind); its Data Drain on the target (stream 42); the hits that send it
  back (100 HP since its last move, `DmgCheckCount`); Epitaph and death. The camera its moves are
  relative to is the target's view of it (the server has no camera). Its ground is flat and its
  stage has no walls: a player chasing it at its own speed keeps a retreat going.
  - The copies are told what it decided (kBossHint 6007, `boss::hint`): its target, whether it is
    a target (its moves hide it), the magic square's element, the next monster, its skill attack
    and escape starting; boss02.cpp's copy (`PC_Boss02Hint`) shows those moves itself, makes no
    other decision, and plays its summoning but not its drain (kBossDrain's `p0` now the stream:
    0 Skeith's 20).
  - Not measured yet (`IMOQ_LOG_BOSS`): the summoning scene (streams 39-41) and its drain scene
    (42), taken as Skeith's drain scene, 300.
  - Tests: `innis_fights_is_drained_and_goes`, `innis_missiles_land_when_the_effects_do`.
- **Magus** (boss 2, boss03.cpp `ccBoss03`, Vol. 2's group 115, its last; 2026-12-09), `boss_magus.rs`.
  Until its Epitaph it runs no pattern table: its neutral think chooses between dropping its
  twelve leaves (one each 60 ticks as it circles the stage's middle; its wave after the first and
  seventh, a spell after the sixth), regrowing them, its laser (once its gauge is a quarter full,
  with no leaf down: up to 1500, boss skill 9 at the target) and, with its gauge half full, a
  Data Drain on the target after a laser (stream 46). Each leaf (`ccBoss03Leaf`) is a target of
  its own (HP from `ccGetBossParam(11)`); one no player breaks within 450 ticks sets off the
  blast: Magus rises to 5000, boss skill 10 lands on the target at 300/7 a leaf (as the game
  counts: its first leaf twelve times or none), the leaves burst one each 5 ticks (their burst's
  draw, `burst_ticks`), and it comes down. All twelve gone, it regrows them. After its drain it
  runs `boss03EpitaphActTbl` through its own `ExecPatternIndex` (item skill 250, its wave,
  spells). Its needle (act 31) is dead code in the game (`m_dmgCount` never counted down).
  - The leaves' places hang from bones of its animation, which the server doesn't pose: it puts
    a leaf where Magus stands, moved 137.6 along its facing as the game's lands, and a hit on one
    is checked with 400 more reach (`LEAF_SLACK`).
  - Wire: the leaves are enemy numbers 10000-10011 (`boss::WIRE_ID + 1 + n`; the zone's numbers
    skip them). Kite's hit on one goes there as a kAffect (`affect_leaf`, `player_hit_leaf`);
    the server's number comes back on that id. kBossLeaf 6008 tells the copies a leaf's order
    (drop 24, count again 25, burst 26, gone 27, wither 28) or that it broke (14).
    boss03.cpp's copy drops no leaf itself (`EntryLeaf` gives none), bursts none, casts no spell
    and plays no drain; `PC_Boss03Leaf` takes the orders.
  - The copy is told whether Magus is a target (`hint::SHOWN`, `PC_Boss03Hint`): its own step
    that shows it again after the blast can be cut short by the server's next action, and Kite
    could then only target leaves.
  - boss03.cpp `SetupLeafObjPtr` read the twelve leaves' light objects whether found or not;
    Magus's data has none (`OBJ_ex31ligh`), a PS2 read past its table, and the PC crashed on the
    empty one when leaf bones were found. It now reads only the entries found.
  - Live (2026-12-09): G115 from the G114 save passes against the server (one drain, Epitaph,
    death); an earlier run of the same fight showed 21 blasts, 32 regrowths and 237 leaves
    broken by Kite.
  - Not measured yet: its drain scene (46), taken as Skeith's, 300.
  - Tests: `magus_drops_its_leaves_is_drained_and_goes`, `magus_leaf_bursts_end_when_their_draw_does`.
- **Fidchell** (boss 3, boss04.cpp `ccBoss04`, Vol. 3's group 207; 2026-12-09),
  `boss_fidchell.rs`. Pattern tables as Skeith's (normal; super once its gauge is half full;
  Epitaph after its drain) through its own `ExecPatternIndex`. Its prediction (act 3): it says
  which of four it foresees (its text, `ANM_ex41txt*`'s 211 frames), then casts one spell on
  each player (0xAB, 0xAA, 0xAD, 0xA9); a later entry (act 5) brings it down: meteors (boss
  skill 14), an ice break on the target (2), a thunderstorm (17) or a ground quake (16). A
  prediction said comes before any table it changes to. Also its skill attack (act 24: 0x9D,
  0x9E or 0xA0), its magic (act 25: 0xE3, 0xDB, 0xCB, 0x103), its back dash (side to side of the
  target's view, as Innis's camera), its chase, its escape (which keeps the way it was going:
  the way away it works out is never used, as in the game), its wave, its drain on the target
  (stream 68) and its Epitaph (5000 HP).
  - What it chose goes to the copies before the action that shows it (`hint::PREDICT` 7,
    `hint::SKILL` 4) and whether it is a target (`hint::SHOWN`); boss04.cpp's copy
    (`PC_Boss04Hint`) picks none itself, casts nothing and plays no drain.
  - Not measured yet: the predictions' lengths (their effects' lives: random intervals and
    flights, `ticks::PREDICT`), its skill attack's start effect (`ticks::SKILL_START`, at least
    30) and its drain scene (68, taken as Skeith's 300). The client's `IMOQ_LOG_BOSS` step log
    of an offline fight gives them.
  - Live (2026-12-09): G207 from the G206 save passes against the server (its chase, wave and
    dash, one drain, Epitaph, death); the debug build's fight ends before its predictions.
  - Test: `fidchell_predicts_is_drained_and_goes`.
- **Gorre** (boss 4, boss05.cpp `ccBoss05`, Vol. 3's group 218; 2026-12-09), `boss_gorre.rs`.
  The boss itself is unseen and never a target; its two brothers (`ccBoss05Brother`, tables 40
  and 41) circle it, 300 out, a degree a tick, and are what the players hit. A hit on one goes
  through the damage rule against that brother's own table (its defences) and lands on the
  boss's HP and gauge (`SendMessage` 0: a tenth until its Epitaph, not below half; the super
  table once the gauge is half full). Each change of its action orders both brothers
  (`ccBoss05::ChangeAction`), and some actions are theirs to end: the wave (out to 500, half a
  turn about it, boss skill 18 from each at frame 55, back in), the tornado (they fade, it
  moves onto the target, they spin about it 211 ticks, a spell at 120: 0xC8, 0xD4, 0xE8, 0x108)
  and the death (their death effects, `ticks::DEAD` each, then it goes). Its own: the curse
  (act 3, on the player with the lowest magic defence: boss skill 19 under a flash), the talk
  (act 5: a scene for the player with the most HP, stream 71, then boss skill 20 on them), its
  drain on a player (stream 72), its skill attack (0x9D-0xA0), its magic, chase (the lowest
  physical defence), escape, wander, dash. `SelectTarget`'s types 4 to 11 (the players'
  attacks and defences) are now the server's too.
  - Wire: the brothers are parts 0 and 1 (`boss::WIRE_ID + 1 + n`, as Magus's leaves:
    `player_hit_part`, field.rs `affect_part`); a Data Drain on a brother, and its end, are the
    boss's. The talk's scene goes as kBossDrain (stream 71) with no drain after.
  - boss05.cpp's copy picks no spell (`PC_Boss05Hint` 4), casts nothing, plays no scene nor
    drain, and its brothers take orders only from the server's actions. Its brothers show the
    server's HP and gauge (`PC_Boss05Sync`) and are targets as `hint::SHOWN` says. A brother's
    own hit on a copy doesn't land (the server's does).
  - Not simulated: the brothers' animation-driven poses (the server checks reach to its
    circle's places with the usual slack); the brothers' wave and stand animations only time
    the wave.
  - Not measured yet: its talk scene (71) and drain scene (72), both taken as Skeith's 300;
    the curse's flash (`ticks::PHOTON_FLASH`, 120).
  - Test: `gorre_fights_through_its_brothers_is_drained_and_goes`.
- **Macha** (boss 5, boss06.cpp `ccBoss06`, Vol. 4's group 307; 2026-12-09), `boss_macha.rs`.
  Pattern tables through its own `ExecPatternIndex`: normal; expert once its gauge is half full
  (`SetPatternMode(2)`: its super table is empty); Epitaph after its drain (6000 HP, cut to a
  tenth when the drain ends, as the base's affect 21). Its light ball (act 3): a ball charged
  550 over it (from frame 20 until `ANM_ex61efc0` ends) falls toward the target, 100 a tick and
  2.5 faster each, at the angle down to them, and lands as boss skill 21 at their place. Also
  its charm (act 5: 0x9F on every player at frame 95), its wave (boss skill 22, with the boss's SP
  drain at 100: each player hit loses half the hit's damage in SP, at most what they have, as
  common.cpp's damage does; the server sends it as affect 4 on the boss's number and their game
  takes it and reports the loss. Live, the game receives it (`IMOQ_LOG_BOSS` logs it on both
  sides), but the runner's debug build zeroes SP damage on the party, as it does HP damage
  (`DebugAffectAmount`), so a runner run shows no loss), its skill attack (0xA1 on the
  player with the highest attack), its magic (0xE4, 0xDC, 0xCC, 0x104), its drain on a player
  (stream 98), its chase (the highest attack), escape and dash. A hit lands whether it locks
  the players or not (`ccBoss06::Affect` has no check) and it flinches only standing.
  - What it chose goes to the copies first (`hint::SKILL` for its magic) and whether it is a
    target (`hint::SHOWN`); boss06.cpp's copy (`PC_Boss06Hint`) picks no spell, casts nothing
    and plays no drain.
  - Not measured yet: its drain scene (98, taken as Skeith's 300) and its skill attack's start
    effect (`ticks::SKILL_START`).
  - Test: `macha_charms_is_drained_and_goes`.
- **Tarvos** (boss 6, boss07.cpp `ccBoss07`, Vol. 4's group 310; 2026-12-09), `boss_tarvos.rs`.
  Pattern tables through its own `ExecPatternIndex`: normal; super once its gauge is half full;
  Epitaph after its drain. It fights in one of two defences (`SetDefMode`): boss table 42 (its
  gauge hardly moves for physical hits) or 43 (the same for magic). Its hits are judged by, and
  its own attacks made with, that table (`Boss::table_code`). Its transfer (act 21) changes
  defence: it sinks, everyone's game plays scene 102 itself (its animation waits meanwhile), and
  it comes up within 2000 of the stage's middle.
  - Its moves: the spike rain (act 3), 32 spikes on the target, one every 60/32 ticks, falling
    at 50 a tick from about 500 over them; each is boss skill 24 as it reaches them, and the
    target is held while it lasts. The sacrifice (act 5): scene 103 for the player with the
    most HP (kBossDrain with no drain), then a 9999 hit on them (`Deed::Strike`). The phantom
    (act 6): boss skill 25 about it when its effect ends. Also its wave (23, and in the
    Epitaph), its skill attack (0x9D, 0x9E or 0xA0, told first by `hint::SKILL`), its magic
    (0x11C), its drain on the player with the least HP (stream 104), its chase and escape.
  - Its Data Drain takes nothing at once (its `Affect` 13 is empty). In the game the drain's
    scene stops the world, so the server's Tarvos waits as it is until the drain ends. Then
    (`Affect` 21, unless it locks the players) comes its Epitaph: 7000 HP, its own table 6,
    `hint::DEFENCE` 2.
  - Holds don't take (its `Main` clears them each tick); hits while it locks the players do
    nothing.
  - The copies get its target (`hint::TARGET`: their spike rain falls on that player), whether
    it is a target (`hint::SHOWN`) and its defence (`hint::DEFENCE`, 8). boss07.cpp's copy
    (`PC_Boss07Hint`) picks no target, spell or defence, casts nothing and opens no sacrifice
    or drain scene.
  - Not simulated: the spikes' paths take a player's middle at 85 (their characters' heights
    differ a little).
  - Not measured yet: its drain (104), sacrifice (103) and transfer (102) scenes, each taken as
    300; its phantom (`ticks::PHANTOM`, 300).
  - Test: `tarvos_transfers_is_drained_and_goes`. Live G310 passes (2026-12-09), and again
    with `IMOQ_MMO_TEST_DRAIN_AFTER=7200`, where its transfers (both defences), spike rain,
    phantom, magic and skill attack play before the drain. The sacrifice comes only in its super
    table, which that run didn't reach; the unit test covers it.
  - `Boss::rng_pick` (all the ported bosses): a second pick in one tick used to get 0, so a
    random target followed by a spell always gave the first spell (Tarvos's, Fidchell's,
    Gorre's skill attacks). Later picks in a tick are now made from the tick's draw.
- **Corbenik** (boss 7, boss08.cpp `ccBoss08` then boss08_b.cpp `ccBoss08_b`, Vol. 4's group
  313, event 15; 2026-12-09), `boss_corbenik.rs`. One thread runs two stages, neither with a
  protection gauge (no Data Drain on it). Its last stage, boss08_c.cpp, comes in event 19
  (below).
  - The first stage (table 7, 10000 HP taken straight): its seeds (table 44, 250 HP; the
    boss's parts `BOSS + 1 + n`, hit as Magus's leaves are) fly from 500 over it at 60 a tick
    (rising about 72 degrees, less up to 18, any way round), gain 4 a tick downward, bounce to a
    stop, count 150 ticks down (held while it pauses them: its magic, its death) and burst
    (`Deed::DamageAs`: boss skill 31 with table 44's abilities, 15 ticks after a flash), setting
    off the seeds within the burst's reach. Each launch goes to the copies with its angles
    (`Leaf { n, what }`: `seed_order::LAUNCH` and the angles in thousandths), as do bursts and
    breaks. Also its magic (252), its waves (three jumps of 1000 on a Bezier curve, 25 ticks
    each, boss skill 27 where each lands) and escape. At 0 HP its seeds break, it dies (250
    ticks), its scene plays (stream 106, everyone's game plays it) and the second stage comes,
    500 back from the first player (`hint::STAGE` 1).
  - The second stage (table 8, 25000 HP): its wave (28), body press (its pieces cross the
    target from 1000 at 133 a tick, one every 8 ticks for 90: boss skill 29 each), star dust
    (30, on the player with the least HP), magic (0xF4), 0x9D on everyone, escape and root
    drain (boss skill 57 on the nearest player, eleven times, drawing HP and SP; its HP comes
    back while it locks the players). Super table at half its HP. At a fifth its barrier (table
    48's defences, `hint::BARRIER`); its life is the HP left: below 4000 it cracks (stream 94,
    everyone's game plays it) and 3630 ticks later it dies anyway; at 0 it dies and goes. Its HP
    is the game's signed short: a hit past 0 leaves it below and later ones wrap it round, as in
    the game (so 9999 hits from just over a fifth still find the barrier).
  - The copies: boss08.cpp's picks no target, launches seeds only as the server does
    (`PC_Boss08Leaf`), bursts and sets off none itself and casts nothing; dying, it takes no
    server action until its own scene has played and it has gone on to its second stage.
    `ccThBoss08` clears the thread's boss between the stages: the second's constructor runs
    its own first action, which a new boss at the old one's address would have had refused as
    a copy's. boss08_b.cpp's copy picks no target and casts nothing; its barrier and crack scene
    are its own. Its moves hide it as a target and show it again at their end, which a move the
    server cuts short never reaches: `hint::SHOWN` reaches it too (`PC_Boss08BHint`).
  - A Data Drain (only with its gauge forced open: the debug build's test runs; it has none, so
    `IMOQ_MMO_TEST_MERCY` breaks nothing on it) does nothing to the first stage; the second goes
    to act 11 with a tenth of its HP, as the game's `Affect` 13 does.
  - The last stage (boss08_c.cpp `ccBoss08_c`, table 9, 27000 HP, no gauge; event 19, whose
    thread starts there once event status 55 is 1: `Field::spawn_boss_at(.., last)`;
    `boss_corbenik_c.rs`). A boss already gone gives way to it (the second stage's stays in the
    zone, gone, until then: the story's "boss gone" must wait for the new one).
    - Its moves: wave (boss skill 59 at its frame 85), laser (it goes 1000 beyond the target,
      its eyes ring them, its beams bounce: boss skill 58 where they stood once done), tera laser
      (1500 from the target toward the middle, it rises, the beam falls over the middle: boss
      skill 56 where they stood, 242 ticks into `ccBossEffTeraLaser`; done at 379; its Seekers go),
      Data Drain on its target (their scene, stream 107, then `Affect` 13: every condition, HP and
      SP to half at most; the server halves its HP too), wander round the middle, and its Seekers.
      Half its HP: its scene (stream 88, everyone's) and second table. Its death takes about 240
      ticks.
    - Its Seekers (`ccBoss08KillerEye`, tables 45 Hell, 46 Varias, 47 Repth: parts `BOSS + 1 +
      n`, hit as Magus's leaves are, against their own tables and HP): summoned when none is out
      (act 20), each on the party's `n`th player; they fade in at its eye (77 ahead, 500 up),
      are flung out, bounce, rise to 200 and wait 30, circle their player (240, 480, 960 ticks)
      and dive on them (boss skill 60 with their table, holding them meanwhile). On the boss's
      order (act 21) one casts: Hell a spell from its list on its player, Repth 0x9A on the
      boss, Varias a condition (157, 160, 161). They wait while the boss holds them (its laser,
      tera laser, drain), and hide while it does.
    - To the copies: each Seeker's order as `Leaf { n, what }` (`killer_order`: out of the eye,
      an action, gone; its player's number in the top bits), its place every other tick
      (`Deed::PartPos`: `kBossPart`, 6009, on `kBossId + 1 + n`), its cast as `kBossSkill` with
      p2 = n + 1. boss08_c.cpp's copy picks no target, summons none, plays no scene and drains
      no one itself (`PC_Boss08CLeaf`, `PC_Boss08CPart`, `PC_Boss08CHint`); its Seekers make no
      decisions of their own.
    - Not measured yet: its drain's scene (`ticks::CORBENIK_DRAIN_SCENE`, 300), a Seeker's fade
      (60), its bouncing beams (90).
    - Test: `corbenik_last_stage_seekers_lasers_and_goes`.
  - Live G313 (2026-12-09): PASS in 311 s: the first stage dies to hits, its scene, the second
    stage (`hint::STAGE`), its barrier (act 23, `hint::BARRIER`), the crack (24), death, gone;
    313.17-18 play. With the last stage on the server too: PASS in 320 s (its Seekers came out,
    one dove, its half's scene played, it died to the runner's hits; the story went on to the
    ending). Its drain, lasers and Kite's hits on its Seekers were not seen live (the debug
    build's hits end it in seconds).
  - Not measured yet: its first stage's death scene (106) and the crack's (94), taken as 300;
    its change to the barrier (`ticks::TRANSFORM`, 60), star dust (470), root drain effect
    (120), a seed's flash (30).
  - Test: `corbenik_seeds_then_barrier_and_goes`.
- **Kyvia** (bosses 12-15, kyvia01.cpp-kyvia04.cpp with kyviaCore.cpp and kyviaGomora.cpp:
  Vol. 1's group 108, Vol. 2's 211, Vol. 3's 308, Vol. 4's 312, each on the floating disc,
  event fields 9-12; `boss_kyvia.rs`). The whole fight runs on the server: body, core, minions
  and disc (decided 2026-12-09), in the order Kyvia 1, 3, 2, 4 (codes 12, 14, 13, 15).
  - **Kyvia 1** (boss 12, G108.21; 2026-12-10). Its body stays at the stage's `DMY_marker01` and
    is never a target. The disc (areabk0.cpp `EVENTAREAB8`) runs from its dummy's track in the
    field's animation (`imoq_data::world::anim_track`: field 9 `ANM_se2_4_1_c`/`OBJ_dummy2_4`,
    431 frames, plus the marker), started with the boss. 50 ticks after it stops the core comes
    (the boss's part 0). It floats round the disc on random splines, shielded by table 0x20
    (attribute 0: physical attacks do nothing) or 0x21 (magic).
    - Its minions (parts 1-5, tables 0x10-0x13 by attribute, from the level's lists, ported
      verbatim): after 60 ticks one every 31, up to five. 0 heals the core (Para Repth 0x127 by
      its ripple, 200 at Kyvia 1, landing once the spell is over), 1 a curse (156-162), 2 a
      lowering (163-174), 3 a charge at a player, holding them (boss skill 0x23 with its table).
      Every one broken: 1800 ticks off the core's wait, the lists move on.
    - After 3000 ticks, or 800 damage on the core, the core breaks its minions, escapes (fades,
      faster) and comes back with its other shield, and the body attacks in turn: its hand (0x21
      on everyone at its `ANM_ex0batc0` frame 48), its light (0x20 on everyone), Megid Flame
      (everyone's scene, stream 48, then 0x22 on everyone twice). All three use the core's
      table. Damage brings its flinch first. The core's HP gone: it breaks its minions and dies,
      and so does Kyvia (one disc stop at Kyvia 1). No gauge on any of them (maxPP -1).
    - To the copies: part orders as `Leaf { n, what }` (`part_order`: ENTER with a minion's list,
      ACT, ESCAPE with the body's call, SWAP with the shield), places every other tick
      (`PartPos`), the minions' casts as `kBossSkill` with p2 = n + 1 and a cast on the core as
      p1 = -2 (`Event::BossPartSkill`). The client's copy (`PC_KyviaLeaf`, `PC_KyviaPart`,
      `PC_KyviaPartBlocks` in boss.cpp's `ChangeAction`) brings out no core or minion itself,
      casts and charges only on order, returns from an escape only on SWAP, and opens no Megid
      Flame scene. Its parts' own paths are overridden by the server's places.
    - Estimates, not measured: the boss camera's easing (21 ticks), Megid Flame's two meteor
      hits (42 and 82 ticks into its count). The disc starts with the boss, not with the field,
      so the core comes no sooner than the players see it.
    - Test: `kyvia1_core_minions_attacks_and_goes`.
    - Live G108 (2026-12-10): PASS in 302 s. The core came 8 s in (the disc's stop plus 50
      ticks), its minions came out, the runner's hits broke the core, Kyvia flinched, died and
      went, and 108.22 on played. The debug build's hits end it in seconds: its body's attacks,
      escapes and minions' casts were not seen live (the unit test covers them). A hit that
      kills the core can also start its escape the same tick (the game's `CheckCountAtkTime`
      doesn't look at its death either).
  - **Kyvia 3** (boss 14, G308.6, kyvia03.cpp; 2026-12-10). Field 11's disc
    (`ANM_se4_4_1_c`/`OBJ_dummy4_4`) stops three times (frames 400, 1270, 2340); a core comes at
    each (the core's lists move on by its deaths, 1500 more HP on both its tables each time, its
    damage wait 30%, 20%, 18% of its HP). Each core's death sends the disc on, holding the players
    for its 60 ticks; the third's ends Kyvia.
    - Its attacks by disc stop (`AtkPatMode`): first stop hand, hand, thunderbolt 1; second hand,
      thunderbolt 1, thunderbolt 2; last thunderbolt 1, light, Megid Flame (scene 0x6C, after it
      holds the players 30 ticks into the core's escape), then its magic ball when the core is
      below 70% of its HP. Hand 0x4C, light 0x25, meteors 0x26 (all with the core's table).
    - Thunderbolt (act 6): after its run-up (80 ticks, once the camera is out), strikes on
      everyone (`thunder`: strength 1 0x2F at 5, 20, 40, 55 and 0x30 at 80, 90; strength 2 0x2F
      at 25, 50 and 0x30 at 75, 80, 90, 120). Its strength goes to the copies first
      (`hint::THUNDER`, 11: `PC_Kyvia03Hint`).
    - Magic ball (act 20, `ccBossEffMagicalBall` timed from bosseff.cpp): it grows 27 ticks; for
      119 its sparks 3 and 6 each hit everyone (0x48) at the end of each lap (their starts are
      random); 30 ticks into its last part 0x49 on everyone; it ends 81 ticks into it.
    - Its smoke (`CheckDmgSmokeEff`) counts only at the last stop, a fifth of the core's HP each.
    - Estimates: the camera's easing by range (`wait::cam_ease`: a quarter a tick from 1050 to
      within 8), strength 2's camera needing none.
    - Test: `kyvia3_three_cores_thunder_ball_and_goes`. (Its healers restore 600 a cast: slow
      hits never break a core.)
    - The copy's core dies as the server says, but its death (act 14) plays out there: the
      server's next orders for it wait until it has, and a new entry while it still fades ends
      it at once (`PC_KyviaFollows`). Before, the copy's first core stayed fading in place and its
      disc never left the first stop, with Kite on it: the server, its disc gone on, refused every
      hit on the second core as out of reach (`IMOQ_LOG_BOSS` logs such a refusal with both
      places; `IMOQ_LOG_KYVIA` on the client logs its core, Kite and disc every 300 ticks).
    - Live: the runner's G308 passes against the server (2026-12-10): three cores at the three
      stops, each killed, Kyvia gone.
  - **Kyvia 2** (boss 13, G211.11, kyvia02.cpp; 2026-12-10). Field 10's disc (`ANM_se3_3_1_c`/
    `OBJ_dummy3_3`) stops twice (frames 420, 800): two cores (3000 more HP on both tables after
    the first, damage wait 25% then 20%). Its attacks: hand (0x24), then at the first stop
    thunderbolt 0 and 1, at the last light (0x25), Megid Flame (scene 0x49, meteors 0x26) and
    thunderbolt 2. Its bolts are 0x2D and 0x2E (Kyvia 3's timings). Its smoke: a fifth of the
    first core's HP, a seventh of each core it brings; only at the last stop.
    - Test: `kyvia2_two_cores_thunder_and_goes`.
    - Live: the runner's G211 passes against the server (2026-12-10): two cores, Kyvia gone.
  - **Kyvia 4** (boss 15, G312.10, kyvia04.cpp; 2026-12-10; `boss_kyvia4.rs`). Field 12, no
    disc: its body at the stage's origin. Its core comes at four points (`CoreAppearPos`) in turn,
    30 ticks after a player stands within 250 of the next (the game asks its leader; the server
    any player, and tells the copies: `hint::KYVIA_POINT`, 12, their `CorePointFlg`); each
    core's death opens the way on (the gates are the players' games'). Its attacks by point: hand
    (0x2C), thunderbolt 0 twice; hand, thunderbolt 1, magic ball; magic ball, thunderbolt 2,
    Hell's Gate. Its cameras' ranges are past its leader's distance from it (the server takes its
    first player standing).
    - The fourth point: its scene (280 ticks), then its last form (`KyviaExStart`): the core
      (table 0xF, 4000 HP) unseen at its body (0, -700, 900), its minions out of `GomoraKpos`
      (their lists the fourth set), its attacks at once at the core's call: thunderbolt 0, its
      spells (five of 0x9C-0xA2 on random players while its animation lasts), and once risen
      again its magic ball first, then light (0x34), Hell's Gate and BIG Megid Flame (everyone's
      scene 0x6F, then 0x37 on everyone). Its last form's attacks end with the core back at once
      (`EndFadeEX`).
    - Its rebirth (action 24, the core's fourth death): its animation at half speed, then
      everyone's scene 0x55, and the core again with 9999 HP (the game changes table 0xF). Its
      next death: action 14, its core's HP refilled 20 a tick to 9999 (500 ticks), then it goes.
    - Hell's Gate (`HellSpecialExpress`): a random player loses 80% of their HP, everyone else
      40% (at least 400 each), when its souls arrive (estimate 325 ticks).
    - The copy: its core's entries are its own body's `EntrySlave` (`PC_Kyvia04Enter`), which
      also starts its last form (the server's core can come before the copy's scene ends); its
      own point checks, entries, last form's start and scenes are left to the server.
    - Estimates: Hell's Gate's blow, BIG Megid Flame's scene (300).
    - The game reads past `CoreAppearPos[4]` for its last form's entries (the core's
      `DiscPos`, which its last form never uses).
    - Test: `kyvia4_points_last_form_rebirth_and_goes` (its core hit every 25 ticks: its third
      point's healers out-heal slower hits).
    - Live: the runner's G312 passes against the server (2026-12-10): its four points reached in
      turn (Kite stood on each lit point), a core at each, its last form 5 s after the fourth,
      risen again, gone 11 s later. Its attacks there only unit-tested (the runner's hits kill
      each core in seconds).

### 7g: the volume's end (2026-12-08, done 2026-12-09)

- **The whole story plays on the server** (2026-12-09): the runner's G30 through G317 pass
  against it, live, Vol. 1's last chapter to Vol. 4's ending, every boss (those not ported yet
  run by the player's game), with no item taken back. The server counts each volume's clear
  (`clears`; its volume: `ccGetVolumeFromSave`).
- **Staying or going on** (2026-12-23). After the credits, and when a cleared save is loaded, each
  player's game asks whether to go on (`evmng.cpp`, `Go_To_Next_Volume`; [super-rom.md](super-rom.md)).
  0x94 counts the clear, and the story stays in that volume until the game says it goes on
  (kStoryInput 4, `Story::go_on`: the next volume's first event complete, no new save field). It says so
  from the next volume's first scene, once the ending's step is reported done. A party that answers
  differently: the leader tells its volume (member note 19), and a member in another one borrows the
  leader's story in the next town.
- **The clear.** Every ending runs 0x94 (`clearFlag++`, not in parody mode) and then 0x93 (the
  staff roll, the move to the next volume). The server's story takes its volume from
  `clearFlag`, and it ran neither: after Vol. 1's ending the game was in Vol. 2 and the server's
  copy in Vol. 1, and the save the server hands back would have undone the clear. Now 0x94 counts
  it (`Story::count_clear`), and 0x93 gives the wallpapers the game does at Vol. 3's and 4's ends
  (57-66, 77-86: the volume ended is the one before the count, as 0x94 always comes first),
  and going on marks the next volume's first event complete as `LoadGame` does (100, 200,
  300: without it Vol. 2's 101, whose header needs 100, never opened on the server). The
  server logs "Vol. N cleared". Test: `a_volumes_end_counts_its_clear`.
- **A crash in the move.** The facts send (`PC_StoryFactsSend`) walked the enemy and gimmick
  lists while 0x93 tore the scene down for the next volume (`ConvGame`, the opening movie): a
  stale object. It waits now from 0x93 until the next volume's first scene starts
  (`s_pc_volume_change`, cleared on a new scene; at 0x93's end only when it asked for no scene
  change: the teardown comes after its `ChangeRequest`, and Vol. 2's end crashed there), and
  passes over objects without a base. The object walks skip the desktop (`PC_ObjectListsUp`:
  area -1 has none, and after a volume's end its lists are still the last field's, never torn
  down: Vol. 3's end crashed on the desktop it went to).
- **Bosses not ported yet** are the players' games' again on the mmo server: a game follows a
  boss (`PC_BossFollows`, the mirror in `PC_NetAffect`) only once the server has said it runs it
  (its state or an action came: `g_server_boss`), else its copy decides and Kite's hits land
  there, as offline. Before, Vol. 2's first boss (boss 1, G107) froze: the copy waited for a
  server that had no boss.
- **Gifts the server can't see the source of** are credited ahead: a story step's items (0x5d,
  0x5e) when the step is sent, since its scene gives them while it plays (before, the bag check
  took Vol. 2's key items back mid-scene and the credit after it came too late), for 15 minutes
  (`STORY_CREDIT_FRAMES`); and a boss the players' games run, its Data Drain item (the boss
  table's item[0]) when the server hands the boss over. A credit not used runs out.
- **An action tried waits for a frame that tries the story** (`Runner::tries`): one taken off
  the queue as a scene's load sat at its last phase (no pass then) was lost, and G115's first
  talk in Pulsating Truth's Core never opened its step.
- A boss the players' games run, met before its stage (the step runs on the floor the warp
  takes them from): its drain item's credit waits for the stage (`game_boss`), as `held_boss`.
- Steps the server sends reach the game a round trip after the change that opens them: the
  runner's `gate` tries refused words again for 10 seconds (G115: BlackRose invited, then the
  words at once, before 115.3 allowed the area).
- **Ryu Books**: the game gives the next of key items 273-280 as its drain count reaches 10,
  20, ... 80, whatever was drained (menu.cpp after `DataDrainMenu`); each drain the server
  credits (an enemy's, its boss's, a game boss's) covers one book.
- **A hit from a freed puppet**: a scene can free an enemy whose puppet still has its number;
  a hit the server sends from it is applied as from nobody (`ccCheckTarget`), as reading the
  freed enemy crashed the game (G213's scene enemies).
- **A motion the copy's model lacks**: the check for one (the server can't see a kind's
  motions when it isn't among the field's reported kinds, as an event portal's) looked the
  motion up with `GetChunkAdrsF(name, 0)`, which halts the game when it is missing; it uses 1
  now (null), and in the second model too when the enemy has one (`ccs2Flag`: animEnemy plays
  the motion in both). G214's portal enemy (EFEX1, second model efex) has no knocked-down
  motion in its second.
- **Event areas' stand-ins** (`FindEventAreaInfo`): area 71 has a second entry once event 217
  is complete (enemy and item lists 119), area 47 one from Vol. 3. A story's event field is
  generated with its story's (`StandIns`, `Field::new_in`); before, G218's Chatting Snaring
  Twins drew the first entry's kinds, none of which the game had, and the field had no enemies.
- **Kite back on the target list with each new scene**: the game reported "off the list" from
  an event's 0x37 until another put him back, but each new scene enters him again; the flag now
  resets in `ccStartThEvent`. Before, G218's scene in field 13 left the server holding the
  player off the list, and field 71's portals (they open for listed players) stayed shut.
- **A step for a place the game has left** (the server sent it as the game went from the
  desktop to The World) is taken flags only and reported (`kStoryDone`, not played): the game
  only plays a step where it was sent for, so the runner waited on it for ever (G107, a race).
- Live: G30 through G106 pass against the server (Skeith, the ending, the move to Vol. 2, Vol.
  2's first six chapters).
- The tutorial's lessons are already each player's (0x96 waits on their own game: 7d).

### 7h: scripting (2026-12-09, done 2026-12-09)

docs/server-scripting.md's API on the mmo server, as the engine server's `port/net/scripts.cpp`
has it, so a server's `server-content/*.lua` runs on either. The players' games are the same:
the script messages (`kNpc`, `kTalk`, `kDialog`, `kDialogAnswer`, `kInventory`, `kGiveItem`,
`kTakeItem`, `kShop`) are online.cpp's.

- **7h1, the host** (done). A crate of its own, `imoq_script`: Lua 5.5 from `third_party/lua`,
  built by its `build.rs` (the `cc` crate; core and the base, table, string, math, utf8 and
  coroutine libraries, not io, os, package or debug), with hand-written bindings (`ffi.rs`).
  One state (role "own": this server runs every place) loading the content folder's `*.lua` in
  name order (`--content DIR`, else `server-content` beside the server or in the working
  folder). The engine's sandbox: base less `dofile`, `loadfile`, `collectgarbage`, `require`;
  `load` text only; string less `dump`. Each call has the instruction budget
  (`IMOQ_SCRIPT_BUDGET`, 20 million, checked each 1000) and the state the memory cap
  (`IMOQ_SCRIPT_MEMORY`, 64 MB, its allocator refusing past it); an error ends only its call,
  logged with its place; a timer out of budget twice in a row is cancelled. `log`/`print`,
  `on(event, fn)` ("load"), `every(seconds, fn)`, `cancel(id)`, `server.role()`, `server.time()`.
  The console (standard input): `reload` (a new state), `lua CODE` (an expression's values
  logged), `help`. Script lines go to the server log as `scripts: ...`. Errors raise through
  the callbacks by longjmp (Lua is C): a callback raises only from a frame with nothing to drop.
  Tests: the engine self test's checks (nothing outside reachable, binary chunks refused, an
  endless loop and a memory bomb stopped with the state still usable, handlers and timers after
  another's error, cancel, the console, a reload); checked on the Windows build too.
- **7h2, NPCs in towns** (done). The API's Lua side is a prelude (`script/src/lua/prelude.lua`)
  run in each state: it checks arguments and makes the handles (metatables locked) over host
  primitives that take plain numbers and strings and never raise, so no Lua error longjmps
  through Rust there. `spawn_npc{ body, name, town, pos, facing, anim, look }` (at most 64;
  `look` since gap 7, below) with `:move_to`, `:face`, `:anim`, `:position`, `:remove`, as the engine's.
  Each change goes to every player as the engine's 64-byte `kNpc` (motion, not position); a
  player who joins gets them all re-based to where they are now, after `kServer`; a reload sends
  the clear (flag 2) first. Pulled forward from 7h5 for it: `on("join")`, `on("enter", fn(player,
  place))` (when a player's `kState` names a new place), `on("leave")`, player handles (one a
  player while they're on) and `player:position()`. Tested live: a script putting the Old
  Wiseman and a patrol beside a player arriving in Mac Anu; the game draws both, names them,
  offers Talk on the Wiseman, and the patrol walks its route.
- **7h3, dialogue** (done). `kTalk` from a player (the server's own peer: its NPCs) is heard
  only from one in the NPC's town within 400 units of it, as their `kState` last said; then the
  handle's `on_talk(player)` and every `on("talk", fn(player, npc))`. `npc:say(player, text)`
  and `npc:ask(player, text, {choices}, fn(choice, player))` (printable ASCII and line breaks,
  600 characters; 1 to 3 choices of 15; at most 1024 questions waiting) send the engine's
  `kDialog`; `fn` runs once on that player's `kDialogAnswer`; a player who leaves takes their
  questions with them.
- **7h4, items, shops and data** (done). `kInventory` to the server keeps what each player
  carries for the scripts; `player:give_item(category, id [, n])` sends `kGiveItem` and, when
  the player is in a field this server runs, credits its bag check (5e) once an item, so the
  gift isn't taken back; `take_item` (true, and `kTakeItem`, only if they carry that many),
  `has_item`, `item_count` (nil before their game has said). Items are checked against the
  server's tables within the players' games' bounds (net_valid.cpp; the base's tables have a
  row more in categories 0, 3 and 5, which games refuse). `npc:open_shop(player, "item" |
  "equipment" | "magic", {{category, id}, ...})` sends `kShop`. `player.data`: a table per
  account (`<data>/players/account_<key>.json`; by escaped character name when the server
  doesn't keep characters), JSON as the engine's (encoded and decoded in the prelude; strings,
  numbers, booleans, tables, 16 deep, 256 KB; what can't be kept logged and left out), saved
  every 30 seconds, when the player leaves, and when the scripts reload or stop, each only
  when its text changed. When the server keeps characters, `on("join")` waits for the account
  (`kAccount`), so a player's data is always their account's. Tested live (`IMOQ_TEST_TALK`, a
  new client test hook pressing the button and the answers): the Wiseman's two-page line and
  question in the game's party-menu windows, answer 2 giving two Health Drinks ("Received"),
  answer 3 opening its shop, the visit count going from 1 to 2 across a server restart.
- **7h5, places** (done). The engine's instance ran one place; this server runs many, so the
  scripts see each field and floor it runs with a number (given as it's first synced; the
  server syncs its fields, their kinds and who is in which each frame). `on("place", fn(place))`
  once a place knows its enemy kinds (the first player's kFieldKinds), `server.places()`,
  `server.enemy_kinds(place)`, `spawn_enemy{ place, kind, pos }` (a loaded kind, at most 64 a
  place; checked in the host, made by the field on the ground there: `Field::spawn_script`),
  `on("kill", fn(kind, player or nil, pos, place))` for every death in a place (the field
  records the player who last hit each enemy). An `enter` place carries the `id` of the field the
  player is in. Tested live: a script spawning a Squilla Demon beside a player as field 13026
  opened (`IMOQ_TEST_GATE=0,13,26`, `IMOQ_TEST_AUTOHIT=1`), that enemy the first kill, each
  kill logged with the player.
- **7h6, reading the story** (done). `player:story()` (volume, clears, the completed events),
  `event_done`, `event_bit`, `event_status`, `keyword_known`, `key_item`, answered from the
  server's own copy (the story runner's, else the account's): the server lends its stories to
  the host for each script frame (`Host::with_stories`), so nothing is copied and nothing can
  write them. Tested live: the script's read of an uploaded G29 card matching the server's own
  ("Vol. 1, 25 events complete, the last 29").

For script authors, docs/server-scripting.md "On the mmo server" lists the differences from the
engine server. Not ported yet: `warp`, `post_bbs`/`send_mail`.

**Gap 7, NPC looks** (done). `spawn_npc{ ..., look = "name" }` dresses the NPC in
`<content>/looks/name.look`: the engine's NPC look (the body, then the body look's recipe)
made beforehand from a modded body file by the game itself, `imoq_server --npc-look FILE.ccs OUT`
(also `imoq --npc-look`; FILE may be a mod's unpacked folder of the body). The Rust server can't
build a look's recipe (that's the game's `assets::looks::body_look` over the game's data), so it
takes the recipe ready made; a `looks/name.ccs` left unconverted is refused with the command to
run. Rules as the engine's: at most 24 looks of 4 MB, plain names, the look's body must be the
NPC's. The server (`server/src/looks.rs`) is a shared-looks peer on channel 2: it offers its
looks (`kOffer`, kind 4 `kNpcLook`, key = number) to each player at join and to everyone when the
scripts add one, answers `kRequest` with unreliable `kData` chunks of 1000 bytes (32 at most
asked at once), and puts the number + 1 in `kNpc`'s byte 7. A reload offers none until the scripts
spawn them again. The games need nothing new: they fetch, rebuild on their own data and remake
the NPC wearing it. Found live: the game's menu thread walked `cmndSortRoot` directly while the
network remade the NPC (a freed character, crash at `ccMenuCtrl::Disp`); its walks now go through
`PC_SortRoot` as the port's other readers. Live check: a server with `looks/checker.look` (the
truecolour checker mod's Kite body): the player's game fetched 122 KB and drew the NPC in it
beside one in Kite's own body (2026-12-10).

## Milestone 8: running it (2026-12-10)

### 8a: the console, a clean stop, metrics and backups (2026-12-10)

`server/src/admin.rs`. What an operator needs to run the server unattended and look after it.

- **The console** (standard input; `help` lists it):
  - `status`: uptime, players, places run (shared, and parties' or stories'), parties, stories,
    the last minute's frames (average and longest time, how often it fell behind), traffic, the
    scripts' memory, a stop pending.
  - `players`: each player's id, name, round trip, where they are, their story.
  - `say TEXT`: a chat line from the server to everyone (`kChat` from the host: their games show
    it under the server's name).
  - `kick PLAYER [WHY]` (an id or a name): a private line with the reason (`kTell`), then a
    second later the host's DISCONNECT (`Host::kick`); their game says "the host left".
  - `save`: every story run here, the board and the scripts' player data written now.
  - `backup`: one now (below).
  - `stop [SECONDS]`: now, or after warnings in chat (10, 5 minutes … 10, 5 seconds before);
    `cancel` takes it back.
  - `reload` and `lua CODE` stay the scripts' (7h).
- **A clean stop**: the console's `stop`, Ctrl-C, SIGTERM or SIGHUP (a service manager's stop),
  a Windows console closed: everyone told, everything above saved, a backup still copying waited
  for, the metrics written, the host's goodbye. Caught from the start (a stop asked while the
  tables load is taken at the first frame); a third Ctrl-C ends it at once. No crate: `signal`
  and `SetConsoleCtrlHandler` declared directly.
- **Metrics**: `<data>/metrics.json` every `--metrics SECONDS` (60; 0 none), written whole and
  renamed: players, places, parties, stories, enemies alive, bosses fighting, the last minute's
  frame times, bytes in and out (`Host::traffic`: every packet), the scripts' memory, a stop's
  seconds left. For whatever watches the server (a script, a dashboard); a network endpoint
  waits on need.
- **Backups**: every `--backup-hours H` (6; 0 none) and on `backup`, the data folder (accounts,
  the board, the server's id, the scripts' player data) copied after a save into
  `<data>/backups/<UTC YYYYMMDD-HHMMSS>/`, on a thread; the newest `--backups N` (8) kept. Half-
  written files (`*.tmp`) and the metrics file are left out; every file the server writes is
  written whole and renamed, so each copy is a whole file. To restore: stop the server, copy a
  backup's contents over the data folder.
- Tests: `the_console_says_kicks_and_stops` (a guest hears the say and the kick's reason, then
  the host leaving; a stop's timing; the metrics file), `admin::tests` (UTC stamps, a backup's
  contents and pruning). Live (2026-12-10): on Linux the console's commands, a backup, a timed
  stop and SIGTERM during the load and while running; on Windows the game joined, saw the say
  and the kick's reason, then "the host left".
- **Left for 8b and on**: content matching at join, a log file (both 8b, below), and splitting
  services into processes if load demands it.

### 8b: the same game data, and a log file (2026-12-10)

- **Content matching** (`server/src/content.rs`): the server makes the fingerprint players'
  games make (port/assets/content.cpp `content_id`): SHA-1 of `imoq-content 1`, the base's boot
  file (its SYSTEM.CNF's BOOT2, as `cdvd_boot_file`) and layout (`kBaseFormat` 2), then each
  mod's shared files in load order (`mod_class` ported: personal and looks-only files don't
  count). A CONNECT with another fingerprint is refused in the game's own words ("different game
  data: mods the server plays with: …; yours: …"), so a player never sees other tables than the
  server judges by.
  - A game hashes a mod folder's files by SHA-1 and a zipped mod's by CRC and size: the server
    (whose `--mods` are folders) accepts each of its mods either way (2^n fingerprints).
  - `--any-content` lets everyone in (logged); a base without SYSTEM.CNF isn't checked.
  - The Super-ROM base's fingerprint is `5a915210725d…` (a test pins it).
- **A log file**: `--log FILE` (standard output still), rotated past `--log-mb` (10) to `FILE.1`
  … `FILE.N` (`--logs`, 5).
- Tests: `content::tests` (SHA-1, CRC, classes, the base's fingerprint, a mod's two forms),
  `players_with_other_game_data_are_turned_away`, `admin::tests::the_log_file_rotates`. Live
  (Windows, 2026-12-10): the game joined a checking server; with a one-file shared mod
  (`MODULES/x.bin`) it was refused with the message above;
  `--log data\logs\server.log` matched standard output.

### 8c: WebSocket clients, for the browser build (2026-12-10)

Browsers can't send UDP, so the server also takes WebSocket clients (`mmo/net/src/ws.rs`):

- **Where:** TCP on the game's port number (UDP 47267 by default, so TCP 47267), path `/imoq`
  (a query string is allowed): `ws://HOST:PORT/imoq`. `--ws-port N` moves it, `--no-websocket`
  turns it off. The server logs `WebSocket clients: ws://<this host>:PORT/imoq` at start.
- **What:** one binary message carries exactly one datagram's bytes, both ways, in the same
  packet format as UDP: protocol 4 (`PROTOCOL`), the game's `port/net/net.cpp` packets (CONNECT
  with the online build, 6 then and 8 now, and the content fingerprint; then DATA with its sequencing, acks and
  resends, left as they are: redundant on TCP, harmless). Text messages are ignored; ping gets
  pong; a close (or the TCP connection ending) ends the guest at once ("left"). A subprotocol is
  optional (`imoq` is echoed if offered; otherwise the first offered, as browsers require one back).
- **Who:** each connection stands in for a UDP address (one from 100::/64, never a real one), so
  nothing is keyed by IP: every browser behind one proxy is its own guest. `X-Forwarded-For` is
  read for the log only (`NAME joined as player N (WebSocket, from 203.0.113.9 (via ...))`).
- **TLS:** none in the server. A page served over https can open only `wss://` (localhost
  excepted), so a hosted server sits behind a reverse proxy that does TLS and passes the
  upgrade to the server's TCP port. Caddy (gets a certificate by itself):

  ```
  play.example.org {
      reverse_proxy /imoq* 127.0.0.1:47267
  }
  ```

  nginx (inside a `server { listen 443 ssl; ... }` with the certificate):

  ```
  location /imoq {
      proxy_pass http://127.0.0.1:47267;
      proxy_http_version 1.1;
      proxy_set_header Upgrade $http_upgrade;
      proxy_set_header Connection "upgrade";
      proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
      proxy_read_timeout 1h;
  }
  ```

  The browser then opens `wss://play.example.org/imoq`. UDP players still use the UDP port.
- **Limits:** 64 connections at once, a handshake within 10 s, messages up to 64 KB, a megabyte
  queued to a client that stops reading before it is dropped. Other requests on the port get
  404 (another path) or 426 (`/imoq` without an upgrade).
- **Lobby:** none at first; since then `lobby` in `imoq_mmo.ini` lists the server, and
  `public-ws` gives browsers their address ([mmo-admins.md](mmo-admins.md#a-lobby-listing)).
- Tests: `ws::tests` (the handshake answer, RFC 6455's example; frames; stand-in addresses),
  `a_guest_over_a_websocket_plays_as_one_over_udp` (a test guest's datagrams carried over a real
  WebSocket: the join, reliable messages both ways, a UDP guest's relayed to it, the origin from
  `X-Forwarded-For`, "left" when the socket closes), `other_requests_on_the_websocket_port_are_turned_away`.
  Live (2026-12-10): the Linux server took a raw WebSocket client's CONNECT (ACCEPT, then its
  messages; `joined as player 1 (WebSocket, from 198.51.100.7 ...)`, `left (left)`); the Windows
  server listened on both and the game still joined over UDP.

### 8d: running it without the source (gap 1, 2026-12-10)

- **The lobby** (`--lobby ADDR[:PORT]`): `Host::set_lobby` registers on an `imoq_lobby` as the
  game's net.cpp does (port/net/lobby.h, protocol 2): REGISTER every 2 s from the session's own
  socket (name, players out of 15, the LAN address, the content fingerprint's first 32 bits and
  the mods, `, `-joined as the game sends them), the listing's id from REGISTERED (logged once:
  `lobby: listed (session N)`), PUNCH answered with the game's PUNCH packet toward the guest,
  UNREGISTER on close.
- **Options file**: `--config FILE`, else `imoq_mmo.ini` in the folder it starts in; the
  options' names without `--` as `key = value`, switches true or false, `mods` repeating, the
  command line winning; an unknown key or bad line stops it with the line number (`config_args`).
  `mmo/imoq_mmo.ini.example` lists them all.
- `sh tools/build_mmo.sh package` writes x64 and ARM64 server archives for
  Windows and Linux to `dist/`, alongside `server-update.json`. See the
  [admin guide](mmo-admins.md) for setup, configuration and updates.
- Tests: `the_host_registers_on_a_lobby_punches_and_unregisters` (a fake lobby: the REGISTER's
  fields, REGISTERED's id, PUNCH, UNREGISTER), `an_options_file_reads_as_the_command_line`,
  the updater's `keeps_the_admins_files`. Live (2026-12-10): the Linux server started from an
  `imoq_mmo.ini` naming a real `imoq_lobby`; the lobby logged `listed Lobby Test at
  127.0.0.1:47996`, and a LIST answered `'Lobby Test' 0/15 content 5a915210`.

### 8e: one bug, one casualty (gap 5, 2026-12-10)

The engine server runs each place in its own process, so one that dies takes only its place.
Here one process runs all of them; now a panic ends only what it was doing (server/src/guard.rs):

- **A place's frame** (its world, enemies, boss): the field closes as an empty one does (`kServe`
  off, its peer gone, a party floor's opened boxes kept), its players are told ("The server had
  a problem with this place (logged); it starts again.") and their next `kState` opens it anew.
  After 3 failures (`PLACE_FAILURES`) the server doesn't run that place again until it restarts:
  their games run it, as a place nobody serves.
- **A player's message** (and their join or leave): that player is told and sent away a second
  later, as a kick ("a server problem (logged); join again").
- **A player's story frame**: the runner already steps a copy (`trial`), so their kept story is
  the one before; they're sent away the same way.
- **The scripts' host**: the frame's error logged; 3 frames in a row and the scripts stop (their
  players' data saved first). **Script callbacks** (imoq_script) run through one trampoline,
  `guarded`, which catches a panic and raises it in the script as an error ("the server failed
  in this call (logged)"), logging the bug: a panic can't unwind into Lua's C (Rust aborts the
  process then). A callback's own errors (`raise`) are now kept until it returns and raised by
  the trampoline, so no longjmp crosses Rust frames or the catch.
- **Anything else in a frame**: a backstop around the frame (`guarded_frame`) logs it and goes
  on; after 10 seconds of failing frames the server stops cleanly, saving.
- Panics are logged with where they happened (a panic hook into the log and its file).
  The release profile must keep `panic = "unwind"` (the default; a comment in mmo/Cargo.toml).
- A bug can still leave what it was changing half done in the server's own state outside the
  place (its parties, stories); the place or player it hit is dropped, the rest goes on.
- Tests: `a_bug_in_a_place_or_a_message_ends_only_that` (a test-only switch makes a zone's step or
  a message type panic: the field closes and reopens 3 times, then stays closed; the player is
  sent away; another joins after), `a_server_bug_in_a_call_ends_only_that_call` (imoq_script:
  the item check panicking under `give_item`; the state goes on, and callbacks' own errors still
  raise).

### 8f: saves judged as the engine judges them (gap 4, 2026-12-10)

An uploaded save (`kCharacterUp`, first or later) is judged as port/game/net_saves.cpp's
`PC_CharacterCheck` (server/src/saves.rs `check`), on the file's (PS2) layout as
`PC_SaveDataUnpack` reads it, before the story is read:

- every party member's 40 bag slots: an item the game has (net_valid.cpp's fixed table sizes,
  as the engine: not the loaded tables), 1 to 99 of it (an id below 0 is an empty slot);
- the 320 key items: up to 99, only those the game has;
- the 18 members' levels 0-99 (the player's 1-99), GP 0-9,999,999, max HP and SP not negative;
- the player's weapon (one of their class) and armour, or none;
- a later save: the same player's name as the save kept.

Refused saves get the engine's words (`CHAR_REFUSED` with the reason); the kept save stays.
Tests: `a_save_is_judged_as_the_engine_server_judges_it` (each rule, its edge), the characters
test (another name and too much GP refused over the network, the kept save unchanged), and
`real_saves_pass` (`IMOQ_MMO_SAVES=DIR`): 281 saves in the upload layout checked, none refused (the
story runner's cards build/story-saves-full, story-saves, story-saves-old-g100-sides through Vol.
4, the live server's kept save and the save dumps). Files on old cards in another layout (an early
port's struct-sized 34312-byte saves, an unused slot's bytes) don't read as saves; uploads are
always made fresh in the current layout by the player's game.

### 8g: Vol. 1 live (gap 3, 2026-12-10)

The story runner used `--from-save 4 --from 5 --to 29` after uploading the G4 save.
It resumed with `--from-save N`. The server kept the character across runs and restarts.

- **G5-G12** passed as they were.
- **G13:** the runner walked to step 2's marker while the follower's game held the load at phase
  4 for the server's story (the Mia and Elk scene that opens the marker not played yet). The test
  hook's `playerReady` is now 0 while `PC_StoryHolding` (a hold in the last 100 ms); a runner
  timing, not the server's.
- **G14-G21** passed.
- **G22:** Putrid Hot-blooded Scaffold's boxes (event area 31's edit dungeon) hold the four
  remedies (`E054`-`E057`, the edit gimmicks' flags); the server rolled every floor box, so
  Piros never got one. Boxes now keep the game's own item (`Gim::item`: the edit gimmick's flag, as
  `SetItemBox`'s `param[1]`), looked up by
  edit code (`Tables::item_by_edit_code`, `ccGetItemEditCode`: item rows load their `code`),
  except field 31 from Vol. 2 on, which `ItemBoxMenu` rolls (Quarantine). With the remedy in the
  box, the next run lost it to the loot roll: the runner (like a player who passes or misses it)
  didn't choose, and nobody won. A key item (category 15) from a box now goes to the opener at
  once (a result, no offer); the engine server rolls it too, and the story could stick there.
  Then step 21 still waited: its `ccEvItem` 15:54 is judged on the server's copy of the story,
  whose key items only the story's own actions changed. A key item the server gives
  (`field::Out::KeyItem`) now goes into that player's story copy too.
  G22 then passed.
- **G23** passed.
- **G24:** the runner's gate hack came between Mistral joining and step 24.9 lifting the
  area's refusal (24.8 refuses Collapsed Momentary Spiral without her, 24.9 lifts it with her): a
  round trip on a server, a frame offline. `hack_gate` now tries again for 10 s, as `gate` did.
  Also from its log: step 24.6 gives key item 61 through the item menu (`0x5e`), which the
  server's story copy didn't record; a key item given that way is now in the copy too.
- **G25-G28** passed.
- **G29:** the game halted (`TownNavigatorPoint` from `ccAI::ManualControl`): step 29.14 brings two
  characters in at phase 0 of the event room's load, and 29.15 moves the party to them. A dungeon
  room's load wasn't held for the server's story (the exemption for members following the
  leader's floors applied to the owner too), so the server's 29.14 came after phase 0 and played
  flags only, and 29.15 walked to characters that weren't there (the kind gap 2 leaves open for a
  member, 30.17; here the owner's). The story's owner now holds each room's load for the server's answer as in towns and
  fields; members still don't. G29 then passed, with no hold running out (72 holds).

Vol. 1 (G5-G29) has now passed live, by the runner, against the server.

Then the Vol. 1 side quests on the G29 character (`--side 50,51,52,53,55,58,59,60,61`, a saves
folder holding only the G29 save so the runner starts from what the server keeps): S50-S53, S55
and S58-S60 passed. **S61:** the Gott Statue gave the Spiral Edge, which the server didn't count
(not on the floor's statue list) and its bag check took back, so Natsume's hand-over never
opened. In an event area a statue's third item is its room's `itemID` (`SetIDOL`, then
`AreaItem(itemNum, 4)`); the server now takes that (the statue's `Gim::item`). (8g's first
version had put the room's item in its boxes: `SetIDOL` places statues, not boxes.)
S61 then passed: every Vol. 1 side quest the runner has (S54 and S62 start in Vol. 2) has passed live.

**G1 from a new game.** The first `--from 1 --to 4` run passed without the server running the story.
The test hook's `enter_world` went straight into The World, past the top page's `PC_WorldEnter`,
so a new game never sent its character (earlier runs had uploaded a card first). The hook now
calls it and answers 2 while the server's copy is on its way, and the runner's `log_in` asks
again. Then G1-G4 passed with the server running the story (112 story lines). From that run:
the tutorial's Goblin wasn't held through Orca's lesson (the player's game sends `EntryAffect`
5, `ccSkillHold`, each frame a skill's effect plays; the server logged it as not handled), so it
went on hitting Kite (harmless under the tests' mercy). A player's hold now holds the enemy
(`Zone::player_hold`, within the widest skill reach) for `HOLD_TICKS` (10) past its last message,
as messages come in batches; after it the Goblin stood idle for the lesson. 15 hits still landed
in the first minute, with Kite beside it before the lesson began; not compared with an offline
run.
- **Rerunning after a failure:** the server keeps the character part way through the event that
  failed, so the runner's restart from the save before it waits for steps the server is past. Start
  the server with a fresh data directory and upload that save again.

## Milestone 9: a database (2026-12-10)

### 9a: SQLite behind the same store (2026-12-10)

- **`<data>/mmo.db`** (`server/src/store.rs`), through `rusqlite` 0.32.1 with its bundled SQLite
  (the user fetched crates for it, 2026-12-10: no download in the build after one `cargo fetch`;
  the Windows build compiles the same C with llvm-mingw). WAL, `synchronous=NORMAL`: a crash
  loses at most the last moments, never a whole account.
- **Rows**: `parts (key, part, value, updated)`: an account's characters, save, Zeit Statue times,
  story and used springs are each a row, written in one transaction per save and only when the value changed
  (an upsert with `WHERE value IS NOT excluded.value`): a story change no longer rewrites the save
  (the whole save, hex). `bbs (seq, id, msg)`: the board, a post written when it arrives, the oldest past
  1000 dropped. `meta`: the schema's version (1).
- `Store`'s calls stay (`load`, `save`); the server's only changes: it opens the data folder (not
  `accounts/`), and the board is the store's (`posts`, `add_post`).
- **The files of before** (`accounts/*.json`, `bbs.txt`) are taken in once, when the database is
  new, and left where they were (logged).
- **Backups** (8a): the database copied with `VACUUM INTO` on the backup's thread, its own read
  connection, so the copy is whole while the server writes; the raw `mmo.db*` files aren't copied.
  Restoring is as before: stop, copy a backup's contents over the data folder.
- The metrics file adds `accounts`.
- Tests: `store::tests` (parts round trip, only a changed part written, the board's order and
  limit, a copy while open, the files of before taken in once), the backup test with an open
  database. Live (Windows, 2026-12-10): the game's character uploaded into a new database, a
  backup, a stop; a second start on the same folder sent the player the kept character and its
  story.
- **Left**: the scripts' player data (9b, below); Postgres when several processes share it
  (milestone 8's split, on need).

### 9b: the scripts' player data in the database (2026-12-10)

- `imoq_script::DataStore` (read and write a text per id): the script host's players' data goes
  through it. `Files` (a folder, as before) stays the script crate's default and its tests'; the
  server hands it `store::ScriptData`, a connection of its own to `mmo.db`: table
  `script_data (id, value, updated)`, written only when a player's text changed. Files again if
  that connection can't be opened (logged).
- `players/*.json` from before are taken in once (`meta.took_in_players`, separate from the
  accounts' import: a database made by 9a takes them in at its next start) and left where they
  were.
- With this everything the server keeps per player is in the store: accounts (characters, save,
  Zeit Statue times, story), the board, the scripts' data. Left in files: the server's id and the
  metrics file.
- Tests: `store::tests::the_files_of_before_are_taken_in` (the scripts' data taken in once, kept,
  read back). Live (Windows, 2026-12-10): a script counting `player.data.visits` on join
  said visit 1,
  then visit 2 after the restart, with no `players` folder made.

### 9c: accounts, slots and devices (2026-12-11)

The user's decisions: 8 characters a player, completely separate for now (no shared storage or
gold; to be looked at again if players ask); and a key file must not have to be carried between the
native game and the browser.

`mmo/server/src/accounts.rs`. A device's key (`kAccount`) opens an account (table `devices`); the
account's id is its first device's key. A character's key is what everything else in the store
already hung off (`parts`, `players`, `names`, `mail`, `script_data`): slot 1's is the account's id,
so nothing moved for servers from before, and slot N's is `<account>-N`. Deleting moves those rows
to `trash-N` (table `trash`, 30 days, looked at each hour); restoring, linking (the second device's
characters take free slots) and `rollback` move them the same way, each in one transaction. A key
that was forgotten, or whose account moved, never opens its old account again: it gets a new one.

Codes are 8 characters of 31 (no 0 O 1 I L), kept in memory, one per account, used once. Passwords
were left out: the native game's UDP isn't encrypted, so a password typed there could be read on the
way. (The same is true of the key, but a key is only good on this one server.)

A character chosen while another connection has it waits for that one to leave (`held_picks`), so
its last story state is written before this one is read. The client side is `desktop_world.cpp` (the
character screen, steps of The World's sign-in page), `online.cpp` (`slots()` and its kin) and
`net_saves.cpp`; changing character joins the server again. Online build 7: a game without this
(or without this branch's story code) is refused at the join instead of playing half of it.

### 9c3: saves keep up with the game (2026-12-12)

Leaving without saving undid everything since the last save, and only for the one who left: an
item given away in a trade came back with the old save, so there were two.

- **The game sends its save by itself** (net_saves.cpp `PC_KeepUp`, `kCharacterUp` kind 2, no
  notice): two seconds after what the character has (bags, the Elf's storage, key items, GP, EXP,
  levels, equipment) last changed, at most five after the first change; everything else once a
  minute. Not in the opening (Orca, as autosave), and not while an offer of theirs waits.
- **The server makes trades too** (`Server::traded`, `saves::trade`): it sees the offer (`kTrade`
  kind 3) and, at the answer (kind 4, 1), makes both halves on the two kept characters. Nobody's
  half depends on their game still being there. Both games send their belongings just before the
  offer and after the trade, so the kept saves are what the trade is made on.
- **An offerer who left:** the answer can't be delivered (`Event::Undelivered`, new in
  `imoq_net`); the trade is made on the kept characters all the same. The answering game also
  refuses to make its half once the other isn't in the party.
- **An offer that waited too long** (a minute) is withdrawn (kind 6), and an answer that crossed
  it still counts. Before, the late yes gave one player the items and took none from the other.

Items are still the game's word otherwise: a modified game can claim what it likes within
`saves::check`'s bounds (the items milestone is what ends that).

### 9c2: roles on accounts (2026-12-12)

`roles.rs`: moderator, gm and admin per account (`roles` table), typed as `/command` in the chat.
A chat line starting with `/` never leaves the server: `relay_filter` drops it, and `chat_command`
looks the role up in the database at that moment (nothing is cached, nothing a game says counts).
The staff's commands and the console's share one implementation (`staff_command`), told who asks
(`By`, the console above every role); a console command run from a chat answers with what it logged
(`copy_log`). `Permits` says which role each command needs, with the options' lists; only `COMMANDS`'
can be given away. Mutes and bans are the account's (`mutes`, `bans`); a mute is in the filter too
(`Muted`, shared with it), and follows an account that joins another, where a role doesn't. A ban also
keeps the address, to turn away devices the server doesn't know. `staff_log` records every command.
Not done: a mark on a staff member's name, commands of scripts' own, going to a player.

### 9d: scenes hold the enemies off (2026-12-11)

Testers: the tutorial's first Goblin came at once and hit Kite through Orca's lesson (3.5). Two
causes. The game reported "off the target list" (MenuBan) only between steps, and a lesson is one
step: `PC_StoryKiteListed` now sends the facts as it changes, and the server takes a player off the
list itself when it sends a step that begins with MenuBan (`Owner::banned`), until their game says
so or has played it. And the portal opened in the frame Kite arrived, before the story had run
there: an arrival is left alone for a second and until the story has looked at the place, five
seconds at most (`Owner::settling`). Live, G1 to G4 from a new game: the portal opens 37 s after
the lesson begins, as 0x42 puts Kite back, and nothing hits him before.

### 9e: the server's character at the desktop (2026-12-11)

The top page (Gate Out) put the card's save back in play though the server went on running the
story, so a mail the story waited for wasn't at the desktop, and the story stopped. The test
runner's logout went past the top page and never saw it. Now the server's character stays in play
until its session ends or another character is chosen (`net_saves.cpp`: `held`, by
`imoq_character_serial`); the top page and each idle desktop frame look (`PC_WorldLeft`). A save at
the desktop goes to the server too. A save loaded from the card, or the title, ends it
(`PC_CardSaveInPlay`): the card's save never goes over the server's character that way.

`--slot N` chooses the character as the list comes, so what is read at the desktop before the first
login is heard. Without it nothing is chosen before The World's sign-in, and the desktop until then
is the card's own.

## Gap review against the engine server (2026-12-10)

What the engine server (`imoq_server`: docs/server.md, docs/server-admins.md) does that this one
doesn't yet, as of 5bf3b22. (The engine server was removed on 2026-12-12.)

**Where this one is already ahead:** it judges every hit, item, SP and condition from the rules
(the engine server caps a game's numbers); it runs every place in one process with no game
behind it (no disc data beyond the unpacked base's tables, no hidden Kite); it has an operator's
console, metrics, backups, a log file and a database; each story is the server's own, not a
leader's save; it has been tested on Windows (the engine's instances were tested on Linux only).

**Even:** 15 players and 16 places at once (the engine: 15 players, 16 instances; here 16 virtual
peers; 256 places since 2026-12-18); relayed towns, chat, tells, mail, trades, parties and shared looks; the board kept for
newcomers; the game-data check at join; server keys (`server-keys.txt`, the same client side);
every story boss (the game's table has 12: 0-7 and 12-15; 8-11 are empty); event areas run by the
server by default; Lua scripts with NPCs, dialogue, shops, items, spawned enemies and player
data. Neither keeps gold, nor runs towns' shops and storage, nor has `warp`, board posts or mail
from scripts, nor `on("chat")`.

**Gaps, by what they block:**

1. **Running it without the source** (blocks retiring the engine server):
   - ~~Not in the packages~~, ~~no options file~~, ~~no lobby listing~~, ~~no admin guide~~: done
     2026-12-10 (8d below): `imoq_mmo` in the server packages and their updater, `imoq_mmo.ini`,
     `--lobby`, docs/mmo-admins.md. The lobby list browsers can read came
     after it (`imoq_mmo_lobby`, WebSocket `/lobby`).
2. **The story with two players, live.** Two games were run live before: a party sharing a
   dungeon copy (6b, 6e), a drop rolled between both players and
   boxes and the statue shut for both (6e), boxes the server filled showing in both games (5e2);
   and two players outside a party killing enemies in a shared field (2026-12-10).
   **G30 with a party (2026-12-10):** the runner leads (`IMOQ_TEST_PARTY=lead`) and a second game
   (`IMOQ_TEST_PARTY=1`) borrows its story; the member follows the gate, the event
   dungeon and its five floors, and the event point to Skeith's stage, and plays the leader's
   scenes there (the field's arrival 30.18, the dungeon's 30.19, Skeith's entrance 30.20). Fixed
   on the way:
   - The invitation's question stayed up when the invitation was accepted another way (a test's
     `IMOQ_TEST_PARTY`): the game was busy under it and never followed the gate (menu.cpp,
     `PC_InviteGone`).
   - A member's dungeon load held twice per floor for passes the server's story never sends there
     (`PC_StoryHold`): it fell minutes behind.
   - The event point to a boss's stage wasn't sent to members (net_presence.cpp: `kEventPoint`).
   - Steps for the leader's new place were taken as missed while the member was on its way there:
     now held 15 s (net_story.cpp).
   - The server counted a member as a follower only once both games were in the field, so the
     steps that open as the leader arrives went to the leader alone: the owner's runner keeps the
     notes it sent at its place (`place_notes`), and a new follower gets them.
   - A boss's fight started before the member reached its stage (~12 s behind). Now the step that
     brings a boss in (an entry of type 7: `story::brings_boss`) waits on the server until the
     owner's party is at the owner's stage (on it, or their story facts say so), at most 30 s
     (`PARTY_BOSS_WAIT`); meanwhile `NOTE_WAIT` (member note 18) comes every 2 s and the leader's
     game holds its load (`PC_StoryHold`; it tells the members to follow while held), and each
     game says "Waiting for N of your party to arrive...". Holding the boss alone didn't work:
     the leader's game ran its own copy meanwhile.
   Live (`--play-streams` on the runner, so the leader watches the scenes as the member does):
   "party is there: the boss comes" a second after the member arrived, both in Skeith's field from
   its entry to its end, the member's game following the server's boss (actions, HP) and playing
   the ending 30.22.
   **Innis with a fighting member (2026-12-10).** A second client used `IMOQ_TEST_AUTOHIT=1` and a
   copy of `vol2_g106` to follow the runner's G107. A boss's Data Drain on a
   player was taken twice. The server cut their HP to half (`Deed::Drained`) and their game, which
   makes the same cut, reported it as a loss, which the server took too (615 to 310 to 11; the
   member went down). Now the server's cut is a credit (`Event::DrainCut`, `Field::drain_cut`) that
   absorbs their report of the same loss within 10 s; checked live again: 621 to 310, no
   mismatch, the member up and out with the leader. Every boss's drain on a player goes this way;
   single-player runs never showed it (the debug runner can't be hurt). The member's auto-hits
   on Innis were all refused, rightly: the hook swings every 1.5 s past the game's targeting
   while Innis is mostly hidden or protected (the leader's ordinary hits were refused then too).
   A member left downed is sent to town by its game once no live party member is on the field
   (the game's rule), which is how a downed member leaves a boss stage.
   Still open: a step that opens at an early phase of the load (30.17) comes after the member's
   load has passed it (flags only); a member's hit landing on a boss, and heals or conditions
   from one player on another, live (the test runs need the server's mercy, so nobody is hurt).
3. **Story coverage, live:** G2-G4 and G30-G317 passed against it; G1 and G5-G29 too
   since (8g above, 2026-12-10), and the Super-ROM side quests past Vol. 1
   on 2026-12-21 (S360 with its high-evasion enemies made hittable: the runner only uses a sword;
   S267-S275 with Vol. 2's key items from `give`).
   Found by them: a story kept only by its player wasn't run with `no-keep` (kServerShow), and an
   event's portal made while a scene warps went to the place being left (S163's ghost town:
   `story_moved_on`), and a given key item reached the story only with the next save (`key_item_gained`). A PASS of the runner doesn't show a reward taken back: look for "taken back" in the
   server's log.
4. ~~**Saves judged less**~~: done 2026-12-10 (8f below): uploads are judged as the engine's
   `PC_CharacterCheck` judges them.
5. ~~**One process:** a panic anywhere ends every player's session~~: done 2026-12-10 (8e
   below): a bug ends only its place, player or script call.
6. **Fidelity the engine has by being the game:**
   - Boss stages' floors are flat (7f: the stages' moving hit meshes aren't ported).
   - Timings estimated, not measured: Fidchell's prediction lengths, Kyvia 4's Hell's Gate blow
     and BIG Megid Flame scene, among `boss::ticks`' estimates.
     *Scenes done (gap 6, 2026-12-10, 8h below); effect lengths still estimated.*
7. **Scripting:** NPC looks (`looks/NAME.ccs`, the engine's `npc.look`) aren't ported (7h).
   *Done (gap 7): `looks/NAME.look`, made with `--npc-look`.*

**8h, gap 6 (boss timings), scenes:** every wait the server made on a scene a player's game
plays was 300 ticks, a guess. The game measured (`IMOQ_LOG_BOSS`'s new `[stream] CODE played MS`
line, in `ccRequestLoadStream`): a stream plays its scene at 30 frames a second, its main part's
CCS header `frames` (the `e` part beside it is the scene's text), within 180 ms (streams 28, 29,
36, 37, 38 at Innis's fight; a title, 0, plays at 60). So the waits come from the data now,
`ticks::scene(frames)` = 2 ticks a frame + 30: every Data Drain scene is 351 frames (732 ticks,
not 300: the boss went on while its target still watched), Innis's summons 251, Gorre's talk
531, Tarvos's sacrifice 501 and transfer 101, Corbenik's first-stage death 391 and crack 361,
BIG Megid Flame 241. Two scenes everyone watches had no wait at all: Corbenik's change at half
HP (stream 88: 1771 frames, 59 s, while its fight went on) and Kyvia's Megid Flame (251: its
meteors fell while the party watched); with Kyvia 4's rising again (701), they now hold the whole
boss (`Boss::scene_hold`), as the game's world stops while a stream plays. The frames came from
the base's `STREAM/*/*/ccs.json` headers by the stream table's order (`strtbl.cpp`'s
`streamTbl`). For the runs: `IMOQ_TEST_FULL_FIGHTS=1` keeps the debug build's hits on a boss as
they are (its maximum damage ended Innis in 3 s), the boss log is kept per boss and logged from
the bosses' own `Main` copies too (Innis, Gorre, Corbenik's second stage had none), and the
runner's `--play-streams`. Found on the way: a UI mod's damage event named its source from the
hit's `affectPerson`, which can be an enemy freed since (a crash in `char_id` after a condition
skill's miss); it names only a listed one now. Not measured yet: the effects' lengths
(Fidchell's predictions, Gorre's flash, Tarvos's phantom, Corbenik's effects, Kyvia 4's Hell's
Gate): a full fight logs each boss's actions (Innis: 91 changes over 11500 ticks), but the
moves come as each fight's patterns choose (Innis never summoned in its G107 fight).

**Not in either at review time:** a WebSocket listener for the web build (asked for by the web
client's session, 2026-12-10: browsers can't speak UDP). Since done here: 8c.

**Suggested order:** (1 except the browser lobby, 4 and 5 done) 2's open items, then 3, 6 and 7.

## Later milestones

1. *(above)*
2. **Skeleton and towns:** gateway, accounts, server-kept characters, the database; town presence,
   chat, trades, mail and the BBS. Online's features without combat. The client gains its thin
   connection mode.
3. **Combat in one field:** one enemy family, the formulas, a few skills, the client in full
   puppet mode. The go or no-go point: if fights don't feel right here, stop.
4. **Every field enemy:** every AI family, every skill, conditions, Data Drain, Magic Portals,
   boxes.
5. **Field menus that don't pause:** the field's menus that stop the world (Kite's command menu:
   skills, items, Data Drain; party orders; equip and status mid-fight) replaced by an ImGui
   interface skinned as the game's, built on the UI-mod Lua API like Obsidian but with a fixed
   layout (the aero mod's look is the start). New UI-mod actions run what a menu choice runs without
   opening the menu (use a skill or item on a target, give a party member an order, equip), and on
   this branch each is a request the server judges. First step: prove the game's own skill and item
   routines can be called outside the menu, with their targeting and checks, for one skill and one
   item, before any interface. Towns, shops, NPCs and the title screens keep the game's menus.
   Players' SP becomes the server's here too (a `kSp`/`kSpDelta` pair like HP's: decided
   2026-12-06, after 4g3).
6. **Dungeons:** keyword layouts, floors as zones, party instances.
7. **The story** as party instances on the state opcodes; the Lua scripting API ported.
8. **Running it:** an admin console, metrics, backups; services split into processes if load
   demands.
9. **A database for what the server keeps** (raised by the user, 2026-12-08): accounts, saves,
   stories, time ranks and the boards are one JSON file per account today (`store.rs`), read
   whole at login and written whole at each save. That's fine for tens of players, not
   thousands. SQLite first (one file, no admin), Postgres when several processes share it.
   `Store`'s calls stay the same, so the server doesn't change. The account's parts (the save,
   the story, the ranks) become their own rows, written only when they change. New per-character
   state goes through `Store`, never files of its own, so the move stays one module.
10. **More players than 15** (asked for by the user, 2026-12-10: 15 isn't an MMO even a small
    one). Plan below, [Raising the player cap](#raising-the-player-cap).

## Raising the player cap

Planned 2026-12-10 (milestone 10 above). **Progress:** the wire spec is
[wire-protocol.md section 7](wire-protocol.md#7-dedicated-sessions-with-more-than-15-players);
steps 1 and 2 server side done 2026-12-10 (`mmo/net`: 16-bit connection ids, local ids per
game, payload rewriting, views, intros, presence pacing; `mmo/server`: views by party, place
and distance, lasting player ids, kSaid, kTellTo, kMailTo with kept mail); live-tested with the
protocol 4 client (two games), including out-of-view chat, tells and mail.
One version (game 4, lobby 3) since 2026-12-10; the Rust lobby `imoq_mmo_lobby` (WebSocket
`/lobby`); names unique per server (`NAME#2` for later accounts, mmo.db `names`). Next: step 3's
server side (town channels: done 2026-12-11, wire-protocol 7.10b), the protocol bot (step 5: done,
below).

**Where 15 comes from.** Three limits, not one:

1. **Ids.** Peer ids are one byte with a fixed split: 0 the server, 1-15 players, 16-31 the
   server's own virtual peers (fields and NPCs). `mmo/net/src/lib.rs`: `VIRTUAL_FIRST = 16`,
   `MAX_PEERS = 32`, `HostConfig::max_guests` 15 (the server never changes it); the client's
   `port/net/net.h`: `kMaxPeers = 32`, `kMaxPlayerGuests = 15`. A 16th player is turned away ("the
   session is full"). Browser players come through the same `Host` and count toward the same 15
   (the WebSocket listener's own 64 connections aside).
2. **What a client shows.** `IMOQ_MAX_REMOTES = 15` (`port/net/presence.h`): each game makes a
   full character for every other player it knows of (`net_presence.cpp`, `net_members.cpp`,
   `net_party.cpp`, `server_world.cpp`), and per-peer arrays elsewhere are sized to 16 (e.g.
   `net_enemies.cpp`'s `send_boss`). The engine was built for a party of three and its NPCs.
3. **Fan-out.** Presence is relayed to every player (`HostConfig::relay`, every guest's
   broadcast): n x n. Fine at 15, wasteful at 200, where 99 others in a town each update many
   times a second.

The server's game side isn't the limit: fields and floors are their own zones, each player's
story is their own copy, the store is per player. Those grow with players, not players squared.

**The idea: who is connected is not who a client sees** (area of interest, as MMOs do it).

- **Connection ids** become 16-bit inside the server and its net layer, so thousands are
  possible. Clients never see them; parties, trades and invites name players by a lasting
  player id (the account's), which the server mostly has.
- **View slots:** each client keeps a small set of remote slots, 15 at first (about 31 later,
  step 4), as today. The server decides who fills them: the party first, then people in the
  same place (town, field, floor), then the nearest. When someone leaves your view their slot
  is freed and given to someone else. On the wire a slot is what a peer id is now, so most
  client code stays as it is; new messages say "slot N is now player P" and "slot N is empty".
- **No blind relay:** presence goes to the server, which forwards it only to the clients that
  have that player in view, and less often for farther ones.
- **Town channels:** a town copy holds about 30-50; more copies open as needed, picked or
  switched at the town's gate (The World in the story is split into server towns anyway).
  Fields and dungeons are already a party's.

**Rough numbers at 200 players:** each client sees at most 15-30 others at about 10 updates a
second of about 40 bytes: 6-12 KB/s down per client, 1-2 MB/s up for the server. Simulation
grows with the busy fields and floors, not with players in total. First target: 100-250 players
per server process.

**Steps:**

1. **Protocol 4** (`mmo/net`, `port/net/net.cpp`): connection ids apart from view slots; slots
   keep today's one-byte layout on the wire. Done as the only version (2026-12-10): game
   protocol 4 and lobby protocol 3 everywhere, ACCEPT flags bit 0 marking a server-run session.
2. **View management** (`mmo/server`): the server picks each client's slots by the rules above
   and stops relaying presence to everyone (`relay` off for presence; the server's own
   forwarding). Parties, trades and invites move to lasting player ids (client and server).
3. **Town channels** (`mmo/server`, the client's gate): several copies of a town; choosing or
   changing channel at its gate; the lobby listing shows the server's total.
4. **More slots if the engine copes** (client): `IMOQ_MAX_REMOTES` and the per-peer arrays to
   about 31, after measuring frame time with that many players in view (towns, a shared field).
5. **Load test:** headless clients by the hundred (the web branch's Node build, or a slim
   protocol-level bot in `mmo/`), with `metrics.json` watched: tick time, bytes per second.

### Step 5: the load test (2026-12-10)

`mmo/bot` (`imoq_mmo_bot`): players at the protocol level, no game. Each bot joins as a game
does (CONNECT with build 6 and 32 ids, a kAccount keyed by its name so reruns are the same
accounts, a kInfo), stands in one town (`--town`, area 0) within `--spread` units, walks to random
spots at `--speed` units a second (300) sending kState 20 times a second, and with `--chat S`
says a line every S seconds. Every 5 s it prints how many are in, how many each sees, what each
hears (messages, kState, KB a second, chat relayed and as kSaid) and, with `--metrics FILE`, the
server's metrics.json (players, frame average and longest over the last minute, frames behind).

```
imoq_mmo --base <base> --data <tmp> --port 47930 --max-players 2000 --metrics 5 --any-content --no-websocket
imoq_mmo_bot --server 127.0.0.1:47930 --bots 500 --seconds 60 --spread 6000 --join-rate 50 --chat 30 --metrics <tmp>/metrics.json
```

**Results** (Linux release builds, server and bots on the same WSL2 machine, one town):

| Players | Frame avg | Frame most | Behind | Each sees | Each hears |
| --- | --- | --- | --- | --- | --- |
| 50 | 0.6 ms | 1.8 ms | 0 | 30 | 600 msg/s, 27 KB/s |
| 200 | 2.6 ms | 9.6 ms | 0 | 30 | 600 msg/s, 27 KB/s |
| 500 | 7.9 ms | 18 ms | 0 | 30 | 520-560 msg/s, 24 KB/s |
| 1000 | 18 ms | 157 ms | 28 | 30 | 300 msg/s (the bots' own process saturated), 22 timed out |

A frame's budget is 33 ms. 500 in one town is comfortable; 1000 needs the bots on another
machine to tell the server's limit from the bots' (the 157 ms is in the join burst, 100 a second,
each writing account and name rows).

**Found and fixed by it:**
- The view swapped slots every update in a walking crowd (24,000 view leaves in 40 s for 50
  players): players in view now rank as if 1.5 times nearer less 300 units (`STICKY_FACTOR`,
  `STICKY_UNITS`), and with walking speeds 4,100 (most of them people really passing).
- All views were recomputed in one frame every 10, each sorting every player: 114 ms frames at
  500. Now a tenth of the players each frame, and only the nearest the game can hold are picked
  (`select_nth_unstable`, `Host::slots`): 18 ms.

**Seen, for step 3:** chat in a town of 500 reaches everyone (the same place): 14 kSaid a second
per player with a line each 30 s. Town channels are what splits it.

**Who touches what:** steps 1-3 are this branch's server and net layer plus the client's
`port/net` and `port/game/net_*.cpp` (the online line: main -> online -> server -> mmo-server);
the web branch follows for the browser path (the WebSocket bridge and the lobby listing); step 4
is client work on the online line; step 5 needs the web build and this branch.

The engine server was to stay until this one matched it; it was removed on 2026-12-12.

## Decisions (2026-12-06, before milestone 4)

- **Trust: fully authoritative.** The server checks every action (hits, items, gold, trades), as it
  already does for fights; a modified client gains nothing.
- **Story: party instances.** A party's story runs in its own instance; the server reads the event
  scripts' state opcodes (flags, items, spawns, warps) and the clients play the scenes
  (milestone 7).
- **Rules: retail plus listed changes.** Retail numbers by default; each change for multiplayer
  (no pause, enemy HP by party size, ...) is listed and switchable, so the oracle stays useful.
- **Menus: nothing pauses the world.** Rather than shield a player in a menu, the field's menus that
  stop the world are replaced by an ImGui interface skinned as close to the game's as possible,
  built like Obsidian on the UI-mod Lua API but simpler. Kite keeps acting (or at least the world
  keeps going) while the player picks a skill or an item. Towns' menus (shops, NPCs) may keep the
  game's own: no enemies there. Milestone 5.

### Places step at the game's pace (30 a second)

The game runs its logic every other field in The World (`ccSys->SetFrameRate(2)`, mother.cpp
`ccSetupNewGame`): 30 steps a second, which `IMOQ_PERF_LOG` shows as `30.0 game fps`. The server
stepped its places at 60, so its enemies moved, struck and recovered twice as fast as the game's, and
conditions ran out in half their time. `imoq_world::FRAMES_PER_SECOND` is 30 now, and the server's loop,
still 60 a second for messages, steps the places at every other frame (`FRAMES_PER_STEP`), with a
snapshot every second step (15 a second, as a hosting game's). Counts taken from the game's code stay as
they are; a scene is a tick a stream frame (`boss::ticks::scene`).

### 9c4. Staff movement, tags and restart (2026-12-12)

- `teleport` and `summon` send `kMove` using the destination player's last `kState`. The client
  takes the normal town, gate and dungeon transitions as needed. The server observes the client's
  `kState` to confirm arrival. `Conn.visit` selects the destination party's dungeon instance.
- `kStaff` accompanies player introductions. `proto::untagged` strips role prefixes from
  submitted names. UI mods read `staff` in `game.players`, `game.npcs` and chat lines.
- `restart` runs `--check-start` with the same options before announcing a restart. Both `update`
  and `restart` send later status messages to the staff member who requested them.
- Two Windows clients exercised moves between town, a field and a dungeon room, movement across
  a field, a town channel change, staff tags and `/restart 8`. Tests did not cover leaving a party
  or scene, or selecting between two dungeon instances.
