# Dedicated servers

**Historical: this server is gone.** The C++ dedicated server this describes (`imoq_server`, `--server`,
hubs and instances) was removed on 2026-12-12; the server is `imoq_mmo` ([mmo-server.md](mmo-server.md),
[mmo-admins.md](mmo-admins.md)). Kept for the reasoning, the test aids' descriptions, and the messages
players' games still share with `imoq_mmo`. Its last code is commit `2916bfe`.

A design for moving the online mode's world authority off the players' games and onto servers,
as in a traditional MMO: the world's simulation (enemies, combat, loot) runs on server processes,
and the players' games show it and send what their players do. It builds on the online mode
([online.md](online.md)), whose model this replaces.

Status when it was removed: milestones 1 to 6 were built (the field owner split, a dedicated session
host, the simulation core, clients following the server, instances, and the story's fights with
Skeith). The simulation design below was chosen after two feasibility spikes (results below).

## Today: the leader's game is the server

In a field or dungeon the party leader's game owns the shared state (online.md, milestone 5):

| What | Who decides now | Code |
| --- | --- | --- |
| Enemies: spawns, AI, HP, deaths | the leader's game | `port/game/net_enemies.cpp` (the leader's side; members' "puppets") |
| Hits on enemies | the game of whoever hits, applied by the leader | `PC_NetAffect`, `take_affects` |
| Hits on players | the leader's enemies; each player's game applies them to its own Kite | same |
| Drops, boxes, loot rolls | the leader's game rolls; the winner's game adds the item | `start_roll`, `decide` (`port/net/online.cpp`) |
| Magic circles, field items (Fortune Wire, Sprite Ocarina, Fairy's Orb) | the leader's game | `net_enemies.cpp`, `net_presence.cpp` |
| Data Drain on a shared enemy | the drainer's game, the enemy's change on the leader's | `net_enemies.cpp` |
| The story: events, scenes, questions | the leader's game, played in step on every member's | `port/game/net_story.cpp` |
| Each player's save (items, levels, gold, flags) | that player's game | |

Its weaknesses all come from one engine fact: the game simulates *one party around one Kite*.

- The field runs around the leader: a member in another dungeon room runs its own enemies.
- A party is at most three (the game's party: Kite and two members).
- Hits are worked out on the hitter's game and trusted.
- The field ends when the leader leaves.

## Rejected: a server standing in for the leader

The first attempt (milestone 3 as first planned) put the headless game in the leader's place: a
hidden Kite that follows the leader, with the players as its party members. It worked, but kept
every weakness above and added some: the hidden Kite takes a party place (so two players at
most), the field still follows the leader, story areas and NPC party members had to be left out,
and the leader leaving still ends the field. The only gain was moving the enemies' CPU off the
leader's machine.

## The design: the server simulates the world

The decomp already *is* the game's rules (enemy AI, `CalcBattleDamage`, skills, conditions, drop
tables, Data Drain), so a server is still the game itself, headless and drawing nothing. What
changes is that its world isn't built around a player:

- **Nobody at the centre.** The server's own Kite is parked out of the way; objects wake by
  their distance from the nearest player (`PC_NetNearestPlayer`, which the online code already
  has for fields).
- **Players as proxies, any number.** Each player is a player-type character in the server's
  game: not a party member (no party limit) but a character with the player type, the player's
  own record (stats, equipment, conditions) and a hit box, on the target list. Enemies pick among
  them (`ccEnemy::selectTarget`, up to six) and hit them.
- **Everything worked out on the server.** A player's game sends what its player does ("skill S
  on enemy E", "item I on player P"); the server's proxy does it, with the game's own code, and
  the results go back. Enemy hits on players are the server's too. Clients play animations at
  once and take the numbers when they come.
- **Instances.** A game process holds one field, or one dungeon room (a room change is a full
  scene change: `world_man.cpp`, `ChangeScene` per room). So a server runs one process per field
  in use and per occupied dungeon room; a player taking a door is handed from one to the next,
  during the scene load every client has there anyway.
- **The field outlives its players.** No leader holds it: the instance lives while anyone is in
  it.

### What the spikes showed

Two throwaway spikes (`tools/spikes/server_simulation_spike.cpp`, kept out of the build) ran a
server with its Kite 12000 units away and three ordinary clients standing in a field as avatars:

| Question | Result |
| --- | --- |
| A field running with no player at its centre | Yes: enemies made next to the players woke and fought there |
| More players than the party holds | Yes: three non-party avatars were player-type targets; enemies chose them, and a sweep hit all three |
| Enemy hits worked out on the server | Yes: from the proxy's record (10-20, misses -1) |
| Players' plain attacks on the server | Yes: `CalcBattleDamage` from the proxy, as Kite's land (`player.cpp`, note 0x8005) |
| Skills, magic and items on the server | Yes: a skill is its own object playing its own note track (`skill.cpp`, `_ccSkillRequest`), not the caster's body animation; Saber Dance, Repth and Raining Rocks from avatars killed two Razines and a Swordmanoid in two rounds. All 144 skill files are loaded on a server |
| Enemies that wouldn't fight (Razine) | Not an avatar problem: the same Razines ignore a real Kite too when made by the spike's debug spawn; circles' ones are the real case |
| Dungeons | One room per process (above) |

What they found to fix:

- **Proxies must have the full party character layout.** Player-type code reads fields only
  `ccSpcChar` has (`CalcBattleDamage` reads `noDeathFlag`); the spike's avatars are smaller
  objects, so those reads go past them. Proxies are made as full characters, or those reads are
  patched.
- **Effects must not draw on a server.** A magic circle woke near the players and its effect's
  drawing crashed (`ccEff::Draw`, a texture packet): server mode cuts model and shadow display
  lists but not effects yet. Check that effects keep no game state in `Draw`, then cut it.
- **Records from the players' own stats.** The spike used the server Kite's; the real proxies
  take each player's (their game sends stats, class and equipment already: `PC_NetCharParam`),
  worked out as the game does (`CalcReal`).

### Clients

A player's game becomes a display of the instance it is in, as members' games already are of
the leader's (`net_enemies.cpp`: puppets from snapshots, hits sent as intents):

- **Enemies** as puppets from the server's snapshots (the existing mirror path, with the server
  as the field's owner).
- **Their own Kite's HP and conditions** from the server's proxy (today each game keeps its own).
- **Actions** as intents to the server, the animation played at once.
- **Drops and rolls** from the server (the existing loot path, with the server deciding).

## The story

Story events mix scenes with combat:

- **Scenes, questions, solo areas, the catch-up** stay as they are: the leader's events play in
  step on every member's game (`net_story.cpp`).
- **What an instance needs from the story:** which enemies and objects an area has depends on
  the story's flags. When an instance starts, the leader's game sends the flags the area reads
  (`net_story.cpp`'s catch-up already gathers story state like this).
- **Fights started by the story** (boss fights, event battles) move last: the leader's game tells
  the instance what an event spawned, and the instance owns those enemies too. Until then, event
  areas stay leader-run.

## Saves and trust

- **Server-authoritative:** enemies, HP (enemies' and players' in a field), hits, deaths,
  conditions, drops and their rolls, treasure contents, magic circles, field items and Data
  Drain results.
- **Client-authoritative (as now):** each player's save. The server decides you won an item; your
  game adds it. Your save stays yours, as online.md promises, and no accounts are needed. A
  modified game could still edit its own save; that's the price.
- **Optionally, characters kept on the server** (`--server-saves`, docs/server-scripting.md:
  Server-side saves): the server takes a player's save the first time (checked against the
  game's ranges), sends it back each time they join, and keeps their saves; the save
  screen also writes the player's memory card. A first version: saves are judged by the game's ranges, not yet by what the
  server gave.

## Server mode

A server is the headless game with `--server`. Nearly all the CPU of a running game is drawing,
so server mode (`ps2::server_mode()`, `PC_ServerMode()` for the game) draws nothing:

- GIF and VIF1 transfers are dropped (`port/ps2/dma.cpp`, `gs::gif_path`, the VIF codes in DMA
  tags too); VIF0 stays (VU0 code can be game logic). No game code reads VU1 memory back, and the
  game waits for display lists only through `sceGsSyncPath`, which the port answers itself.
- No display readout, GS parse thread, per-frame copy of GS memory, or paraLLEl-GS (`gs.cpp`,
  `gs_parallel.cpp`).
- In the game (decomp patches): no display lists for models and shadows (`ccObj::Draw` after the
  object's matrix, which is game state; `ccModel::Draw`), and no water texture scrolling
  (`water.cpp`). Whole map draws stay: some do game logic (the dungeon's doors and enemy
  path-finding map, event area 03's scene, area B8's moving hit matrix).
- EE threads are fibers on one host thread (`kernel.cpp`, every build): a switch is about 1 µs
  instead of about 46 µs.
- With no pad the game pauses itself ("P A U S E", `mother.cpp`) once in a town; headless builds
  leave that check out (`IMOQ_HEADLESS`).

Measured (Linux, idle in a town): 0.024 of a core and 39 MB per process, against about 4 cores and
113 MB for the same game drawing. What's left is the game itself: animation, collision, NPCs and
menus (`IMOQ_PROFILE=path` samples the process on Linux; `tools/profile_report.py` reads the result).

### The game's data on the server

Field layouts, enemy hit boxes, AI scripts and skill tables come from the disc, so a server needs
the owner's disc, but only a small part of it. Measured with `IMOQ_DISC_LOG` (quick start into
Mac Anu, then a field and a dungeon floor), the game read 14.7 MB of the 2.48 GB image:

| Disc files | Size | A server |
| --- | --- | --- |
| `DATA/DATA.BIN` (models, maps, enemies, scripts) | 137 MB | needs it (8.7 MB read in that run; other areas read other parts) |
| `DATA/GCMN.PRG`, the other `DATA/*.PRG`, `ICON.BIN` | 4.8 MB | needs them |
| `SLUS_202.67` and the ISO's directory | 18 MB | keep (a few tables are read from it) |
| `DATA/SNDDATA.BIN` (sound banks) | 42 MB | not with sound off in server mode |
| `STREAM`, `VOICE`, `VOICE_E`, `PSS`, `IOPRP243.IMG`, `MODULES` | 2.3 GB | never read |

`python3 tools/server_disc.py game.iso server.iso` makes a server image from a player's ISO: the
same layout, since the game reads by sector, with every unneeded file's sectors zeroed and left as
holes in a sparse file (161 MB on disk; compressed it's as small). `--sound` keeps the sound banks
(202 MB). The game reads it as it is (`--iso server.iso`).

## Milestones

1. **The field owner.** *Built.* Every "this game runs the field" check in the field code
   (`net_enemies.cpp`, the loot and enemy messages in `online.cpp`) asks for the party's field
   owner (`imoq_field_owner`, `imoq_field_owning`; `Party::owner`, sent in `kParty`) instead of
   the leader. Today the owner is always the leader: no behaviour change. Hits on the leader's
   NPC party members still go to the leader, whose game runs them.
2. **A dedicated session host.** *Built, tested on one machine (a server and guests).*
   `--server` (in `imoq.ini`: `server = true`) hosts as usual (`--port`, `--lobby`), draws
   nothing (above), logs a Kite of its own into The World from memory card file 1 (or
   `--quick-start N`), with message boxes confirming themselves, no sound and no pad needed. It
   is never a player: it sends no look, state or chat, and tells each guest it's a server
   (`kServer`), so guests leave it out of every player list; the Online window shows it as
   "(server)". The lobby lists it under `--name` (default "Server"), counting only guests, with
   seven places. Guests' board posts reach it too, and it keeps them for newcomers, so a board
   outlives its players.

   ```sh
   python3 tools/server_disc.py game.iso server.iso
   IMOQ_MEMCARD=server-card build/linux-headless-game/imoq --iso server.iso --server \
       --name "My server" --lobby dothack.online
   ```

   Still to try: guests on different machines, and the lobby listing.
3. **The simulation core.** A server process runs one field for the players in it: its Kite out
   of the way, objects woken by the nearest player, each player a full-layout proxy with their
   own record, effects not drawn. Tested with scripted clients: the server's view of the field
   (enemies, hits on proxies) is logged and compared, without the clients following it yet.
   *Built* (`port/game/server_world.cpp`), tested on Linux with three clients:
   - **Where:** the server goes where most players are (their zone is the field's keywords),
     the way a player would: the keywords' gate from a town, the dungeon's entrance, its stairs
     and its rooms; back to town when no player is in a field. One field or one dungeon room at a
     time: a dungeon's objects are listed for the whole dungeon, but only the current room's run
     (`entctrl.cpp`, `initObject`), so a room is the unit, as planned.
   - **Proxies:** each player there is a real party character (`ccSpcChar`, constructed in this
     file's static memory, below 2 GiB and through scene changes) with no body: their position
     and facing from the network, their record (level, base stats, armour, class and weapon, as
     their game reports them) worked out by the game each frame (`CalcReal`), Kite's kind of hit
     box (kept in the game's hit list, which each scene and room starts afresh) and a place on
     the target list. An avatar is the wrong object for this: the game's player-type code reads
     party character fields, which an avatar has others at.
   - **Nobody at the centre:** the server's Kite is off the target list, with no hit box and no
     hits; objects wake by the nearest player (`PC_NetNearestPlayer`), and a magic circle opens
     when a player comes within 3000 (the game's rule also wants Kite on the target list:
     `gmcircle.cpp`, `PC_NetCircleOpen`). No avatars are made on a server.
   - **Effects** don't draw on a server (`ccEff::Draw`; its position is still kept).
   - **Result:** three clients warped into a dungeon room with a circle; the circle opened for
     them, a Swordmanoid and a Chicken Hand came out and fought the three proxies, every hit
     worked out on the server from each player's record (10-32, misses -1), four minutes at a
     steady 60 fps. The clients still run their own enemies (a circle picks what it holds at
     random in each game), so the views don't match yet: that is milestone 4.
   - **Still to do:** the game's server (Δ, Θ) isn't in the players' presence, so the server
     lays a field out with its own; parties split over several places are served one place at a
     time (milestone 5: an instance each).
4. **Clients follow the server.** The server is the field's owner: clients show its enemies,
   send their players' actions as intents, and take their own HP, conditions, drops and rolls
   from it. Fields only; event areas stay leader-run.
   *Built (combat), tested on Linux with two and three clients:*
   - **Who owns a field:** the server announces where it runs one (`kServe`: area, zone, floor,
     room; on a change and every two seconds). A player standing there has the server as the
     field's owner, ahead of any party's leader, alone or in a party (`online.cpp`:
     `owner_locked`); elsewhere the party's leader stays it. The combat code works on "the
     players sharing this field" (`imoq_field_players`, `imoq_field_has`): the server's players
     there, or a party's members.
   - **Clients show the server's enemies:** the members' mirror path, unchanged: their own
     enemies go, the server's come as puppets from its snapshots, its circles open theirs, its
     drops appear in every game. Two clients saw a Swordmanoid, a Razine and a Gremlin the
     server made beside them.
   - **Hits on players:** a hit on a player's proxy goes to that player, whose game lands it on
     Kite (as a leader's on a member's): conditions included; a player knocked out gates out to
     town, as online.
   - **Hits from players:** a player's hit on a puppet goes to the server, which lands it on its
     enemy as their proxy's. The server judges the damage: no more than the player's record
     allows for that skill (the game's physical and magic formulas with the hit landing in
     full, doubled for elements: `PC_ServerHitCap`), so a client sending 9999 for a level-1
     Wavemaster lands 10. Proxies count as party members (`partyFlag`): the game drops the hits
     of party characters out of a party (`enemy.cpp`, `affectEnemy`). Kills reach every player
     there, who take the experience in their own game.
   - **Not an event area** (its fights are the story's), unless `IMOQ_SERVER_ANY_AREA=1`.
   - **Loot:** a box a player opens is rolled for by the players there, the server deciding
     (the existing path; its own Kite never rolls). Two clients: the server's box appeared in
     both games, one opened it, both chose need, the server rolled and one won the item.
   - **The game's server** (Δ, Θ: it takes part in laying a field out) is in the players'
     presence now (online build 3), and the server takes the players' before gating.
   - **Testing switches:** `IMOQ_SERVER_TEST_SPAWN=N` (a server makes N enemies beside the
     players), `IMOQ_SERVER_TEST_BOX=1` (and a treasure box), `IMOQ_TEST_AUTOHIT=1` (a client's
     Kite hits the nearest of the owner's enemies every second and a half, as a real hit goes),
     `IMOQ_TEST_OPENBOX=1` (a client opens a box within reach, a Spiral Edge in it),
     `IMOQ_TEST_AUTOLOOT=1` (a client chooses need at once), and `--debug-strong` on a server
     (enemies' hits on players do nothing).
   - **Players' HP (step 1 of HP authority):** the server keeps each player's HP on their proxy
     (`server_world.cpp`). Its enemies' hits come off it there, and still go to the player, whose
     game lands them on Kite at once (the number, the flinch, a knockout). Every other change in
     the player's game (a heal, a potion, regeneration, poison, a trap, a revival: Kite's change
     less the server's hits landed) is reported (`kHpDelta`). The server sends each player theirs
     on a change and every second (`kHp`); when it has differed from Kite's for a second with
     nothing in flight, the player's game takes it (at 0 by a hit, so the game knocks Kite out its
     own way). At 0 the proxy is down: off the target list until a change brings it back. Online
     build 4. Tested: a client dropping the server's hits (`IMOQ_TEST_IGNOREHITS=1`) was pulled
     down to 0 and knocked out; one healing itself (`IMOQ_TEST_SELFHEAL=N`) had its heals taken
     and was never corrected.
   - **Gains judged (step 2, "claims"):** each reported change says what it was (`kHpDelta`'s
     kind). The player's game knows: heals and revivals reach Kite as the game's own affects (7
     with the amount, 20), and `net_enemies.cpp` notes them as they land. The server takes a loss
     always; a heal up to their most HP, one each second and a half (as fast as a cast or a
     potion goes); a revival only while they are down; any other gain (regeneration) out of 5%
     of their most HP each five seconds. What it doesn't take, the player's game is put back
     from (`kHp`). A player's items live in their own save, so the server can't tell a potion
     they never had: that needs characters kept on the server (milestone 6). Online build 5.
     Tested: a client healing by the game's affect (`IMOQ_TEST_SELFHEAL=N`) had every heal taken;
     one raising its HP by hand (`IMOQ_TEST_FAKEHEAL=N`) had 3 of each 20 taken and its HP put
     back each time.
   - **Conditions** are kept the same way. The server's enemies' condition skills set them on
     the proxy; the player's game sends Kite's condition note (`net_actions.cpp`'s) when it
     changes and every two seconds (`kCondUp`), with what changed it when the game knows: a cure
     (affect 0x10: Antidote, Restorative) or a condition skill (0x11, 0x12). The server takes a
     new ailment, slowness or lowered stat always; a gain (a buff, regeneration, haste,
     invincibility) only with a condition skill; an ailment, slowness or lowered stat gone only
     with a cure or when the player's last report had it about to run out (proxies have no frame
     code to count ailments down; stat changes the server counts itself, `CalcReal`). It sends
     theirs back (`kCond`) and their game takes it as for HP. Online build 6. Tested: the server's
     poison reached both players; one clearing it by hand (`IMOQ_TEST_CLEARCOND=1`) was refused
     and poisoned again; one curing as an Antidote does (`IMOQ_TEST_CURE=1`) was taken; one
     raising a stat by hand (`IMOQ_TEST_FAKEBUFF=1`) was refused (`IMOQ_SERVER_TEST_POISON=1`
     poisons the players).
   - **Still to do:** a buff from a real skill isn't tested yet (no scripted cast); a player's
     items and skills (SP, what they own) stay their game's; heals and conditions a player's
     skill gives other players still come from the caster's game.
5. **Instances.** One process per field in use and per occupied dungeon room; players handed
   between them at room changes; the hub starts and stops them.
   *Built, tested on Linux with two clients:*
   - **A hub** (`--instances N`, a `--server` that runs no field itself) is the session's host
     and the lobby's listing. Its instances (`--instance`: a dedicated server joining the hub on
     127.0.0.1) run in their own folders (`instances/<n>/`, with a copy of the hub's memory card
     and their own `imoq.log`), on the hub's game data (its `--base`, `--mods` and `--assets`,
     made absolute, so their content fingerprint is the hub's; `--looks off`) and end with it (`spawn.cpp`: a job object on Windows, the
     parent's death signal on Linux). The lobby counts neither the instances nor their places.
   - **How many:** `--instances-min M` (default 1) start at once and are kept. When every one is
     busy another starts, up to N at once, so one is always ready (an instance takes a while to
     start). A spare unused for two minutes stops, down to M.
   - **Assignment** (`online.cpp`: `hub_tick`, every half second): each place a player is in, or
     their game is loading (`kHeading`), gets an instance (`kAssign`: area, zone, floor, room, the
     game's server). First a free one in the same dungeon or field, then one whose place just
     emptied there, so a party moving room to room takes theirs along (one scene change), then
     any free one. A place empty for 15 seconds is let go; the instance stays where it is.
   - **Players wait for it:** a player's game entering a field or dungeon room with a hub in the
     session holds its black loading screen (`mother.cpp`: `ccSetupGameCtrl`, before anything in
     the scene starts; `net_presence.cpp`: `PC_NetSceneHold`) until an instance runs the place,
     so its enemies are the only ones there from the start. After 15 seconds (every instance
     busy) it goes in without, the party's leader owning the place as before. Event areas don't
     wait (they're the leader's) unless the hub runs them too.
   - **An instance** goes where it was assigned as a lone server goes where its players are, a
     step as soon as it can, and announces only that place (`kServe`), from when it arrives
     rather than when its first player does. Clients take the server running their place as the
     field's owner (milestone 4); there are several now (`owner_locked` looks through them all).
   - **Peers:** a session holds 32 (`net::kMaxPeers`): the hub, 15 players
     (`net::kMaxPlayerGuests`) and up to 16 instances, in their own slots. A hub makes a random
     key each run and passes it to the instances it starts (`IMOQ_INSTANCE_KEY`); a guest that
     joins with it takes an instance slot, never a player's. Only those guests are
     servers: the host dropped anyone else's `kServer` (its `guest_filter`, since removed), and the hub matches an
     instance's name only on a keyed join. Online build 7.
   - **Result:** a hub with 2 to 4 instances, one client gating to a field, one into a dungeon
     room. Two instances were up at boot; the field took one (the client's load waited 2.0 s), the
     dungeon the other (3.7 s, from the field), and a third started as the spare. The dungeon's
     instance followed its player from room 0 to room 2 (the load waited 0.4 s). Each client
     followed its own instance's enemies and HP; when they left, the places were let go.
   - **Still to do:** not tested on Windows yet; a player arriving in a place before its instance
     (the 15 seconds ran out) has the leader's enemies until it comes, then the instance's.
6. **The story's fights on the server**, then bosses; then, optionally, server-kept characters.
   The instance runs an event area's story itself (chosen over the leader's game handing its
   event enemies over): it plays the area's script groups with the party leader's story and owns
   every enemy, event ones included; every player's game, the leader's too, follows its events as
   members follow a leader today (`net_story.cpp`); the party's leader still answers questions
   and chooses where to go. Steps:
   - **6a, a party's own place** *(built, tested on Linux)*: an event area is the party's own
     (each party has its own story), so its place carries whose story it follows (the party's
     leader, or a player alone: `AvatarState::story`, in presence, `kHeading`, `kServe`,
     `kAssign`); two parties in one event area get an instance each. The leader's game, heading
     in, sends its save's story part (`kStoryState`: the borrowed story's, online.md: the party's
     members, the towns open, the events' entries, gates, keywords, flags, statuses and barred
     areas, key items, mail and BBS states, the save extension's flags, keywords and key items, and
     the volume, so the instance runs the party's volume; about 17.7 KB) to the hub, which hands it to
     the party's instance; the instance puts it in its own save before it gates in
     (`PC_StoryStateTake`), and goes back to town first to change parties. Online build 8. Tested: two players
     alone in area 17 had an instance each, each with its player's story.
   - **6b, the leader's body** *(built, tested on Linux)*: an event opens on where Kite is (a
     marker's distance) and what he tries (`ccEvent::CheckOperate`: 9 the action button on a
     target, 10 to 17 the menus and the map). In an event area an instance runs, its Kite stands
     where the party's leader is (`stand_in_for_leader`), and the leader's game sends each action
     with what it targeted (`kOperate`: the kinds, the story id, where it stands); the instance
     tries it in its event thread's next frame, between the frame's clearing and its events'
     checks, on its own copy of the target (`PC_StoryOperateApply`). Tested: a leader's action
     presses reached the instance as action 9, and its Kite stood where the leader did.
   - **6c, the story from the instance** *(built, tested on Linux)*: in an event area a hub's
     instance runs, every player's game follows the instance's story as a member follows its
     leader (`net_story.cpp`: `source`), the party's leader too, running none of its own script
     groups there. The instance's events, the phases of its scenes' loads and its answers go to
     the players in its place (party notes, `kMember`, from the instance: `story_note`; a player
     takes those of the instance running its place); each player's load holds at phases 0, 2 and
     4 until the instance's has passed them (15 seconds for an instance on its way), and the
     events play in step, setting the flags in every player's save. The places are told early: a
     player's game says where it's going as its scene starts loading (`PC_NetSceneStart`, before
     the first phase), and an instance announces its place then too (`PC_ServerSceneStart`), so
     the events of its load reach the players. A question waits on the instance for the party
     leader's answer (their game's, sent back as they choose; auto text doesn't answer it), which
     the instance passes on to the others. Before each scene change the instance takes the
     leader's latest story, keeping events it has played that their save hasn't caught up with.
     Fixed on the way: a player outside a party threw away party notes, an instance's included.
     Tested (`--story-to 14 --warp-to 17:2:2`): the instance played events 14.3 to 14.9 through
     the field, the dungeon's entrance and room 2, and a player alone, then a party of two,
     played each after it. `IMOQ_LOG_EVENTS=1` logs every event a game plays,
     `IMOQ_LOG_PHASES=1` the phase notes.
   - **6d, event fights** *(built, tested on Linux)*: what an event makes (`ccEntryEventMng`: its
     enemies) is the instance's own, a field's enemies like any other: players' games replay the
     event, their own copies go and the instance's show as puppets (the mirror path, milestone 4),
     and the instance's checks of them (an enemy there or gone) move its story on. A Data Drain on
     a puppet goes to the instance, as a member's to its leader. Tested (`--story-to 14`, area 17's
     floor 2 room 2): after event 14.9 the instance made the Data Bug, the player broke its
     protection and drained it (`IMOQ_TEST_DRAIN=1`: a client drains an owner's enemy whose
     protection is broken), the instance's drained Headhunter died to the player's hits, and the
     instance played 14.10, the chapter's end, which the player followed. `--debug-strong` on a
     server leaves players' hits uncut too (testing).
   - **6d, bosses** *(built, tested on Linux with Skeith)*: a boss (the Phases: `ccBossEntryStart`,
     a thread of its own, `boss01` to `kyvia04`) runs on the instance. Each player's game runs its
     own copy (the event that starts it plays there too), which shows the fight: its HP and place
     follow the instance's (`kBossState`, `kBossPos`, a few times a second, by the boss's own
     number, `kBossId`), its own hits don't land (the instance's boss's come as hits do), and
     Kite's hits and drains on it go to the instance's. Getting there took more: an event area's
     place names the area itself (zone: its number, negative), since a story's way in (a special
     room's door) keeps the keywords of where it was taken from; an instance goes to the players'
     server's town before gating (a field's story checks which town it was reached from), and
     straight into an event area no gate goes to, as the story's door does; the hub hands a place
     to the instance already running that party's story; waits on the network count real time;
     a server whose game leaves The World (a volume's end) ends, and the hub starts another.
     Fixed on the way: event command 0x2D's character read back with the wrong cast on PC (a crash
     at event 30.18: `gmetc.cpp`), and Skeith's magic attack when no party member is a target
     (`boss01.cpp`). Tested: `IMOQ_STORY_TO=30.17 IMOQ_WARP_SPECIAL=1 --warp-to 27:4:2` (with
     `IMOQ_FAST=1`): the instance played events 30.17 to 30.21 through area 27 and into area 1,
     the player following each; Skeith started on both; the player's hits went to the
     instance's, a tenth landing under his rule (30,000 to 27,003), the Data Drain lifted it
     (`IMOQ_TEST_DRAIN=1` drains a boss after ten hits) and the hits that followed killed him; the
     instance played 30.22, which the player followed.
     Since: the attacks a boss aims at the party (its members, not the target list) reach the
     instance's Kite, who stands in for the party's leader, and a hit on him is the leader's
     (`boss_stand_in`, `PC_ServerHit`); a boss holding the party (stop and go, each frame while it
     does) is passed on once; a server's menus close after two seconds, since nobody answers them
     (Skeith's own Data Drain opens one and waits); a server whose game leaves The World ends only
     once its players have left its place (they replay its last events: the ending) or after a
     minute. On the online branch: losing a story boss's fight is the game over again, not a gate
     out; on main: the last chapter's ending cutscene no longer crashes (`strdemo.cpp`).
   **The tutorial on an instance** (group 3, the first field): its lessons are the player's (the
   camera with L1/R1, the stick and R2, the menu lessons, the fight), each an event step waiting on
   the pad. The instance waits at each until the party leader's game says they've done it
   (`kStoryStep`: the event and the step's number in it; `net_story.cpp`, hooks in `evmng.cpp`
   0x25-0x27, 0x96, 0x99), and its players' proxies and circles follow what the story wants for
   Kite on the target list (MenuBan takes him off, MenuClr and 0x42 put him back), so the
   lesson's Goblin stays in its circle until the fight lesson. Before, the circle opened by
   distance and the Goblin killed the player at once. Tested with `IMOQ_STORY_UNDO=3` (a later
   save's story from group 3 on undone) and `--warp-to 14`: through the camera lessons and the
   fight.
   **Event areas run on instances by default** now (a hub's: `IMOQ_SERVER_EVENT_AREAS=0` leaves
   them to the party's leader, as online); a server on its own still leaves them to the leader
   unless `IMOQ_SERVER_ANY_AREA=1` (testing). Tested: the route to Skeith and his fight with no
   switch set: the instance played 30.17 to 30.22, the player followed each, drained and killed
   Skeith through the mirror, and went on to the volume's end and the desktop.
   Test switches for late story steps: `--story-to G.K`, `IMOQ_STORY_MAP=G` (a group's events:
   place, phase, boss entries), `IMOQ_WARP_SPECIAL=1` (the warp goes on through an event area's
   special room), `IMOQ_FAST=1` (fields as fast as the game takes them).

`IMOQ_AUTO_PARTY` (`lead`: invite every other player once their look has come; `join`: accept the
first invitation) forms parties in scripted multi-game test runs.

## Open questions

- Hosting: who runs servers, where, and how many instances a machine holds. Idle a process is
  about 2-3% of a core; in a fight it does more (measure in milestone 3).
- Every server needs data from the owner's disc (about 160 MB): fine for private servers, a limit
  for a public one.
- Whether towns move to a server too, or stay with session hosts.
- Latency: hits worked out on the server arrive a round trip later. Clients show the animation at
  once and the numbers when they come; how that feels needs testing.
