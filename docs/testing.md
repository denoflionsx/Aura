# Testing the port

This is how changes to the port are tested: the real game, run unattended, driven by scripted
input, with its pictures and its log looked at afterwards. It's what a contributor can repeat on
their own machine. Most of it needs only a Linux build, offscreen. Windows is covered at the end.

The rules that matter most:

- **Test in the game, not only in a unit test.** A self-test proves the code does what its author
  thought. A run proves the game does what the player will see. Do both where both exist.
- **Look at the pictures.** A run that exits cleanly can still draw the wrong thing. Dump frames
  and look at them (below), or take a screenshot at the moment that matters.
- **Read the log.** `imoq.log` says what the game decided (`[host]`, `[online]`, `[update]`,
  `[ui:<mod>]`...). Add a log line when the picture can't show what you need to know, and take it
  out before committing.
- **Keep test runs away from real data.** Every run gets its own scratch folder and a copy of a
  save. Shared files (your `base.zip`, your real memory card, a released folder) are never written
  to (see [Hygiene](#hygiene)).

## Builds

`docs/building.md` has the details. The usual build folders:

| Folder | What |
|---|---|
| `build/v-linux` | Linux, windowed (SDL3, the Vulkan renderer). Runs offscreen too. |
| `build/v-linux-headless` | Linux, no window (the dedicated server's build). |
| `build/v-windows` | Windows, cross-built with llvm-mingw. |

All of them use Ninja and need `-DIMOQ_SLANGC=<slangc>` for the Vulkan shaders. Build each one a
change touches before calling it done. A headless or Windows build failing is a broken change too.

## Self-tests

Fast checks that need no game data:

| Run | Checks |
|---|---|
| `imoq --ui-mods-selftest` | The UI mods runtime: the sandbox, every `ui`/`game`/`input`/`menu` call, layouts, fonts, drag and drop (about a hundred checks). |
| `imoq --looks-selftest` | The shared looks' rules over the game data (needs `base.zip`). |
| `net_test` | The online transport. |

Results go to `imoq.log` beside the executable, not to the terminal:

```bash
build/v-linux/imoq --ui-mods-selftest; grep -E "ui-selftest\] (FAILED|every|some)" build/v-linux/imoq.log
```

A new feature in an area with a self-test gets its own checks there.

## Running the game unattended

The basic run, offscreen, from a scratch folder:

```bash
mkdir -p /tmp/run1 && cp -r ~/my-memcard /tmp/run1/memcard && cd /tmp/run1 && \
env -u DISPLAY -u WAYLAND_DISPLAY SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy \
    IMOQ_MEMCARD=/tmp/run1/memcard \
    timeout 600 ~/IMOQ_Recomp/build/v-linux/imoq --base ~/game/base.zip --no-mods --frames 4000 > out.txt 2>&1
```

- **Offscreen:** `SDL_VIDEO_DRIVER=offscreen`, with `DISPLAY` and `WAYLAND_DISPLAY` unset, so no
  window opens. `SDL_AUDIO_DRIVER=dummy` keeps it silent; on WSL, sound otherwise plays through
  Windows.
- **Game data:** `--base` points at your `base.zip` (built once from your disc image). It's read,
  never written. Don't copy it for each run (2.6 GB); a symbolic link works where a test needs one
  in its own folder.
- **Saves:** a copy of a memory card folder per run (`IMOQ_MEMCARD`). The game writes to it.
- **Mods:** `--no-mods`, unless mods are what you test (then `--mods <a scratch mods folder>`).
- **How long:** `--frames N` ends the run after N frames. Wrap it in `timeout` anyway: a run that
  hangs shouldn't hang your machine.
- **The working folder** is where `imoq.ini` is read from and where screenshots are written. Some
  files are written **beside the executable** whatever the folder: `imoq.log`,
  `imoq_settings.ini`, `imoq_input.ini`, `vk_pipeline_cache.bin`. A run that changes a setting
  changes your build folder's `imoq_settings.ini`: put it back (see [Hygiene](#hygiene)).

### Getting where the test is

Booting and playing to the place you want takes minutes. Shortcuts:

| How | Where it gets you |
|---|---|
| `--quick-start [N]` | Skips the title and the desktop, loads memory card file N (1 by default) and logs straight into The World (a town). |
| `--warp-to A[:F[:R]]` | From the town: event area A (17 is a field), floor F of its dungeon, room R. Takes a minute or so of frames; with `--quick-start`. |
| `IMOQ_TEST_MENU=N:T` | N frames into a town or field, opens the game's menu type T as an NPC's would (Kite held). Only for pages that need no NPC behind them: storage's Deposit (54) and Withdraw (55), the save screen (53). `N:T:S` makes party member S (1, 2) the menu's partner: a trade (48) or a present (50) with them (invite one first, e.g. a probe's `menu.act("party_add")` on a hotkey). The keepers' first pages close at once without their NPC. |
| `IMOQ_TEST_AUTOSAVE=N` | N ticks into the first town or field, an autosave as if Kite had just changed place (both ways if the setting is off). The save needs the four-volume save folder on the card (`BASLUS-20564DOTHACK`). `IMOQ_AUTOSAVE_TRACE=1` logs each of its steps with the time since it began. |
| `tools/scenarios/to_desktop.txt` | Input that loads the card's first save from the title: the desktop is up by about frame 3500. |
| `tools/scenarios/first_field.txt` | Input from a fresh save through the first tutorial field. |

When none of these reaches the place you need, make a scenario: [Making a scenario](#making-a-scenario-a-testing-path).

`--deterministic` makes frame N the same picture every run (the game's timing fixed). Use it with
frame dumps and scripted input keyed to frames, so a script that worked once keeps working.

**The dynamic timestep.** Without `--deterministic` the game runs with the dynamic timestep, and
everything keyed to frames (`--frames`, `IMOQ_DUMP_FRAME`, `IMOQ_INPUT`) counts rendered frames.
`--sim-fps N` makes every frame exactly 1/N of a second, so a run repeats; a route's frame numbers
are for one N (at 240, four times those at 60). `--deterministic` is the classic timestep and tests
nothing of the dynamic one: to check a change leaves it alone, compare its frame dumps before and
after (`md5sum frame*.ppm`).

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

A probe, as a shell function to reuse:

```bash
# probe NAME "INPUT" FIRST_DUMP EVERY LAST_FRAME [more imoq options]: a run's frames as one picture
# (set the card, base.zip and build paths to yours)
probe() {
    local name=$1 input=$2 first=$3 every=$4 last=$5; shift 5
    local dir=/tmp/probe/$name
    rm -rf "$dir" && mkdir -p "$dir" && cp -r ~/test-saves/card1 "$dir/memcard"
    (cd "$dir" && env -u DISPLAY -u WAYLAND_DISPLAY SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy \
        IMOQ_MEMCARD="$dir/memcard" IMOQ_INPUT="$input" IMOQ_DUMP_FRAME=$first IMOQ_DUMP_EVERY=$every \
        timeout 900 ~/IMOQ_Recomp/build/v-linux/imoq --base ~/game/base.zip --no-mods --deterministic \
        --frames "$last" "$@" > out.txt 2>&1)
    python3 ~/IMOQ_Recomp/tools/contact_sheet.py "$dir" 4 4 "/tmp/probe/$name.png"
}
```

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

## The decomp's test runner: `tools/runner/port_test.py`

The decomp's PCSX2 test runner, story runner and sidequest runner (`tools/runner/pcsx2_test.py`,
`story_vol1-4.py`, `side_vol1-4.py`, copied unchanged from IMOQ_Decomp's `IMOQ` branch) drive the
port as they drive PCSX2. `--test-hook` makes the game serve the test hook over PINE on
127.0.0.1:28011 (`port/ps2/pine_server.cpp`, at the addresses `port/game/test_hook.cpp` maps);
`--debug-mode` turns on the decomp's debug mode (the party takes no damage ...), which the story
runs need. `port_test.py` starts the game with both, in a window so a failing run can be watched,
runs the driver, and keeps the save after each story group in `build/story-saves/`.

```bash
tools/runner/port_test.py --test desktop
```

```bash
tools/runner/port_test.py --windows --test story --from 1 --to 2
```

```bash
tools/runner/port_test.py --windows --test story --resume --from 3 --to 30
```

- `--windows` (under WSL) runs the Windows build in `D:\Claude\imoq_superrom` on the Windows
  desktop, the driver with Windows' `python.exe`; without it, the Linux build in `build/sr-linux`.
  `--headless` for no window.
- Tests: `desktop`, `town`, `field`, `dungeon`, `portal`, `drain`, `relogin`, `bbs`, `saveext`,
  `story` (`--from`/`--to` main event groups, `--resume`, `--from-save G`, `--side 50,51`,
  `--with-side`, `--jump`); the rest of the options go to `pcsx2_test.py` (see its `--help`).
- The game waits for the runner to arm the hook before it boots. The work folder (`build/runner`,
  or `runner\` beside the Windows exe) holds the card; the game's log is beside the exe.
- When upstream's scripts change, copy them over again; `port_test.py` is the port's own half.

## Seeing the result

| How | Gives |
|---|---|
| `IMOQ_SCREENSHOT=N` | `screenshotN.bmp` in the working folder at frame N (`IMOQ_SCREENSHOT_EVERY` for more). N counts rendered frames; with `IMOQ_SCREENSHOT_SWAPS=1` it counts the game's frames instead (`game.frames`), so a frame a probe mod logged can be shot. |
| `--deterministic` with `IMOQ_DUMP_FRAME=N IMOQ_DUMP_EVERY=K` | `frameN.ppm`, then every K frames, in the working folder. |
| `tools/contact_sheet.py DIR COLUMNS SCALE OUT.png` | One picture of a run's frame dumps, in order (pure Python). Scale 2 halves each frame. |
| `imoq.log` | What the game did, beside the executable (or the run's `out.txt` for what went to the terminal). |

A contact sheet of six to ten frames tells you at a glance whether a sequence went as planned: the
menu opened, the cursor moved, the value changed, the screen came back.

## Recipes

### The game's menus with the mouse

Move first, then click (`mouse=x/y`, then `click=x/y` a few frames later). Check three things in
the dumps: the cursor followed the mouse, the click did what OK does, and `back` went back. Rows
are hit by where their text is drawn; a click between two rows may hit neither.

### The desktop and its Options pages (`modern-desktop`)

Load `to_desktop.txt`, then `start` (the Options menu), `down` presses to the page, `cross`. Each
page's rows step with `left`/`right` or a click. Pages that write `imoq.ini` need a scratch working
folder with its own `imoq.ini`. Check the file afterwards: comments and other lines must survive.

### Room changes: timing and walking (issue #14)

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

### After a game over: the desktop and The World again

Bugs that only show the second time round (issue #3: objects of the first visit left pointing at
freed memory) need the game to go back to the title and come in again. `--quick-start 1 --warp-to
17:2:2 --debug-auto-text` with `IMOQ_TEST_GAMEOVER=200` gives a game over in the field; the title
follows (later with movies on: copy `libimoq_mpeg.so` beside the exe, or leave it out to keep the
frames steady). From the title it's `to_desktop.txt`'s presses again, about 1300 frames after the
game over, then on the desktop:

- **PC Settings:** `start`, six `down`s, `cross`.
- **The World:** `up` (the desktop comes back on the Mailer), `cross`, then a few `cross`es for
  the sign-in (online builds).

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

Each needs its own working folder, memory card copy and port (pick one no other test uses). The
lobby server is `imoq_lobby` (`--lobby host:port` on both). Check both logs: `[online]` lines say
who joined and who left.

### The first start's setup screen (`modern-desktop`)

`IMOQ_SETUP_TEST=<path>` answers the screen with that path after taking `setup-screen.bmp`. Use a
missing `--base` and a missing `--iso` to make it appear. A full build from a real disc image writes
about 5 GB (the archive and its unpacked files): use a folder on a real disk, not `/tmp` if that's
a RAM disk, and delete it afterwards.

### Updates (`modern-desktop`)

`tools/update_server.py --dir dist --port <port>` serves the packages `tools/package.py` wrote,
over HTTPS with its own certificate. Make a fake installed folder with these files:
- the executable you test;
- a `version.txt` and a `built.txt` older than the package's;
- an `imoq.ini` holding `update-url = https://127.0.0.1:<port>/update.json` and `update-ca = <the server's cert.pem>`.

Run from that folder. Installing restarts the game: the new process outlives your run (see
[Hygiene](#hygiene)).

### Windows

Cross-build `build/v-windows` and run the `.exe` from a folder on a Windows drive. From WSL, pass
environment variables with `WSLENV` (`WSLENV=IMOQ_INPUT:IMOQ_MEMCARD ...`) and give Windows paths
(`IMOQ_MEMCARD='D:\tests\run1\memcard'`). Copy the test executable under its own name
(`imoq_test.exe`) beside the DLLs. Don't overwrite a folder's `imoq.exe` or DLLs another tester
uses.

## Hygiene

- **A scratch folder per run**, and a copy of the save. Delete big ones when done.
- **Never write next to shared data.** A test that makes files beside `base.zip` (a rebuild marker,
  say) uses a symbolic link to it in the scratch folder instead.
- **Put back what a run changed in the build folder**: `imoq_settings.ini` (graphics settings) and
  `imoq_input.ini` are beside the executable.
- **Processes a run leaves behind:** a restart (the desktop's Restart now, an update) starts a new
  game process that your `timeout` doesn't own. Find it by its command line
  (`ps -eo pid,args | grep "<your run's arguments>"`) and stop it by its PID. Don't kill by a
  pattern that also matches your own command.
- **Background servers** (a test host, the update server, a lobby) are stopped the same way when
  the test ends.
- **Remove debug log lines** before committing, and build again after removing them.

## Before calling a change done

1. The builds it touches compile: Linux, headless, Windows.
2. The self-tests pass, with new checks for new behaviour where there's a self-test for the area.
3. A run in the game shows it working, with the pad and with the mouse where the screen takes the
   mouse, and a picture or a log line proves it.
4. What wasn't tested is said, in the commit or to whoever reviews it.
5. The scratch folders, background processes and changed settings are cleaned up.
