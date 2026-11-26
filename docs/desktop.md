# The desktop as the launcher

Branch: `modern-desktop`, from `online` (then named `modern-online`, where the launcher, its updater and the packaging
live), merged back. What fits every build is on `main`: the taskbar's start button, PC Settings
with its Display, Data and Mods pages, Restart now, and the first start's setup screen. The online
branch adds the pages it alone can have: Game (`imoq.ini`, which only it reads), The World's
sign-in, Updates, and the launcher's retirement. The shared files are the same on both; the host
says which pages a build has (`imoq_dt_page_available`).

**Goal:** the separate launcher (`launcher/`, Rust + egui) goes away. Everything it does moves into
the game itself, on the game's own desktop: the "Altimit" PC screen that comes after the title,
with its six icons. A player starts the game's executable, and the desktop is where they set it up,
go online, manage mods and update.

The launcher already looks like the desktop. Its pages (The World, Communications, Accessory,
Data) and its theme copy the game's own Altimit OS, so this is mostly bringing it home.

## What the launcher does today

| Launcher | What it does | Where it goes |
|---|---|---|
| **The World**: Play offline, Host, Join by address | Starts the game with `--host` / `--join` | The desktop's own **The World** icon: a short sign-in sheet before the game's login (offline, host, join, a lobby session) |
| **The World**: "Log straight into The World" | `--quick-start` | A setting (Settings, Play). Still skips the title and desktop when on |
| **Communications**: lobby address, session list, Join | Lists `imoq_lobby` sessions, starts with `--lobby-join` | The same sheet's **Sessions** tab (online branch; `online::refresh_lobby`, `join_lobby_session` exist) |
| **Accessory**: account name, theme | `imoq.ini`, `altimit.ini` | Settings, Account. The theme becomes the port windows' look |
| **Accessory**: display (widescreen, fullscreen, window size, menu size, HUD scale, renderer, super-sampling, resolution, interpolation, anti-flicker, tester report) | `imoq.ini` | Settings, Display. Most of it already exists in the overlay's Graphics & Display window (F2) |
| **Accessory**: co-op | `imoq.ini` | Settings, Play |
| **Data**: game folder, base.zip status, disc image, "build it" | The first start builds `base.zip` from the disc | First-run setup (below), plus Data, Game data |
| **Data**: mods list, open the mods folder | Lists `mods/` | Data, Mods: the overlay's Mods window, moved here |
| **Data**: files (options, saves) | Paths, "open the folder" | Data, Files |
| **Updates**: check, download, install, restart | `update.json` via curl and tar; replaces the files, restarts | Data, Updates, and a notice on the desktop |

The server's own updater (`imoq_server_update`) isn't part of this and stays as it is.

## How it looks and where it lives

**Native, and with the mouse** (the maintainer: "make the required menus native and mouse
responsive"). Nothing here is an ImGui window. The new pages are drawn by the game in its own menu
windows, text and cursor, and every one works with the pad and the mouse, as the game's screens do
in the port (`pc_input.h`: rows measured as drawn, hover moves the cursor, a click is OK, the right
button is Cancel).

**The taskbar is the game's own.** The desktop already has a taskbar along its bottom, with a
**start** button and task boxes (part of its background art, `Back[1]`). The port makes it work: the
start button lights under the mouse and a click on it opens the desktop's **Options** menu, as the
pad's Start button already does (`ccThDtMenu`, with the game's own checks). Its place is measured
from the background as drawn, so it follows the picture.

**The Options menu is the Start menu.** The desktop's Options (`ccDtMenu`, `dtmenu.cpp`: Controller,
Vibrate, Adjust Screen, Sound, Voiceover, Movie Text, Title Screen) gets one more entry, **PC
Settings**, a page listing the port's pages this build has: Display, Game, Data, Updates. (One
entry: the menu's text holds eight lines.) Each is a list of rows, a
label and its value, drawn in the game's window with its cursor (`PortMenu` / `PortMenuDisp`).
Up and Down choose a row, Left and Right step its value, OK or a click steps it on. The rows come
from the host (`port/include/pc_desktop.h`, `port/host/desktop_options.cpp`), which applies and saves
each change.

**The game's six icons** stay the game's. The World gets its sign-in step (below) when online
sessions move here.

**The overlay keeps its windows** (the ` menu) for testers, as decided.

## Starting without a launcher

1. **First run, with no game data.** The game can't show its title without `base.zip`, and building
   it needs the disc image. So before the game boots, the host shows a **setup screen** (ImGui, no
   game yet): it finds the disc image beside the executable, or lets the player pick one (SDL3's
   `SDL_ShowOpenFileDialog`), and builds `base.zip` with a progress bar. Today that happens with
   only the launcher's note to explain it.
2. **Normal start:** title, then the desktop. The setup screen is skipped.
3. **Quick start on:** straight into The World, as `--quick-start` does now. The desktop's
   taskbar is still reachable later from the overlay's menu.

Command-line options stay as they are, for testing and for shortcuts.

## Settings: live, or on restart

| Live | On restart |
|---|---|
| Widescreen, HUD scale and layout, menu size, interpolation, anti-flicker, co-op, quick start, account name (before going online), theme | Renderer (Vulkan, the old GPU renderer, paraLLEl-GS), super-sampling and internal resolution where the renderer can't rebuild in place, fullscreen and window size if SDL can't switch cleanly |

A setting that needs a restart says so, and **Restart now** relaunches the executable with the same
arguments (the launcher's `restart`, done from inside). Each one should first be checked: several
"restart" settings may turn out to be live already. The Vulkan renderer rebuilds its targets on a
resize (`create_scene_targets`).

Settings are saved where they are now: `imoq.ini` for options, the overlay's settings file for its
own. The launcher's `altimit.ini` keys (theme, update URL and certificate) move into `imoq.ini`.

## Online from the desktop (online branch)

`online::start` runs at startup from `--host` / `--join`, but `online::host_session()` and
`join_lobby_session()` already start a session mid-run: the overlay's F4 window hosts and joins
lobby sessions with them (`port/host/debug_overlay.cpp`, online branch). The sign-in
sheet uses them, **before** the save's character loads (The World icon, before the game's login),
which is where a command-line session starts now. To check:

- that nothing else assumes the session began at startup: the content and mods check that keeps
  sessions compatible, the online build number, body/look setup;
- leaving a session and going back to the desktop (today a session lasts the whole run);
- the name: the account name is used until the save's character loads, as now.

## Updates from inside the game

A C++ port of `launcher/src/update.rs`, using the same `update.json`, the same curl and tar
subprocesses (no new libraries; Windows 10+ and Linux have both), and the same "kept" files.

- **Check:** at the desktop, in the background, at most once a day. A notice on the taskbar when
  there's something new.
- **Download** in the background into `.update/`, verified by size and SHA-256.
- **Install** needs the executable replaced while it runs. On Linux, files are replaced by rename.
  On Windows a running `.exe` can't be overwritten, but it can be renamed: rename `imoq.exe` to
  `imoq.exe.old`, move the new one in, relaunch, and delete `*.old` on the next start. The DLLs
  (`parallel_gs.dll`, `imoq_mpeg.dll`) work the same way.
- **Server packages** keep `imoq_server_update`.

## Packaging and the launcher's retirement

1. **Transition release:** the game does everything; the launcher still ships, opens straight into
   the game, and says it's going away.
2. **Next release:** the launcher is no longer packaged. `tools/package.py` stops building
   `launcher/`, and the package's shortcut and README point at the game's executable.
3. **Later:** `launcher/` is deleted from the repository. The server updater (`server_update.rs`,
   same crate) moves to its own small crate first, or is rewritten as part of the server.

## Milestones

1. **Taskbar and Start menu**, native: the desktop's start button with the mouse, the Options
   menu's port pages, and the first page, **Display** (the overlay's Graphics & Display settings).
   *Done.*
2. **Settings**: a **Game** page for `imoq.ini`'s options (widescreen, fullscreen, window size,
   renderer, super-sampling, two players, start in The World, tester report, name), edited in place
   (`port/host/config_file.cpp`, comments kept). Options read only at startup say "(on restart)"
   and a **Restart now** row appears: the game quits and starts again with the same command line.
   The name is typed with the keyboard (the game's text input). *Done.*
3. **Data**: a **Data** page (the game data's state; the disc image, typed; "Rebuild game
   data", confirmed, done at the next start before `base.zip` is opened, when the disc image is
   there; open the game's, mods and saves folders) and its **Mods** page (each mod on or off, L1
   and R1 move it in the load order; `load_order.txt`, read at the next start). Changes that wait
   for one bring Restart now. *Done.*
4. **First-run setup**: with no `base.zip` and no disc image where it's looked for (or one the
   game data couldn't be built from), a setup screen asks for the disc image before the game boots:
   a file dialog (SDL3), a file dropped on the window, or its path typed. The build then runs with
   its progress, and the disc image that worked is kept in `imoq.ini` (`iso`). This one screen is
   the overlay's, in the launcher's Altimit colours, with the mouse, keys and pad: the game's own
   menus come from the data it builds. `IMOQ_SETUP_TEST=path` answers it in tests. *Done.*
5. **The World sign-in**: choosing The World first opens a native page in the desktop's menu
   window: Log in alone, Host a session, an address to join (typed) and Join that address, the
   lobby server (typed, kept in `imoq.ini`) and who's playing on it, each session joinable. Cancel goes
   back to the desktop. It isn't shown while a session runs (hosted, joined, `--host`/`--join` or F4),
   nor again once the player went in alone this run: the story sends players back to the desktop
   often, for mail and the board. A session that ended shows it again. *Done.*
6. **Updates**: an **Updates** page (installed and latest version, what's new, Check now,
   Download with its progress, Install and restart, Check at start) and the updater behind it
   (`port/host/updater.cpp`, the launcher's ported: the same `update.json`, curl and tar, kept
   files, SHA-256 check, never an older package). Installing renames each replaced file aside
   (`.old`: the running executable too) and restarts into the new one; the leftovers go at the
   next start. A check runs in the background at start (`update-check`, on by default; packages
   only, not development builds), and the taskbar's start button pulses while an update waits.
   Its settings are `imoq.ini`'s `update-url`, `update-ca`, `update-check` (the launcher's
   `altimit.ini` still read in the transition release). *Done.*
7. **Packaging**: the transition release, then the launcher dropped. *The transition is done:* the
   launcher is cut down to starting the game, moving its settings (`altimit.ini`: quick-start,
   update-url, update-ca, update-check) into `imoq.ini` once, and a notice that it's going away
   (it closes by itself). Its lobby, pages and updater are gone; `config.rs` and `update.rs` stay,
   for the server updater (`imoq_server_update`, built from the same crate on `server`). The
   packages' README starts players on the game itself. `tools/package.py` still ships the launcher
   (`LAUNCHER = True`), because an older launcher's updater only takes a package that has one.
   **The release after:** `LAUNCHER = False` (or `--no-launcher`). On `server`, keep
   building the crate there (`tools/build_launcher.sh`), whatever `LAUNCHER` says: the server
   package's updater comes from it. Later still, `launcher/` can go once the server updater has a
   crate of its own.

## Decisions (the maintainer, 2026-11-25)

- **The taskbar**, not more hooks into the game's own icons.
- **Native menus, mouse responsive**: the game's own windows and taskbar, not ImGui.
- **One transition release** of the launcher, then it's dropped.
- **The overlay keeps the windows too**, reachable from the ` menu for testers.
