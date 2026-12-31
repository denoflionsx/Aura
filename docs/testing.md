# Testing Aura

Keep each run in its own directory. Copy any memory card you need and set `IMOQ_MEMCARD` to the copy. A run can write settings and logs beside the executable, so use a separate copy for tests that restart the game or change settings.

## Builds and self-tests

Development builds enable `IMOQ_TEST_SWITCHES` by default. The packager disables test variables,
debug options, Warp and Save anywhere. For a test package, pass `--test-switches` with a separate
`--build-dir`. Use `--drain-anything` to skip Protect Break or `--debug-items` for condition cards and Banes.

Use a fresh build directory for each [preset](building.md#native-builds). The runtime tests run with `IMOQ_BUILD_GAME=OFF`. They need no game data.

```sh
cmake --preset linux-headless
cmake --build --preset linux-headless
ctest --preset linux-headless
cargo test --manifest-path mmo/Cargo.toml --workspace --locked
cargo test --manifest-path studio/Cargo.toml --workspace --locked
```

GitHub Actions runs these on every push to main or online and on every pull request (`.github/workflows/ci.yml`: the runtime tests, a Linux game build without movies or paraLLEl-GS, and Studio's tests). On online, `mmo.yml` also runs the mmo server's tests. Nothing that needs game data runs there. Run the corresponding Windows or ARM64 presets as well. See [cross-testing with QEMU](building.md#tests). Use `--ui-mods-selftest` on a game build to exercise Lua and drawing.

ctest's `lang_strings` checks that `lang/` lists every translatable string and that each id has one English; and that `lang/french`, `german`, `italian` and `spanish` translate each one in a form that fits; after adding or changing a `TR`/`TRG` string, run `python3 tools/gen_lang.py` and update those four ([translations](translations.md)).

## Running the game unattended

From the repository root, set `IMOQ_BASE` to the absolute path of your four-disc `base.zip`.

```sh
cmake --preset linux-headless -B build/play -DIMOQ_BUILD_GAME=ON -DIMOQ_FFMPEG=OFF
cmake --build build/play
game="$PWD/build/play/imoq"
run=$(mktemp -d)
(
    cd "$run" || exit 1
    export IMOQ_MEMCARD="$run/memcard" IMOQ_DUMP_FRAME=1000 IMOQ_DUMP_EVERY=1000
    timeout 600 "$game" --base "$IMOQ_BASE" --no-mods --gs-backend builtin --deterministic --frames 4000 --trace trace.txt >game.txt 2>&1
)
python3 tools/contact_sheet.py "$run" 4 4 "$run/frames.png"
```

Compare the trace and images with a reference built from the same game data, movie support and input. Check the log for unexpected skips. `--deterministic` fixes the classic timestep. Test the dynamic timestep separately with `--sim-fps N`. For an SDL run without a window, unset `DISPLAY` and `WAYLAND_DISPLAY` and set `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`.

## Sanitizers

```sh
cmake --preset linux-headless -B build/sanitize -DIMOQ_BUILD_GAME=ON -DIMOQ_FFMPEG=OFF -DIMOQ_SANITIZE=address,undefined
cmake --build build/sanitize
sh tools/sanitizers/run.sh build/sanitize/imoq --base "$IMOQ_BASE" --no-mods --deterministic --frames 4000
```

The wrapper enables a heap check at every swap and stops on the first undefined operation. The game allocator marks free blocks for AddressSanitizer. On Linux, ASan may warn about incomplete support for `makecontext` and `swapcontext`. Inspect the reported access and stack.

## Reaching a scene

See [the environment reference](environment.md) for more switches.

| How | Where it gets you |
|---|---|
| `--quick-start [N]` | Skips the title, loads memory card file N (1 by default) and logs into The World (a town). Without a session it stops at The World's sign-in on the desktop for someone to click through: an unattended run adds `--host --port <spare> --name <Test>` (or `--join`). |
| `--warp-to A[:F[:R]]` | From the town: event area A (17 is a field), floor F of its dungeon, room R. Takes a minute or so of frames; with `--quick-start`. |
| `IMOQ_TEST_STREAM=N` | Play cutscene stream N on the way into the first place (with `--quick-start 1 --host --port <spare>`): its place in `strtbl.cpp`'s `streamTbl`, the number beside each movie in `MediaTbl.cpp`. |
| `IMOQ_TEST_KEYS=T@2000,Return@2060` | Press each key (SDL's name) at that frame, let go 3 frames on, whatever window has the keyboard. The log says whether the overlay took itself to be typing. |
| `IMOQ_LOG_QUESTS=1` | Logs `game.quests` (`[quests]`: each open quest and its tasks) whenever it changes, with no mod reading it. |
| `IMOQ_LOG_TRADERS=1` | Logs `game.town_traders` (`[traders]`: who's in town, what they offer, `+` what the bag could pay for) when it changes, with no mod reading it. |
| `IMOQ_TEST_QUEST_SAVES=FILE` | Once a character is loaded, the quests of every save FILE lists (a line each: `.../volN_gGGG/dhdata01`, the runner's story saves), logged after `[quests] SAVE`, up to `every save done`. A UI mod must be on; `--quick-start 1 --frames 60` is enough. |
| `IMOQ_TEST_MENU=N:T[:S]` | After N frames in a town or field, open menu T. Examples include the save menu (53), deposit (54) and withdrawal (55). Give party member S (1 or 2) for a trade (48) or present (50). |
| `IMOQ_NET_LOCAL=1` | The game's network socket is for this machine only (127.0.0.1). Use it in every test with all its games and servers on one machine, with `--bind 127.0.0.1` on `imoq_mmo` and `imoq_mmo_lobby`: Windows makes firewall rules for each copy of a program that listens on the network. No one else can join, and a lobby or server elsewhere can't be reached. |
| `IMOQ_TEST_PUBLIC_LOBBY=ADDR` | Takes that lobby (as `--lobby` names it) for the public one, whose servers the Discord status may name. Without it, a server joined through a local lobby shows as "online". |
| `IMOQ_TEST_AUTOSAVE=N` | N ticks into the first town or field, an autosave as if Kite had just changed place (both ways if the setting is off). The save needs the four-volume save folder on the card (`BASLUS-20564DOTHACK`). `IMOQ_AUTOSAVE_TRACE=1` logs each of its steps with the time since it began. |
| `IMOQ_TEST_GATE=A,B,C[,S]` | Once Kite is free in a town, the Chaos Gate to keyword ids A, B, C: an ordinary keyword field (`0,13,26` is field 13026), where `--warp-to` goes to event areas. With S, on server S (0-4): Kite goes to that server's town first. |
| (request 65: `trade_request`) | Two games on Windows: one hosting with `IMOQ_TEST_PARTY=lead`, a probe mod and `IMOQ_TEST_CLICK=200,200,2400,600,4`, the other joined with `IMOQ_TEST_PARTY=1`, both in town. The probe logs `menu.can("trade_request")` for the first player (`not in the party`, `not here` until their character comes, then true) and asks at each click: `asking player 1 for their list`, then the answer `accepted=true` and the menu `trade/main`; later clicks `busy`. |
| (versions at the handshake) | `cargo test -p imoq_net another_commit_is_refused_with_both_named` and `a_different_build_is_refused` in mmo/. Live on Windows: a server built from one commit (`imoq_mmo.exe`, copied aside before committing) and a game built after the commit joined to it (`--join 127.0.0.1:P`): the game's log says `the host refused: different game version: the server runs <old>, yours is <new>`. A game from before online build 8 shows `different game version: update the game`. The same commit joins. |
| (request 66 follow-up: rolls numbered again) | As below, with `IMOQ_TEST_LOOT=600 IMOQ_TEST_LOOT_WRAP=2` on the host (numbering starts again at 1 after 2 rolls, as an mmo server's next field or dungeon does). The guest's log: `loot roll 1`, `loot roll 2`, then `loot roll 1 answered` again. |
| (mods' savedata on an mmo server) | A test folder with imoq.exe, imoq_mmo.exe and a server base (`server.bat`: `--base server_base.zip --data data --port 47913 --no-websocket`); a probe mod with `on("save_loaded")` that logs `savedata.n` and adds 1, and an empty `on("frame")` (a mod that draws nothing gets no events). Two quick-start joins (`--join 127.0.0.1:47913`, `IMOQ_MEMCARD` a card): the second logs `UI mods' data for this character loaded (...ui-settings/characters/127.0.0.1_47913_slot1.json)` and `loaded n = ` the first run's. |
| (request 66: `game.loot_auto`) | Two games on Windows in a party: the host with `IMOQ_TEST_PARTY=1 IMOQ_TEST_GATE=0,13,28 IMOQ_TEST_LOOT=1200`, the guest joined with `IMOQ_TEST_PARTY=1` and a probe mod that calls `game.loot_auto("greed")` as it loads and never clicks. The guest's log: `loot roll 1 answered greed (game.loot_auto)`, then the roll decided. |
| `IMOQ_TEST_CLICK=X,Y,START,GAP,N` | N left clicks on the overlay at X, Y (window pixels), from frame START, GAP frames apart (over 20; more after a `;`, in the order they start): for what a UI mod only does on the player's click (`menu.act`), with no one at the window. A probe with one big `ui.invisible_button` there does the next step of its list at each click. |
| `IMOQ_TEST_ORDER=N` | With `IMOQ_TEST_GATE=0,13,28 IMOQ_TEST_FIGHT=1` (a field with portals: the tutorial field 0,13,26 has none after the tutorial; add `--host --port P`): in the first fight each party member is given chat order N, as the chat menu gives it (0 Skills!, 13 Attack!, 14 Magic!: the game takes them only in a fight). Each fight's start and end is logged with each member's skill use (`skillMask`). `IMOQ_TEST_ORDER_ADD=1,2` first puts those cast members in the party in town (cast ids: 1 Mia, 2 Orca), for a card with Kite alone. With `party-orders = original` in imoq.ini later fights start at 0; by default they start at the order's (3 for Skills!). |
| `IMOQ_TEST_SPRING=1` | With `IMOQ_TEST_GATE=0,13,28` (a desert with a Spring of Myst; add `--host --port P`, as any offline run): Kite is put beside the spring, its menu opened, and OK pressed every two seconds, so the first piece of his equipment goes in and Monsieur's whole scene plays (about 2,000 frames). Each step is logged. `=2`: Kite stands beside its copy past the field's edges (the server's wrapped distance). |
| `IMOQ_TEST_TRAP=1` | In a field or dungeon, the first Risky Treasure there is opened beside Kite and his HP logged for 10 seconds; every box's hit on Kite logs `[combat] a box's trap on Kite: affect T, N`. On an mmo server, make the box with the console's `chest 1 explosion` (player 1). `=2`: offline, the game leaves an exploding one in front of Kite first. Both give 1 damage: the explosion is skill 1 (ATTACK, atk 0) from a box with no attack (common.cpp CalcBattleDamage). `=3`: a Fortune Wire is used on the box from outside the menu while the action button is mashed: "Disarmed trap", then one item, from the disarmed box. 4 gives Kite five wires and presses the action bar's slot again and again (5: each press a mod's `menu.act`): one wire for each trapped box in reach, by the log's `a Fortune Wire on` lines. |
| `IMOQ_TEST_MAP_PORTALS=1` | Every 300 map draws, a dungeon map's portal count: `IMOQ_TEST_MAP_PORTALS: the dungeon map shows N portal(s)`. Portals the mmo server says are cleared aren't drawn (`PC_NetCircleUsedAt`), loaded room or not; the floors runner test ends with 0. |
| `IMOQ_TEST_CIRCLE_USED=1` | The first magic circle the game asks about is taken as cleared on an mmo server (kLoot 6, 2), so a run alone shows one go: the log says `IMOQ_TEST_CIRCLE_USED: the circle at X Y taken away`, once, and 600 frames on `... back` and `the server's portal at X Y is back: its circle made again` (kLoot 6, 3), the circle there again. The server side is `cargo test -p imoq_mmo` (`cleared_portals_told_to_arriving_players`: told as players arrive, and when it is back). |
| (locked items) | `--ui-mods-selftest` checks `menu.protect` and `menu.can("discard")` on a locked item. Live: the spring run above with a mod that calls `menu.protect` on Kite's equipment: the log says `[menu] item ... is locked by a UI mod: refused` at each OK, and the item stays. |
| (mmo-server: Protect Break, food, spring, AI skills) | `cargo test -p imoq_mmo` in mmo/ (`grunty_food_and_the_spring_are_sources`, the AI member hits in `the_server_keeps_sp_and_wants_skills_paid_for`). Live: a fresh `imoq_mmo` and a joined game with `IMOQ_TEST_GATE=0,13,26 IMOQ_TEST_AUTOHIT=1 IMOQ_TEST_DRAIN=1`: the game logs `the server broke enemy N's protection: shown` and the server takes each drain. With `IMOQ_TEST_GATE=0,13,28 IMOQ_TEST_SPRING=1` instead, the server logs `spring took ... counted`. |
| `IMOQ_TEST_DOWN=1` | On an mmo server's field, the first time one of its enemies comes within 800 of Kite he takes a hit of all his HP, once, so his AI party members fight on alone. Server side: `cargo test -p imoq_mmo enemies_choose_ai_party_members_too`. Live: a fresh `imoq_mmo` and a joined game (quick-start 1) with `IMOQ_TEST_GATE=0,13,28 IMOQ_TEST_PARTY_ADD=1 IMOQ_TEST_FIGHT=1 IMOQ_TEST_DOWN=1`: the server logs `player 1's AI party member (slot N, ...) is here` for each, then `player 1 is down`; the game logs `IMOQ_TEST_DOWN: ... Kite goes down`, then `the server's enemy N: affect 1 (...) on` an AI member, again and again. |
| `IMOQ_TEST_BBS_READ=1` | When The World's top page checks the board for NEW, every post the board lists is read first, as opening each would, and the log says what's left: `[bbs] IMOQ_TEST_BBS_READ: 64 posts listed, 0 unread: NEW off (the changelog's N posts: M unread, ...)`. To reach the top page: `--quick-start 1 --host --port 47950` with a test mod (`IMOQ_UI_MOD`, `IMOQ_TEST_UI_CLICKS=1`) that calls `menu.act("log_out")` once in town. |
| `IMOQ_TEST_GATE_AGAIN=N` | With `IMOQ_TEST_GATE`: back in a town (a wipe's gate out), the same gate again, up to N times. Downed and back at once on an mmo server: a fresh `imoq_mmo` and a joined game (quick-start 1) with `IMOQ_TEST_GATE=0,13,28 IMOQ_TEST_FIGHT=1 IMOQ_TEST_DOWN=1 IMOQ_TEST_GATE_AGAIN=1`: the server logs `player 1 is down`, then on the return `N cleared spot(s) ready again: nobody was here`, and no `portal(s) cleared` for them. Server side: `cargo test -p imoq_mmo a_field_nobody_was_in_has_its_cleared_portals_back`. |
| `IMOQ_TEST_DOWN_MEMBER=1` | Once in a fight, party member 2 takes a hit of all his HP, so he goes down the game's own way (with `IMOQ_TEST_PARTY_ADD=1`: the quick-start save has no party). For revivals: a test mod (with `IMOQ_TEST_UI_CLICKS=1`) then calls `menu.act("use_item", { category = 10, id = 5 })` (Resurrect) with no target once the fight is over, and he's back. |
| `IMOQ_TEST_UI_CLICKS=1` | A UI mod's menu actions (`menu.act`, `ui.set_clipboard`...) count as the player's click, so a test mod can act without one. |
| `IMOQ_TEST_INTO_DUNGEON=1` | With `IMOQ_TEST_GATE`: once Kite is free in the keyword field, into its first dungeon. |
| `IMOQ_TEST_DUNGEON_HOPS=F:R,...` | In a dungeon, every 20 s to the next floor F, room R (R -1: as the stairs leave Kite). |
| `IMOQ_TEST_DUNGEON_HOPS_S=N` | Seconds between those hops (default 20), for a room's fight to play out. |
| (a game and its server) | `tools/test_pair.sh FOLDER` builds the Windows game and server and copies both to FOLDER; `--check FOLDER` fails unless both carry the same commit. A session refuses two that differ (`different game version`), and every commit changes them: never copy one alone. |
| (the randomizer API) | `cargo test -p imoq_mmo randomizer` in mmo/. Live: `randomizer-api = 47371` in a hosting game's `imoq.ini`, and a client with Python's `websockets` (docs/randomizer-api.md) that says `hello`, then `bind` once the save is `unbound`. The question comes on the desktop before the login: answer it with a `--replay-input` file that presses Down three times and Cross (frame 1600 on: the client needs a few seconds). After Play without it, it comes in town. `IMOQ_TEST_AUTOSAVE=560` then saves the binding: started again with that file, the client gets `bound` and `state`, and one with another seed `other` and no more. Then `give` one of each gift: `[randomizer] gift N` in the game's log for each, in order; in a field the server must log `gained item ... from the randomizer`, never `taken back`. Saved and loaded again, `applied` is what it was, and giving the same numbers again gives nothing. Then `rules` with each part (`[randomizer] rules:` in the game's log); saved, and hosted again with no client, the Chaos Gate, Party and Key Items menus show only what they opened. Open those menus with triangle (pad `1000`): through `IMOQ_TEST_MENU` an invite leaves the screen black and a Ryu Book's page is noise. Then `stock`, with a save whose story allows menus (vol1_g19): `IMOQ_TEST_STAND=2650,-2450,270` with Cross is Mac Anu's weapon shop, `IMOQ_TEST_STAND=-420,-5760,330,300` a town trader (another one each run), and `IMOQ_TEST_MENU=900:48:1` with Mia invited is her trade. Each one taken logs `[randomizer] bought: ID` or `traded for: ID`, once; Kite gets no item, and it's gone from the list. Saved and loaded again, hosted or offline, it stays gone, and the same `stock` sent again doesn't bring it back. `start.members`: each one set logs `[randomizer] member N: level ...`. Bind at the desktop, and in a town with one of them in the party (they change on screen); saved and loaded again it stays, and isn't done twice. |
| (hosting through a server) | A folder with `imoq.exe` and `imoq_mmo.exe` (every host needs it): the runner with `--game-args="--host --port P --lobby none"` plays a story group or side quest hosted this way. The log says `[host] the server is starting` and `the server runs our story now`; `hosting/server.log` must have no `taken back` for a quest's reward. Two games: a second one with `--join 127.0.0.1 --port P`. Killing the host's game must stop its server. `IMOQ_TEST_HOST_AT=N` presses Host a game (F4) N frames in: `[test] host a game: started` in a town, `no` in a field; `IMOQ_TEST_ALONE=1` with it goes past the sign-in offline. A full session: `imoq_mmo_bot --bots 16 --content ID` (the `--content-id` on the server's command line; the 16th is told `the session is full`). |
| (a member's load and the leader's) | A fresh `imoq_mmo`; a member with `IMOQ_TEST_PARTY=1`; a leader with `IMOQ_TEST_PARTY=lead IMOQ_TEST_GATE=0,13,28 IMOQ_TEST_INTO_DUNGEON=1 IMOQ_TEST_UI_CLICKS=1`, `--debug-items` and a test mod that calls `menu.act("use_item", { category = 13, id = 1 })` in the dungeon. The server logs both back in the field within a second or two. `the leader hasn't come past phase N here` in the member's log means its load waited 15 s on a black screen for word the leader had already sent. |
| `IMOQ_TEST_FOLLOW_IN_BATTLE=1` | A party member follows the leader into the dungeon and between floors even in a fight. With `IMOQ_TEST_PARTY=lead` on one guest of a dedicated server (it invites the first player, as a host would) and `IMOQ_TEST_PARTY=1` on the other: a party on the mmo server. `IMOQ_TEST_GATE` waits for the party and takes it along. |
| `IMOQ_TEST_KEEP_UP=1` | A party member in a dungeon walks through the doors to the leader's room whenever it is in another one of the floor. A dungeon's scenes play only in the leader's room: without this a test member stays at the entrance and takes them flags only (`its moment has passed`). |
| `IMOQ_TEST_DUNGEONTOUR=A,B,C;...` | From a town, to each keyword field and into its first dungeon, logging each layout the game makes (`[dungeon]` lines), then back to the town for the next. With `--quick-start 1 --host --port 47950 --debug-auto-text`. `cargo run -p imoq_world --example dungeon_dump -- <base> <server> <volume> A,B,C ...` prints the mmo server's layouts for the same keywords, and `tools/mmo_dungeon_check.py GAME_LOG DUMP` compares the two. The game's server and volume come from the save (quick-start 1: server 3, volume 4). |
| `IMOQ_TEST_GEAR=1` | Once Kite is in The World, he wears the best gear his level and class allow (per slot, the highest "Lv." at or below his level). For the story runner's saves, which reach the end with the first gear. |
| `IMOQ_TEST_FIELDDUMP=FILE` | When a keyword field is laid out, writes what the field generator did as JSON (port/game/fieldgen_dump.cpp): its state after each stage, the magic circle spots, the start point, the dungeon entrance, the heightmap, the occupied chips and each object's food points. The mmo-server's `imoq_world` test `the_layout_matches_the_games_dump` compares its own layout with one (`IMOQ_MMO_FIELDDUMP`). Don't commit the dumps. |
| `IMOQ_TEST_GOTO=X_Y,X_Y,...` | On a field run by the mmo-server: once the owner's enemies first come, Kite stands 1000 east of each spot in turn for 20 seconds (a Magic Portal's, to open it; the draw window, and with it the near objects' walls, moves too); `IMOQ_TEST_AUTOHIT` meanwhile hits only what is in reach. Underscores inside a spot, since a .bat splits arguments on commas. |
| `IMOQ_TEST_HITDUMP=FILE` | Every 300 frames, writes every hit model the game has entered (each placed object's walls and floors: translation, mesh, the attributes its loader gave each triangle) and sampled answers around Kite (ground for enemies and players, a wall ray, a sphere push) as JSON (port/game/fieldgen_dump.cpp). With `IMOQ_TEST_GOTO` touring the field, the mmo-server's test `the_hits_match_the_games_dump` compares (`IMOQ_MMO_HITDUMP` and the same run's `IMOQ_MMO_FIELDDUMP`). Don't commit the dumps. |
| `IMOQ_TEST_WEAPON=MODEL` | With `IMOQ_TEST_GEAR=1`: the first of his class's weapons with that model (`cw2hsw00_3`, the file's name under `equip/`), for looking at weapon mods, or a mod's added weapon by its `id` (`weapons.json`). The class is `IMOQ_TEST_CLASS`'s. |
| `IMOQ_TEST_WEAPON_VIEW=A,B,...` | In a place with 3D (a field, a town), each of these weapon models (`cw1hsw00,cwdhkn01_3`: files under `equip/`, a mod's in its place) is drawn alone, always in the same pose, light and scale, and saved to `weapon_NAME.bmp`: front, back, side and handle, 1024 pixels each. A run without the mod gives the originals to compare with. Vulkan only (port/game/heads.cpp). |
| `IMOQ_TEST_SHOP=N` | N frames into a town, Kite is put beside the weapon shop's merchant and its menu opened (Talk, Buy, Sell); back where he was once it's closed. With `IMOQ_TEST_UI_CLICKS=1` a test mod goes on: `menu.choose(2)`, `game.shop.items`, `menu.act("buy", item)`. |
| (added weapons) | `IMOQ_TEST_ALONE=1`, a mod with a `weapons.json`, a card whose story allows menus. Buy and wear one (`IMOQ_TEST_SHOP`), save (`IMOQ_TEST_AUTOSAVE`), then `--quick-start` that file with the mods in another order, without the mod ("Missing weapon", can't be put on; save again), and with it back. Online: `imoq_mmo --bind 127.0.0.1 --mods DIR` and players with the same mods; `give N Moonlit Fangs 2` at the console, reconnect, then a server on a copy of that data without `--mods` ("Missing weapon", nothing taken). |
| `IMOQ_TEST_SERVER_MODS=1` | A server's mods are taken without asking. A fresh `imoq_mmo --bind 127.0.0.1 --mods DIR` and a player without DIR (`IMOQ_NET_LOCAL=1`, `--join`): the first log ends with `[mods] starting again with the server's mods`, the second (`imoq.log`: the restarted game has no console) has the server's `online content` and joins. The next ordinary start has the player's own mods. `net_test` sends an archive over losses, and `--ui-mods-selftest` checks that bad ones are refused. |
| (two players with one weapon) | Two games in a town on one server, both from the same save, one with a test mod that keeps changing weapons (`menu.act("equip", ...)`, `IMOQ_TEST_UI_CLICKS=1`): no crash as the shared weapon's file is let go. A trade between two needs different bodies (`IMOQ_TEST_BODY=1` and `=2`): with the same one, a party member isn't there to trade with. |
| `IMOQ_TEST_FIGHT=1` | Offline, Kite tours the field's magic circles and fights what comes out (hits the nearest enemy every 45 frames with an ordinary hit, stepping beside it when out of reach), for recording enemies (port/game/oracle.cpp). Pair with `IMOQ_TEST_HP=9999` and `IMOQ_TEST_GEAR=1`. |
| `IMOQ_ORACLE_THINK=1` | With `IMOQ_ORACLE=FILE`, also writes a "think" record per enemy tick: the enemy before, after `think` and after its animation, the players and enemies it saw, the tick's and the step's `ccRand` draws, its hits, casts and SP paid, and `pw` (the lead player's world position: records are relative to the player). Also a "spell" record per spell begun (`_ccSkillRequest`) and an "aff" record per `EntryAffect` by an enemy (who, on whom, which kind). The mmo-server's `imoq_oracle diff --base DIR FILE` replays the ticks in Rust (every race) and runs each enemy spell again over the recorded frames, comparing whom it touched, when and how. Records grow by about 6 MB a minute; don't commit them. |
| `IMOQ_TEST_KINDS=a,b,c` | Offline, the next field holds these enemy kinds (0-302) instead of its own three (entctrl.cpp `ccRegisterEnemyList`). |
| `IMOQ_TEST_SPAWN=1` | With `IMOQ_TEST_FIGHT=1`, every 600 frames while fewer than 4 enemies are near, a group of the field's next kind appears 900 in front of Kite (port/game/oracle.cpp), so chosen kinds can be recorded without waiting for portals. |
| `IMOQ_TEST_CAST=a,b,c` | With `IMOQ_TEST_FIGHT=1`, every other swing is instead the next of those condition skills on the enemy (sure to take: `ccSkillModifyCondition` with its success flag), for recording enemies under conditions (mmo-server 4g). |
| `IMOQ_TEST_FULL_FIGHTS=1` | The debug build's hits on a boss deal what they deal instead of the maximum (the party still can't be hurt), so an offline fight under `IMOQ_LOG_BOSS=1` runs its course; field enemies still fall at once. With the runner's `--play-streams`, `IMOQ_LOG_BOSS` also logs each scene's play time (`[stream] CODE played MS`). (mmo-server gap 6, 8h) |
| `IMOQ_MMO_TEST_BOSS_HIT=N` | On `imoq_mmo`, with `IMOQ_MMO_TEST_MERCY=1`: a hit that lands on a boss does N instead of 9999, so its fight runs its course (500: about a minute). `IMOQ_MMO_TEST_DRAIN_AFTER=TICKS` also holds its Data Drain back (3600: a minute). |
| `IMOQ_TEST_DRAIN_AFTER=N` | The test hook's `data_drain` refuses until the enemy has been drainable N frames, so an offline boss fight under `IMOQ_LOG_BOSS=1` shows its whole pattern before the runner ends it (mmo-server gap 6: measuring the timings the server estimates). |
| `IMOQ_TEST_FAKEBUFF=1`, `IMOQ_TEST_CLEARCOND=1`, `IMOQ_TEST_CURE=1` | Under a server's condition authority (`kCond`), every five seconds: raise Kite's attack by hand with no skill, clear his poison by hand, or cure him as an Antidote does. The server should refuse the first two (its log says why) and take the cure; his game then takes the server's conditions back. |
| `IMOQ_TEST_SAY=N:LINE\|N:LINE` | Send each chat line N seconds after entering The World online. To test a move, give Kite the `gm` role at the server console and send `75:/summon Elk`. Check the client log for `[move]` and the server's arrival message. In a batch file use `set "IMOQ_TEST_SAY=..."`. |
| `IMOQ_TEST_SCENE=1` | On a server's field, 300 frames in, a scene starts as the story's do (`MenuBan`: the party's conditions set aside), and 300 later it ends. With `IMOQ_TEST_USE=177,0,1` (a Speed Charm's haste on Kite, once) and a fresh `imoq_mmo`: the server must not log `haste no skill gave, not taken`, nor the game `taking the server's`. `IMOQ_TEST_SPRING=1` instead tests the same through a spring's menu. |
| (menus over the running world) | A fresh `imoq_mmo` and joined games with `IMOQ_TEST_GATE=0,13,31` (enemies by the start) and `IMOQ_INPUT` (`triangle`, `cross`, `cross`: Kite's skill targets). Screenshots show the enemies moving behind the menu; a second game with `IMOQ_TEST_AUTOHIT=1` kills the listed ones ("No target in range."). `IMOQ_TEST_SCENE=2`: a scene seems to start 900 frames in, behind the open menu: the log says `the world stops until it closes`, and it goes on once closed. The trap: `IMOQ_TEST_OPENBOX=2` and the console's `chest 1 explosion`; the log has `[party] Set off trap!`. With `IMOQ_TEST_ALONE=1` menus still stop the world. |
| `IMOQ_TEST_WATCH=1` | Any run, any player: the log says `[watch] FAULT` when, for a few seconds with nothing on, the world sleeps with nothing to wake it, the picture stays covered or dimmed, Kite is held or a message box is left (`over:` when it ends), and for each menu how many frames the world ran in or was held. Gate Hacking's scene loading (menu 62) is reported too: that one ends by itself. |
| `IMOQ_TEST_PLAYER=SEED[:1]` | With the watch: an automatic player presses the pad through every menu, page and row it hasn't tried yet, and leaves (`:1`: opens the next at once). It cancels Log Out, Reset and Aura Settings. `IMOQ_TEST_OBJECTS=1[:MASK]` also puts Kite beside each thing here to use and presses Action. |
| `IMOQ_TEST_MEANWHILE=WHAT[:EVERY]` | Behind the open menu: `down`, `sleep`, `scene`, `gate`, `member` (one leaves) or `target` (a Data Drain's goes as it begins: no crash, the menu closes). |
| `IMOQ_TEST_TWO_JOIN=A,B` | Two cast members join on one frame in town: the log has both in the party, in places 1 and 2. |
| `IMOQ_TEST_DRAIN_MENU=N[:INFECTION]` | Every N frames Kite Data Drains the nearest enemy through the drain's own menu (`-N`: bosses only), with `--drain-anything`. With the story runner on chapter 107, a boss's scene again and again: the world is held while it plays. |
| `IMOQ_TEST_SCENE_CUT=N` | Cutscene stream N plays over a field's running world, and Kite gates to town meanwhile. |
| (inviting an NPC online) | A game joined to a fresh `imoq_mmo` with `--quick-start 1` and `IMOQ_INPUT`: `triangle`, six `down`, then `cross` four times (Personal, Party, Add, Mia, OK) and once more for the greeting. The town goes on with Mia in it: a black picture behind the party panel means the world was put to sleep and nothing woke it. Also a mod's `menu.act("party_add")` with `IMOQ_TEST_UI_CLICKS=1`, and alone (`cross` at the sign-in for Play offline). |
| `IMOQ_TEST_USE=ID,PLACE[,N]` | On a server's field, every five seconds (N times, if given) Kite uses that item's skill (178: an Antidote's) on the party member in that place (0 himself). The other games' logs say on whom they show it: `[actions] player 2: skill 178 (type 1) on themself` for 0, `on Kite` in the game of the one it was used on, `on a target` in a third's. |
| `IMOQ_TEST_UNPAID=S` | Auto-hit casts skill S without reporting its SP cost to the dedicated server. Check for "not paid for" in the server log. |
| `IMOQ_TEST_BODY=N` | Kite uses body N whatever the save or the F7 choice says (online builds): 0-17 the cast's, 18 on a mod's (`bodies.json`, in load order). For tests of a body or its moves. `N,M,S`: body M from S seconds in, changed as F7 does. |
| `IMOQ_TEST_LOOK=N,...` | The character's ten colour values whatever the save says (online builds): hue shift (degrees), saturation and brightness (percent) for clothes, hair and skin, then 1 for the game's other Kite palette. `0,100,100,120,100,100,0,100,60,0` turns only the hair and darkens the skin. |
| `IMOQ_TEST_TALK=N[:C[,C...]]` | N frames into a town, the action button on the script NPC Kite faces (`IMOQ_TEST_STAND` stands him by one); then each page of a server's dialogue is answered with choice C (0 backs out), its own from a list, the last for the rest. A greyed row refuses, and the next answer counts from it. |
| `IMOQ_TEST_WEAR=head,body,arm,leg` | Kite wears these once he's in a town as a Blademaster, Heavy Blade or Heavy Axeman (42 is heavy in each), to test what a class change takes off. The change itself: an `imoq_mmo` with a script that calls `player:set_class` in turn from `every`; the game logs `[class] before:` and `after:` with the class, gear, stats and bag, and the server's script gets the answer. |
| `IMOQ_TEST_WARPS=F,F,...` | After `--warp-to`, Kite goes to each of these floors of its area in turn, as the stairs take him, each once he has stood free for 300 frames. On a party leader, the members follow each floor change: their logs say where they arrive (`[party] arrived on floor`). |
| `IMOQ_TEST_CLASS=N` | Kite's class is N whatever the save says (online builds): 0 Twin Blade, 1 Blademaster, 2 Heavy Blade, 3 Heavy Axeman, 4 Long Arm, 5 Wavemaster. With `IMOQ_TEST_BODY`, a class on another class's body, for tests of the moves it borrows. |
| `IMOQ_TEST_AUTO_ATTACK=1` | Auto-attack goes on as each fight starts, as if the player pressed R, and picks a target as Tab does. `=2` presses nothing and only logs, for holding the attack button: put `auto-attack = true` in `imoq.ini` and hold it with a recorded pad (`--record-input`, then `--replay-input`). Both log `[auto-attack] test:` lines: what holds it back, and each swing with the target's HP. With `IMOQ_TEST_FIGHT=1`, that switch only puts Kite beside the enemies and leaves the swings to auto-attack. |
| `IMOQ_TEST_TOUCH=AT,X,Y,FRAMES[,X2,Y2];...` | Fingers for the touch screen's buttons: from frame AT, held for FRAMES frames, sliding to X2, Y2 if given. Places are shares of the window (0 to 1). |
| `tools/scenarios/to_desktop.txt` | Input that loads the card's first save from the title: the desktop is up by about frame 3500. |
| `tools/scenarios/first_field.txt` | Input from a fresh save through the first tutorial field. |

## Scripted input: `IMOQ_INPUT`

`IMOQ_INPUT="frame:what[+what],..."` presses things at frames (counted from boot; each press is
held for 6 frames). For example `1900:start,2000:cross,2200:l1+r1`.

| What | Is |
|---|---|
| `cross`, `circle`, `square`, `triangle`, `start`, `select`, `l1`, `r1`, `l2`, `r2`, `l3`, `r3`, `up`, `down`, `left`, `right` | Pad 1's buttons. |
| `ls_up`, `ls_down`, `ls_left`, `ls_right`, `rs_...` | A stick at full tilt (walk: several `ls_up` a few frames apart). |
| `mouse=x/y` | The mouse moves there (fractions of the game's picture: 0/0 its top left, 1/1 its bottom right). The game's screens move their cursor to what's under it. |
| `click=x/y` | A left click there (OK on what's under it). |
| `back` | A right click (Cancel). |
| `wheelup`, `wheeldown` | A notch of the wheel. |
| `look=yaw/pitch` | The mouse camera turns by that much (the game's angle units, 65536 a turn) each frame of the press, as a right-button drag. |
| `camzoom=N` | N notches of the wheel to the mouse camera (negative: nearer). `wheelup`/`wheeldown` go to the game's screens instead. |
| `release` | The left button up (ends a drag `click=` began). |
| `key=NAME` | A key of the keyboard (`key=P`, `key=F7`, as SDL names it; `key=Ctrl-K` with Ctrl held), let go two frames on. SDL builds only. |
| `uitype=4F.68.2665` | Letters (hex code points) typed into the overlay's window that has the keyboard, or the game's own text page (the board's). SDL builds only. |
| `uiclick=x/y` | A click of the window's mouse, for the overlay's and UI mods' windows (ImGui). |
| `uidrag=x0/y0/x1/y1` | A drag of the window's mouse from x0/y0 to x1/y1 over 20 frames. |

- `IMOQ_INPUT_SWAPS=1` keys the frames to the game's own frames instead (held 3), which stays in
  step however fast the machine is. Use it for long routes.
- `IMOQ_INPUT_LOG=1` logs each press as it happens.
- `IMOQ_TEST_TYPE=text` types text into the first place the game asks for it (a name entry, a text
  row of the desktop's pages); `<` is Backspace. `IMOQ_TEST_TYPE="<<<<<<Kite"` replaces "Player".

**Finding the frames:** a route is written by trial. Dump frames every 100-200 around where you
think things happen (below), look, and adjust. A menu takes a few frames to open: leave 60 or more
between presses that open things, 20 between cursor moves. Where the cursor starts matters: the
desktop, for example, comes back on the Mailer, not on The World.

**Finding where to click:** dump a frame, find the thing in it, and turn its pixel position into
fractions of the frame's size. When a click does nothing, log the hit test (the game's screens
record where each row is drawn: `PcHitItems` in `port/include/pc_input.h`) rather than guessing.

## Making a scenario (a testing path)

A scenario is an `IMOQ_INPUT` string that takes the game from boot (or a shortcut) to the place a
test needs, kept in `tools/scenarios/` for others to reuse. Nobody writes one from memory of the
game. It's built a press or two at a time, by looking at where the game is after each run. Any
agent or contributor can make one this way.

### The loop

1. **Start from something known.** That's boot with a memory card whose save you know, or a
   shortcut (`--quick-start`, `--warp-to`), or an existing scenario's string as a prefix.
2. **Run a probe.** Use `--deterministic`, the presses so far, and frame dumps every 100-200 frames
   from a little before the last press to well past it. End the run (`--frames`) after the last
   dump you want.
3. **Make a contact sheet** and read it. Note the frame where each screen is up and waiting, which
   choice the cursor is on, and what happened after each press. Frames where nothing changes are a
   screen waiting for input.
4. **Add the next press or two**, timed a little after the screen they're for is ready (20-60
   frames after it appears). Then run again from step 2. Keep the dumps going past the new presses,
   so the next sheet shows their effect.
5. **When it reaches the place, run it once more from scratch** with dumps only at checkpoints, to
   be sure it's the same every time.
6. **Save it:** `tools/scenarios/<name>.txt` (the string, one line), and a row in
   `tools/scenarios/README.md` saying the memory card it needs (what its save is), where it ends,
   and at about which frame.

### A worked example: `to_desktop.txt`

This is how the route from the title to the desktop was found, with a card whose first file is a
save:

| Probe | Presses | The sheet showed | Next |
|---|---|---|---|
| 1 | `1900:start,2000:cross,2200:cross,2400:cross,2600:cross`, dumps 1850-3350 every 150 | The title's menu (New Game, Data Load, Option) already up at 1850, on Data Load; then Data Load's card, then its file list; at 2450 "Load this data?" with **No** chosen; at 2600 back to the list. | The question defaults to No: press `up` before the last cross. |
| 2 | ... `2400:cross,2500:up,2560:cross`, dumps 2600-4200 | "Data loaded." with its arrow, waiting, from 2600 on. | One more cross. |
| 3 | ... `2560:cross,2700:cross`, dumps 2800-4000 | The desktop's opening, then the desktop up by about 3500, on the Mailer. | Done: saved, with "the desktop is up by about frame 3500 (the Mailer chosen)". |

Three runs, each a few minutes. The notes that made the next press obvious were "the cursor is on
No" and "it waits for a press here".

### Tips

- **Pad presses for routes; the mouse only to test the mouse.** Pad routes don't depend on where
  things are drawn.
- **Count cursor moves from where the cursor actually starts**, which the sheet shows; don't assume
  the top. Menus can remember the last choice, and the desktop comes back on the Mailer.
- **Leave margins.** A press a few frames early is lost on a screen still opening. With
  `--deterministic` the same frames work every time, so margins only need to cover a screen's own
  animation.
- **Long routes:** key them to the game's frames (`IMOQ_INPUT_SWAPS=1`, with `IMOQ_INPUT_LOG=1`
  while building), so a slower machine doesn't drift.
- **Typing:** a route that names something uses `IMOQ_TEST_TYPE`, which types into the first place
  the game asks for text.
- **A scenario needs its card.** Say in the README what the save is (its place in the story, its
  class if it matters). A route through menus that change with the story only works with that save.
- **Prefixes:** a new scenario that starts where another ends begins with the other's string, so
  the shared part is fixed in one place.

## Story and gameplay tests

`tools/runner/port_test.py` starts Aura and drives its PINE test hook on port 28011. To run several at once, give each its own `--pine-port`, `--work` and `IMOQ_STORY_SAVES`. The driver keeps saves in `build/story-saves/` or `IMOQ_STORY_SAVES`. It skips the volumes' credits (`IMOQ_TEST_SKIP_CREDITS=1`, which any test run can set); `--credits` plays them. The following examples use the paths from [the unattended run](#running-the-game-unattended). For a chapter played by a party, give the runner (the leader) `--gate-wait 20`: it waits that long in town before each gate, so the other game has joined the party by then.

```bash
runner=(python3 tools/runner/port_test.py --exe "$game" --base "$IMOQ_BASE" --headless --game-args="--host --port 47950")
"${runner[@]}" --test desktop
"${runner[@]}" --test relogin --cycles 10
"${runner[@]}" --test story --from 1 --to 13
"${runner[@]}" --test drain --from-save 13
"${runner[@]}" --test story --resume --from 15 --to 18
```

- `--test story --from 1 --to 317` covers all four volumes. For a volume handoff, include the ending group and the next volume's opening in the same run. For example, resume G30 from a G29 save and run through G100.
- `--from-save G` selects a stored save. `--card PATH --load VOL:SLOT` loads a separate card. Use `--work PATH` for the run directory.
- Other scenarios include `town`, `field`, `dungeon`, `portal`, `bbs` and `saveext`. `--test floors` (with `--host` in `--game-args`, `IMOQ_TEST_INTO_DUNGEON=1` and `IMOQ_MMO_TEST_MERCY=1`: the hosted server does the damage, so `--debug-strong` doesn't protect) clears B1's portals, goes down, waits `FLOORS_AWAY` seconds (75: past a floor's close), comes back up and walks B1 again: the server's log must show no portal opening the second time, and with `IMOQ_TEST_MAP_PORTALS=1` the game's log must end with the map showing 0 portals. `FLOORS_SERVER_LOG` (the hosted server's `hosting/server.log`; under `--windows`, in `WSLENV` as `FLOORS_SERVER_LOG/p`) is required: back on B1 it goes to each portal that opened there (`goto_spot`) and fails if one still stands. `--test drain` normally plays G14. Supply `--words A,B,C` to try a particular field.
- Under WSL, `--windows --exe PATH` runs a Windows build. Use `--exe` for cross-built or custom output paths.

### Dedicated server

Create a separate [server data archive](mmo-admins.md#starting-it) and run the packaged smoke test. It plays G1–G4 over loopback and checks the server's story, portal and combat logs.

```sh
python3 -I tools/release.py --smoke-only --smoke-platform linux-x64 --out dist/release --base "$IMOQ_BASE" --server-base "$SERVER_BASE"
```

Test saved characters on an isolated database. Join a server that keeps characters, use `give Kite Wrist Band 3` at its console, allow a few seconds for synchronization and exit the test client without saving. Reconnect and check the inventory. Run the server tests for account roles, trades, backups and script changes.

For a hosted G107 battle, use `IMOQ_TEST_PARTY=lead IMOQ_TEST_FULL_FIGHTS=1` on the host and `IMOQ_TEST_PARTY=1 IMOQ_TEST_AUTOHIT=1 IMOQ_LOG_BOSS=1` on a second client. Check that the boss changes form after Data Drain and disappears on both clients when defeated.

## Seeing the result

| How | Gives |
|---|---|
| `IMOQ_SCREENSHOT=N` | `screenshotN.bmp` in the working folder at frame N (`IMOQ_SCREENSHOT_EVERY` for more). N counts rendered frames; with `IMOQ_SCREENSHOT_SWAPS=1` it counts the game's frames instead (`game.frames`), so a frame a probe mod logged can be shot. |
| `--deterministic` with `IMOQ_DUMP_FRAME=N IMOQ_DUMP_EVERY=K` | `frameN.ppm`, then every K frames, in the working folder. |
| `tools/contact_sheet.py DIR COLUMNS SCALE OUT.png` | One picture of a run's frame dumps, in order (pure Python). Scale 2 halves each frame. |
| `imoq.log` | What the game did, beside the executable (or the run's `out.txt` for what went to the terminal). Its first line has the version and time, its last `[log] closed normally` (without it, the game crashed or was killed). A crash adds the stack, the numbered registers (their order is in `port/crash.cpp`) and, for each that points into the game heap, the block and the memory there; words that could be text show as `(text or so)`. |
| `imoq.1.log` ... `imoq.5.log` | The logs of the starts before, the newest first. |

A contact sheet of six to ten frames tells you at a glance whether a sequence went as planned: the
menu opened, the cursor moved, the value changed, the screen came back.

## Recipes

### Controller-only toolbar

Open the toolbar with **L3 + R3**. **Game** should be highlighted. Use the D-pad and A/Cross to open **Controller** and start rebinding a button. Cancel with **L3 + R3**. Press B/Circle to return to the toolbar, then press it again to close. The game should ignore that press and respond to the next one.

### The game's menus with the mouse

Move first, then click (`mouse=x/y`, then `click=x/y` a few frames later). Check three things in
the dumps: the cursor followed the mouse, the click did what OK does, and `back` went back. Rows
are hit by where their text is drawn; a click between two rows may hit neither.

### The desktop and its Options pages

Load `to_desktop.txt`, then `start` (the Options menu), `down` presses to the page, `cross`. Each
page's rows step with `left`/`right` or a click. Pages that write `imoq.ini` need a scratch working
folder with its own `imoq.ini`. Check the file afterwards: comments and other lines must survive.

### Languages

Test each regional base alone. With only a US base, `--language french` should fall back to English. Add a complete PAL set, relaunch and check that `languages/artwork.zip` keeps the French text and pictures after the discs are removed. Re-importing the same discs should leave the cache unchanged.

- Switch while the title is on screen with `IMOQ_INPUT=650:lang=french,900:lang=korean,1150:lang=english`. Check the labels at 800, 1050 and 1300 and confirm each switch in `imoq.log`.
- Check a mod's own `textures/title1.ccs`, a mod that borrows another language's pictures and a text-only mod. Switching back should restore the previous pictures and labels.
- Check the title fade, news, battle mode, map labels, login, game over and Epitaph. Verify the memory card menu and a new game's first scene in both English variants, Japanese and Korean.
- Menus: `--quick-start 1` with `IMOQ_TEST_MENU=200:T` (1 personal, 8 status, 10 gate out, 28 the gate, 53 save),
  screenshot at 700. Some menus (32 a box's, 36 a statue's) need what they belong to and crash this way in every build.
- Desktop: `to_desktop.txt` with `--deterministic`. Name entry: `1900:start,2000:up,2100:cross,
  2500:start,2700:start,3200:cross,3600:cross,3900:cross,4200:cross`, the grid up at 4300.
- Party chat: `IMOQ_TEST_GATE=0,13,28 IMOQ_TEST_PARTY_ADD=1 --debug-auto-text`.

Run `language_test /path/to/discs` with all regional sets in a clean build to check the imported catalogs and glyphs. Verify the cache with `python tools/gen_language_tables.py /path/to/discs --check /path/to/languages/artwork.zip`. The disc-free `glyph_test` covers encoding, control codes and the fallback font. See [translations](translations.md) for the asset generators and mod format.

### Holiday decorations

`holiday = winter` in `imoq.ini` decorates the root towns but Lia Fail (seen only in a story scene) whatever the date; `holiday = off` must give the
same pictures as a build without the feature. Run `--quick-start 1` both ways on the Vulkan renderer,
with and without a texture pack, and walk both streets and the church square (the trees and snowman
are solid). A save from the crisis (main story step 312) shows these towns and their decorations
corrupted.

`holiday = new-year` has confetti and fireworks whatever the date.
`IMOQ_TEST_CLOCK="2026-12-31 23:59:40"` starts the game's holiday clock there: a finale of 40 seconds
at midnight, once a run. `IMOQ_TEST_STAND=0,4700,0` is a clear place in Mac Anu. A story scene stops
new fireworks and their bangs, and a town in the crisis has none.

The spirits of the Springs of Myst wear hats in season, Monsieur a red one and Grandpa a green one. `IMOQ_TEST_GATE=0,13,28` with
`IMOQ_TEST_SPRING=1` and `--debug-auto-text` goes to Monsieur's spring and plays his scene (`7,15,28`:
Grandpa's, in areas of level 4 and 5): the hat must follow every turn and bounce, with nothing of him
showing through it.

Aura wears hers in her cutscenes, the only places she is in: `IMOQ_TEST_STREAM` 3, 4, 14, 30, 62, 82, 83, 84, 87 and
91. Scene 4 shows it from the front and from behind.

`IMOQ_TEST_TOWN=N` has `--quick-start` enter root town N (0 Mac Anu, 1 Dun Loireag, ...) and
`IMOQ_TEST_STAND=X,Y[,DEG[,Z]];...` stands Kite at each place in turn, he and the camera turned to
DEG (0 looks south, 90 east), with a picture of each (`screenshotN.bmp`): a tour of a town in one run.

### HUD layout across scene changes

Each town, field and dungeon makes its own minimap layer, which must take the player's layout. Put
`hud_minimap_dx`, `hud_minimap_dy` and `hud_minimap_scale` in `imoq_settings.ini`, then run
`--quick-start 1 --frames 4800` with `IMOQ_TEST_GATE=0,13,28,1 IMOQ_TEST_GATE_BACK=1` and
`IMOQ_SCREENSHOT=400 IMOQ_SCREENSHOT_EVERY=200`: another town, a field, then that town again. The map
and the icons over it must stay together, at the same place and size, in every town picture.

### Room changes: timing and walking

`IMOQ_ROOM_TIMING=1` logs each step of a scene change as `[room]` lines: the time since the door
was touched (or the change was asked for), the frames since, and the files and bytes read.
`IMOQ_TEST_ROOMS=N` walks Kite through the doors to another room of the dungeon floor every N
frames (the test hook's GotoRoom), and takes the stairs every third arrival; `IMOQ_TEST_ROOMS=stairs:N`
only takes the stairs, down to the last floor and back up. The timing also lists the files a
change frees. With `--quick-start 1
--warp-to 17:0:2 --debug-auto-text --debug-strong` (main has no `--host`) both together time many
room changes in one run. Like a player, the walker can't leave a room while an enemy a scene
placed is alive in it: the game keeps the doors shut until it falls, and the test hook's GotoRoom,
Descend and Ascend refuse with 3. The walker then attacks it, or Data Drains it once a Data Bug
(area 17's Headhunter in floor 0 room 2) has taken a few swings. Before this, the hook teleported
past the shut doors and the next room freed the enemy's model: back in its room, the game halted
in `ccStream::GetChunkAdrsF`.

`IMOQ_TEST_DOOR=N` walks Kite through a real door N times: he is stood a cell before one of his
room's doors, lined up with its opening, turned to it with the camera behind him, and the stick is
held forward until he is through and has run on a second. Every frame from the hold to 150 frames
after the change is logged as `[door]`: Kite's place, facing, act and animation frame, the camera,
and each party member's place relative to Kite (`ahead`, `right`). The tutorial field (Aqua Field,
area 14) after G4 has doors with no fights on either side: copy `build/story-saves/vol1_g04` to the
card's `BASLUS-20564DOTHACK` folder, renaming its `BASLUS-20564IMOQTEST` header file to match, and
run `--quick-start 1 --warp-to 14:0`. For a party, `IMOQ_TEST_GATE=A,B,C` gates from town to those
keywords, `IMOQ_TEST_PARTY_ADD=1` first invites up to two members Kite holds addresses for, and
`IMOQ_TEST_INTO_DUNGEON=1` enters the field's dungeon (`IMOQ_TEST_GATE=0,13,28` with quick-start
file 1's save). `IMOQ_TEST_DOOR_SHOTS=N` (SDL host) saves the first walk's next N rendered frames as
`screenshotN.bmp` from a few frames before the door, to see the change itself; `IMOQ_ROOM_TIMING=1`
logs each step of the change, ending with `picture let go` on Quick and Instant.

### After a game over: the desktop and The World again

Bugs that only show the second time round (issue #3: objects of the first visit left pointing at
freed memory) need the game to go back to the title and come in again. `--quick-start 1 --warp-to
17:2:2 --debug-auto-text` with `IMOQ_TEST_GAMEOVER=200` gives a game over in the field; the title
follows (later with movies on: copy `libimoq_mpeg.so` beside the exe, or leave it out to keep the
frames steady). From the title it's `to_desktop.txt`'s presses again, about 1300 frames after the
game over, then on the desktop:

- **Aura Settings** opens with `triangle` or `start`, six `down`s, `cross`.
- To enter **The World** from Mailer, press `up`, then `cross`. Press `cross` through sign-in.

Use `IMOQ_INPUT_SWAPS=1` for this route: the game over's length varies in host frames. Run it with a
UI mod that reads `game.party` every frame (a probe logging Kite's HP): during the log-in it must
show no party, then Kite's real HP, never a stale or garbage value.

### IMOQ Studio (studio/)

`cargo test --release` in `studio/`, with `IMOQ_STUDIO_BASE=<an unpacked tree>` (one `--unpack`
made; it's only read): unit tests, the screens rendered offscreen through wgpu (egui_kittest; the
pictures land in `studio/target/ui-shots/` to look at), saving (one changed field gives one changed
line), every reference and every string of the game's own data checked. For the game's side,
`IMOQ_STUDIO_E2E=<a scratch mods folder>` makes the tests write mods (Kite recoloured, a font of
blocks); run the game with `--mods` that folder and look (`IMOQ_SCREENSHOT`).

Importing a character: export a body (`imoq --blender spc/CTU1BODY.CCS --blender-out DIR`), copy
the export into a mods folder as a mod, and run `imoq_studio --import-character <model>
<the mod's blender/CTU1BODY.gltf> --preview out.png`: `out_source.png` is the model as read,
`out.png` it fitted in the body's standing pose over the body's skeleton, and `--pose
nut3:0.5` adds `out_pose.png`, it and the body's own mesh in a frame of an animation as the game
skins them. `IMOQ_IMPORT_BONES=1` prints the body's joints, each part's placement (on the joint
or carried by its parent) and stretch, each animation's uprightness, and the length scales
the model's proportions give the body (`length <node> xN` lines are printed always). An `.obj`
source also writes the made skeleton into `out_source.png`: check it there first, then look
close: a full-body picture hides a mangled hand or a bent foot. `IMOQ_PREVIEW_BOX=x0,x1,y0,y1`
(fractions of the model's box seen from the front: `0.68,1,0.36,0.62` a left hand,
`0.1,0.9,0,0.3` the feet) draws only that part, in `out_source.png` and `out_pose.png`;
`IMOQ_PREVIEW_PART=n` only an .obj's nth piece; `IMOQ_PREVIEW_ABOVE=0.75` with `--pose` only
the model above that fraction of its height. Check the fit's own pose (`--pose nut3:0`: feet
flat on the ground, the head as the body's, the back as straight from the side as in
`out_source.png`), a walk (`wal0:0.3`), a run (`run0:0.2`) and the stance (`nut0:0.5`), and
the face close up in the stance (it leans furthest there; `--tilt head=11` lifts a face that
looks at the ground).
For the skeleton made from an .obj's volume, `IMOQ_IMPORT_BONES=1` also prints `volrig:` lines
(each piece's voxels, the seams between pieces, the arms, every joint's place as fractions of
the height) and `IMOQ_AUTORIG_DEPTH=<png>` draws the core from the front and the side, each
voxel in its bone's colour; `IMOQ_AUTORIG=outline` uses the first rig (the outline alone) to
compare. `--triangles <n>` sets how many triangles a heavy source is brought down to (8000; 0
keeps all). `--kit Universal` (or a kit's folder) plays a motion kit over the body's stands,
walk and run and prints a `motion` line for each (its clip, its new length, the pace its feet
go against the ground's); check `--pose nut2:0.8`, `wal0:0.3` and `run0:0.2` with it.
`IMOQ_PREVIEW_WEAPON=<a weapon's unpacked .CCS folder>` (`equip/CW1HST01.CCS` a staff) draws
the weapon in the posed picture's hands, yellow: a stand must carry it clear of the legs.
`IMOQ_KIT_HANDS=1` prints each hand's weapon line (forward, up, right) in the body's own
motion and the kit's, `IMOQ_KIT_FEET=1` the feet frame by frame. After writing, `imoq
--blender-import <the body's .CCS folder>` checks the game takes it, and the motions' files
show the lengths and footsteps (`animations/ANM_*wal0.json`: `frames`, the `F_Note` chunks).
In the game stand still for half a minute: the stand must not change to another pose (all
five stands are the kit's), and with a long weapon in hand nothing goes through the body.
The window itself: `IMOQ_STUDIO_IMPORT="<export .gltf>;<model>" cargo test --release
import_window` writes `target/ui-shots/import-*.png` (the kit chosen, standing and walking). Then run the game with
that mods folder (delete the mod's `.cache` to import again) and look at the body walking.

### UI mods

`IMOQ_UI_MOD=<a mod folder>` loads a mod's `ui/*.lua` beside the mods folder's. Have the test mod
`log()` what it sees (`[ui:<folder>]` lines in `imoq.log`) and draw something you can find in a
screenshot. Click its widgets with `uiclick=x/y`.

### Online

Two instances on this machine:

```bash
# the host, in its own folder, in the background
imoq --base ... --no-mods --quick-start 1 --host --port 47432 --name Host --frames 7000 &
# the guest, in another folder
imoq --base ... --no-mods --quick-start 1 --join 127.0.0.1:47432 --name Guest --frames 4000
```

The host needs `imoq_mmo` beside its `imoq`. Each needs its own working folder, memory card copy and port (pick one no other test uses).
`IMOQ_TEST_PARTY=1` on both makes a party: the host invites the first player once both are in The
World, and the invitation is accepted (`IMOQ_TEST_PARTY=invite` on the guest: not accepted for it, the game asks the
question in the party menu as for a player; `IMOQ_TEST_PARTY=join`: accepted, but this game never invites, even
as the host; `IMOQ_TEST_PARTY=lead2` on the host: a second player is invited too; `IMOQ_TEST_PARTY=leadfield` on one
and `field` on the other, with `IMOQ_TEST_GATE`: each gates alone and the party is made in the field). A party member through a runner's story: the member hosts and waits in town (`IMOQ_TEST_PARTY=join`,
`--host --port P`), then the runner's game joins and leads (`IMOQ_TEST_PARTY=lead WSLENV=IMOQ_TEST_PARTY/w`,
`"--game-args=--join 127.0.0.1:P"`): it invites at once, and the hook's gate takes the party along as the
Chaos Gate menu's does (G14 with a member: `--from-save 13 --from 14 --to 14`; no `[crash] integer division`
lines in either log). With saves at different story points in one volume (the story
runner's, `build/story-saves-full`, copied into `memcard/BASLUS-20564DOTHACK` with the info file
renamed to match), the guest borrows the host's story (`[story]` lines); `IMOQ_TEST_BORROW_LEAVE=1`
on the guest finds a virus core (or the next kind it has room for) while borrowing, leaves the party 300
frames later, and its own story comes back with that one in it (`[story] key item N: +1 meanwhile`). Loot rolls without
opening boxes: `IMOQ_TEST_LOOT=N` on the host starts a roll for a Health Drink every N frames
in a field or dungeon (with `--warp-to 17 --debug-strong` on the host the guest follows it there;
while no member is in the same place the item is the host's at once, with no roll to choose in); `game.loot` and the `[loot]` lines show them. `--warp-to`
goes by the area's own server's town first and the guest doesn't come along to it, so start both from a save
whose last town is on that server (area 17: the first; the runner's `vol1_g12`), or the guest ends up
alone in another server's field. A party fight that a player hosts: the runner hosts and leads
(`IMOQ_TEST_PARTY=lead`, `--game-args="--host --port P --name Lead"`, `--from-save 106 --from 107 --to 107
--play-streams`), and a guest with `IMOQ_TEST_PARTY=1 IMOQ_TEST_FOLLOW_IN_BATTLE=1 IMOQ_TEST_AUTOHIT=1` and a
copy of the G106 save joins as soon as `hosting/server.log` says `joined as player 1`. The stage passes; the guest's log
has `a hit on the owner's boss sent: type 1, N` with N above 0 (-1 is a miss), and `no hit possible` says why
it couldn't swing (a scene has Kite off the target list, Innis hides: both normal). The
lobby server is `imoq_mmo_lobby` (`--lobby host:port` on both). Check both logs: `[online]` lines say
who joined and who left.

Shared looks: give the host a mod (`--mods DIR`) and the guest an empty mods folder. For a new
body, the mod's `bodies.json` body and `IMOQ_TEST_BODY=18` on the host. The host's log says
`[looks] we offer our body look: ...` (or why it can't), the guest's `[looks] player 0's body look in
use (...)` and `[presence] ... appears in the town as n1<body>`. Seeing it takes the Windows build
(the guest's own Kite stands in front of the camera: walk the host aside).
With a `portrait` in the `bodies.json`, the guest's log also says `[looks] player N's portrait in use`, and once the
two are in a party (`IMOQ_TEST_PARTY`) the guest's party panel shows it.

### Saving with a server that keeps the characters

Join a local `imoq_mmo` (`--bind 127.0.0.1`, the game with `IMOQ_NET_LOCAL=1`) with `--slot 1 --quick-start 1`
and `IMOQ_TEST_MENU=400:53`, and save over file 1 with `IMOQ_INPUT`. The card's `dhdata01` and slot table
change, and the log says `the save went to the server and the memory card`. Stop the server before saving:
the card's file changes and the log says `saved on your memory card only`. With `autosave = both` and
`IMOQ_TEST_AUTOSAVE=300` the save goes to the server and no file on the card changes. With the server
stopped first, the log says `[autosave] not saved: disconnected` and the notice says saving in town still works.

What the player's own game changes in the story (key items, gate hacks, Ryu Book rewards: `Story::take_players`)
must outlast a rejoin: on the server's console `give 1 Virus Core A 3`, wait for the upload (a few seconds), leave,
join again, and give something else, so the whole character is uploaded again. The save kept in `mmo.db` then has both.

With `--fresh-characters`, a played save is refused as a new character (`new characters start fresh here`) and a
New Game's is kept. Without `--slot` or `--quick-start`, The World on the desktop shows the character list: an
empty slot explains it and offers only Back when the loaded save isn't a New Game's.

### First run

Start an SDL build in a clean installation without `base.zip`. Select the four disc images and check that the next start uses the archive. Set `IMOQ_SETUP_TEST` to the four paths separated by semicolons to exercise setup unattended. Allow space for the archive and temporary files.

Select **Language discs** in Aura Settings and restart to test adding an optional set. Check an incomplete set, four discs from different regions and a full set from one region. Cancelling must leave the base and language choice intact.

### Updates

Use disposable copies of the game and server. Serve a newer release with `python3 tools/update_server.py --dir dist/release --port 8443`. Set `update-ca` to the printed certificate and `update-url` to the local HTTPS URL in each copy. Use `update.json` in `imoq.ini` and `server-update.json` in `imoq_mmo.ini`.

Check that the client and server pick the correct architecture. Install the update, wait for the restart, compare installed files with the archive and verify saves, mods, configurations and the server database survive. Check that an older package is refused.

### Windows

Run from a writable directory with the matching DLLs. From WSL, list variables in `WSLENV` and convert paths with `wslpath -w`. Use the matching Windows Python interpreter for the runner.

## Hygiene

Stop only the processes started for the test, including restarted copies. Remove the test directories when done. Keep the original disc images, archives and saves outside them.

## Mods' update checks

`--ui-mods-selftest` covers versions, addresses and text. For the notice and the Mods window, put update
files in a folder (`obsidian.json`: `{"version": "9.0"}`), set `IMOQ_MOD_UPDATES_DIR` to it and
`IMOQ_OVERLAY=mods`; nothing is asked of the sites then. Without it, runs with `--frames` or
`IMOQ_INPUT` don't check at all. The log has a `[mods] NAME VERSION: ...` line per check.

For the Update button, copy `tools/ui_mods.py` and `examples/ui-mods` elsewhere, raise the versions
there, then run the copy with `--release` and `--out DIR`, and set `IMOQ_MOD_UPDATES_DIR` to DIR (the
zips are read from it too). Click with `IMOQ_TEST_CLICK`. Check an untouched folder (no question), an
edited one (a question), a `.zip` mod and a damaged download, then start again: `mods/.old` has the old
copy.

For **Add a mod...**, `IMOQ_TEST_ADD_MOD=FILE` answers the file dialog; the selftest covers names, copies of
a mod that's there, and zips that aren't mods.

For the website's **Add to Aura** links, a testing build registers nothing unless `IMOQ_TEST_LINK_SCHEME=NAME` is
set: then NAME:// links open it, so the player's own `aura://` stays theirs. With `IMOQ_MOD_UPDATES_DIR` set as
below, start the game once, then open `NAME://mod/aether` (`start "" "NAME://mod/aether"` in a .bat) with the game
closed and with it running. Put `base`, `lobby` and `frames` in imoq.ini, as the link gives no other options.

For **Get mods** (Aura Settings and the Mods window), run `python3 tools/ui_mods.py --out DIR` and set `IMOQ_MOD_UPDATES_DIR` to DIR: the
list (`index.json`) and the zips are read from it. Check a mod added, one already there, a damaged zip and
no `index.json`.

For **[Enhanced artwork](artwork.md)**, make the packs with `tools/artwork_packs.py` (`--only Lighting` gives one of 1 MB), serve the
folder on 127.0.0.1 with a server that supports `Range`, and set `IMOQ_TEST_ARTWORK_URL=http://127.0.0.1:PORT/index.json`. Cover a
pause, a dropped connection, closing the game part-way through a pack of several parts, a wrong checksum in the list, and a changed file in `packs/`.
