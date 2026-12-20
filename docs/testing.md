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
| `IMOQ_TEST_UI_CLICKS=1` | Allow menu actions in a test mod without a physical click. |
| `IMOQ_TEST_ORDER=N` | Give party members order N in the first fight and log subsequent skill usage. `IMOQ_TEST_ORDER_ADD=A,B` adds cast members in town first. |
| `IMOQ_LOG_QUESTS=1` | Logs `game.quests` (`[quests]`: each open quest and its tasks) whenever it changes, with no mod reading it. |
| `IMOQ_LOG_TRADERS=1` | Logs `game.town_traders` (`[traders]`: who's in town, what they offer, `+` what the bag could pay for) when it changes, with no mod reading it. |
| `IMOQ_TEST_QUEST_SAVES=FILE` | Once a character is loaded, the quests of every save FILE lists (a line each: `.../volN_gGGG/dhdata01`, the runner's story saves), logged after `[quests] SAVE`, up to `every save done`. A UI mod must be on; `--quick-start 1 --frames 60` is enough. |
| `IMOQ_TEST_SPRING=1` | Visit the spring and confirm its menu. Use 2 to test the copy across the field boundary. |
| `IMOQ_TEST_STREAM=N` | Play cutscene stream N on the way into the first place (with `--quick-start 1`): its place in `strtbl.cpp`'s `streamTbl`, the number beside each movie in `MediaTbl.cpp`. |
| `IMOQ_TEST_TRAP=1` | Open a Risky Treasure and log Kite's HP. Use 2 to place an exploding box first. |
| `IMOQ_TEST_MENU=N:T[:S]` | After N frames in a town or field, open menu T. Examples include the save menu (53), deposit (54) and withdrawal (55). Give party member S (1 or 2) for a trade (48) or present (50). |
| `IMOQ_TEST_AUTOSAVE=N` | Attempt an autosave N ticks after entering the first town or field. Use `IMOQ_AUTOSAVE_TRACE=1` for timing. |
| `IMOQ_TEST_AUTO_ATTACK=1` | Auto-attack goes on as each fight starts, as if the player pressed R, and picks a target as Tab does. `=2` presses nothing and only logs, for holding the attack button: put `auto-attack = true` in `imoq.ini` and hold it with a recorded pad (`--record-input`, then `--replay-input`). Both log `[auto-attack] test:` lines: what holds it back, and each swing with the target's HP. |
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
| `key=NAME` | A key of the keyboard (`key=P`, `key=F7`, as SDL names it), let go two frames on. SDL builds only. |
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

`tools/runner/port_test.py` starts Aura and drives its PINE test hook on port 28011. Run one instance on that port at a time. The driver keeps saves in `build/story-saves/` or `IMOQ_STORY_SAVES`. The following examples use the paths from [the unattended run](#running-the-game-unattended). For a chapter played by a party, give the runner (the leader) `--gate-wait 20`: it waits that long in town before each gate, so the other game has joined the party by then.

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
- Other scenarios include `town`, `field`, `dungeon`, `portal`, `bbs` and `saveext`. `--test drain` normally plays G14. Supply `--words A,B,C` to try a particular field.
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
| `imoq.log` | What the game did, beside the executable (or the run's `out.txt` for what went to the terminal). Its first line has the version and time, its last `[log] closed normally` (without it, the game crashed or was killed). |
| `imoq.1.log` ... `imoq.5.log` | The logs of the starts before, the newest first. |

A contact sheet of six to ten frames tells you at a glance whether a sequence went as planned: the
menu opened, the cursor moved, the value changed, the screen came back.

## Recipes

### Controller-only toolbar

Open the toolbar with **L3 + R3**. **Game** should be highlighted. Use the D-pad and A/Cross to open **Controller** and start rebinding a button. Cancel with **L3 + R3**. Press B/Circle to return to the toolbar, then hold it to close. The game should ignore that press and respond to the next one.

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

Each needs its own working folder, memory card copy and port (pick one no other test uses).
`IMOQ_TEST_PARTY=1` on both makes a party: the host invites the first player once both are in The
World, and the invitation is accepted (`IMOQ_TEST_PARTY=invite` on the guest: not accepted for it, the game asks the
question in the party menu as for a player; `IMOQ_TEST_PARTY=join`: accepted, but this game never invites, even
as the host). A party member through a runner's story: the member hosts and waits in town (`IMOQ_TEST_PARTY=join`,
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
copy of the G106 save joins as soon as the host's log says `hosting on UDP port`. The stage passes; the guest's log
has `a hit on the owner's boss sent: type 1, N` with N above 0 (-1 is a miss), and `no hit possible` says why
it couldn't swing (a scene has Kite off the target list, Innis hides: both normal). The
lobby server is `imoq_mmo_lobby` (`--lobby host:port` on both). Check both logs: `[online]` lines say
who joined and who left.

Shared looks: give the host a mod (`--mods DIR`) and the guest an empty mods folder. For a new
body, the mod's `bodies.json` body and `IMOQ_TEST_BODY=18` on the host. The host's log says
`[looks] we offer our body look: ...` (or why it can't), the guest's `[looks] player 0's body look in
use (...)` and `[presence] ... appears in the town as n1<body>`. Seeing it takes the Windows build
(the guest's own Kite stands in front of the camera: walk the host aside).

### Saving with a server that keeps the characters

Join a local `imoq_mmo` (`--bind 127.0.0.1`, the game with `IMOQ_NET_LOCAL=1`) with `--slot 1 --quick-start 1`
and `IMOQ_TEST_MENU=400:53`, and save over file 1 with `IMOQ_INPUT`. The card's `dhdata01` and slot table
change, and the log says `the save went to the server and the memory card`. Stop the server before saving:
the card's file changes and the log says `saved on your memory card only`. With `autosave = both` and
`IMOQ_TEST_AUTOSAVE=300` the save goes to the server and no file on the card changes.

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

Select **Language discs** in PC Settings and restart to test adding an optional set. Check an incomplete set, four discs from different regions and a full set from one region. Cancelling must leave the base and language choice intact.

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
