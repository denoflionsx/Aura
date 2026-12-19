# UI mods

UI mods are Lua scripts in a mod that draw an interface of their own over the game with Dear ImGui: unit frames, bars, lists, a hotbar, whole menus. They can hide the game's own HUD parts and draw replacements.

They read the game, and act on it only for the player. When the player clicks one of the mod's widgets, drops something on one, or presses one of its hotkeys, a mod may press a pad button, target a character, use a skill or item, or do what the game's open menu does on confirm. It never acts on its own.

> **Note** The full reference is the [[Lua_API]] and its pages. Finished mods to learn from are on [[Example_mods]].

## Principles

- **Presentation, and the player's own actions.** A UI mod shows things and reads the game. It doesn't change the game's state, its saves, or what's sent online by itself. What it does is what the player could do in the same place, one action a click. There's no way to set a value.
- **What the player could know.** The API gives what the game shows, or what Kite's game holds about itself, its party and what's on screen. Where a number the game never shows is useful (an enemy's exact HP), it's a deliberate, listed choice.
- **Sandboxed.** Lua 5.5 without files, the OS, or loading code from disk; an instruction budget per call and a memory cap per mod. An error disables that mod's handler, with a line in the log and a notice in the corner, never a crash.
- **Off the game's thread.** Mods read a copy of the game's state taken once per game frame, so the game is never stopped or raced.

## A first mod

Make a folder `mods/my-hud/ui/` beside the game, and put `hud.lua` in it:

```lua
-- Kite's HP as a bar, bottom left; the game's party panels hidden.
hud.hide("party_panels")
settings.default{ width = 240 }

on("frame", function()
  local p = game.player
  if not p then return end
  ui.set_next_window_pos(game.screen.x + 20, game.screen.y + game.screen.h - 80, "first")
  if ui.begin_window("Kite", { no_title = true, no_background = true, auto_resize = true, no_inputs = true }) then
    ui.text(p.name .. "  Lv " .. p.level)
    ui.progress(p.hp / math.max(1, p.hp_max), settings.width, 14, p.hp .. " / " .. p.hp_max, 0xff40c060)
  end
  ui.end_window()
end)
```

Turn it on in the Mods window (the `` ` `` menu, Game, Mods), click **Save**, and restart the game
so the mod list takes effect. From then on, Ctrl+F5 loads the scripts again after you edit them.

## Where scripts live

A UI mod is any mod (a folder or a `.zip` in `mods/`, turned on in the Mods window) with a `ui/`
folder:

```
mods/my-hud/
  ui/
    draw.lua        scripts: ui/*.lua only (not in subfolders)
    frames.lua
    settings.lua
    icons/hp.png    images: any .png anywhere under ui/
```

- **Scripts:** a mod's `ui/*.lua` files all run in one Lua state, in name order (`draw.lua`, then
  `frames.lua`, then `settings.lua`). A global one file sets is there for the files after it, and
  for every handler.
- **Zips:** in a zip, `ui/` may be at the top or one folder down (a zip made of the mod's folder).
- **Name:** the mod's name is its folder's name (or the zip's file name). It names the mod's
  settings file and labels its log lines.
- **Trying a mod:** `IMOQ_UI_MOD=dir[;dir...]` loads mod folders from anywhere, in addition to
  those in the mods folder, without installing them.

## How scripts run

- **When:** each mod's files run when the game starts, and again at a reload (Ctrl+F5, or "Load
  again" in the Mods window). Then the `load` event runs. After that, the `frame` handlers run
  once per presented frame (at your display's rate), inside the overlay's ImGui frame, on the
  host's thread.
- **Separate states:** each mod has its own Lua state. Mods can't see each other's globals.
- **Lua 5.5, sandboxed:**
  - you get the base library, `string`, `table`, `math`, `utf8` and `coroutine`;
  - `io`, `os`, `debug` and `package` aren't there;
  - neither are `dofile`, `loadfile`, `collectgarbage`, `require` or `string.dump`;
  - `load` takes text only, never binary chunks.
- **Instruction budget:** every call into a mod (a file's body, a handler) may run 2 million Lua
  instructions in a frame call, and 10 times that for loading. Past that, the call stops with an
  error. `IMOQ_UI_BUDGET` changes the frame budget.
- **Memory:** each mod may hold 32 MB (`IMOQ_UI_MEMORY`, in MB). Past that, allocation fails with
  an error.
- **Errors:**
  - an error ends only that call, and is logged with its file and line;
  - it shows for a while in the corner, and stays in the Mods window;
  - an error in a `frame` handler stops that mod's frame handlers until the next reload, so a
    broken frame doesn't repeat sixty times a second;
  - if a mod's handlers stop, the game's HUD parts that mod hid come back.
- **Begin and end calls:** ImGui needs every `begin_*`/`push_*` to have its `end_*`/`pop_*`. The
  runtime tracks them:
  - an end that doesn't match the newest thing open is an error that names what is open;
  - whatever a call leaves open (because of an error, say) is closed after it, so one mod can't
    break the frame for the others.
- **Window names:** two mods can use the same window titles; each mod's windows are its own.

## Online

- UI mods work in online sessions.
- A mod's `ui/` folder is the player's own: it never makes players' setups differ, so others in a
  session don't need your UI mods.
- What `game` shows is your own game's view of the session.
- `input.press` is the same as you pressing the button.

## Testing and debugging

| | |
|---|---|
| Ctrl+F5 / "Load again" | Loads every UI mod's scripts again (their settings saved first). |
| Ctrl+F6 / "Move windows" | Layout mode. |
| The Mods window | Each UI mod: its files, running or stopped, its last error, the HUD parts it hides, **Settings** and **Reset layout**. |
| `log(...)` | Lines go to `imoq.log` beside the game, as `[ui:<mod>] ...`. |
| `IMOQ_UI_MOD=dir[;dir]` | Loads mod folders from anywhere. |
| `IMOQ_UI_BUDGET=N` | A frame call's instruction budget (2000000). |
| `IMOQ_UI_MEMORY=MB` | A mod's memory cap (32). |
| `imoq --ui-mods-selftest` | The runtime's own checks; their results go to `imoq.log`. |
| `IMOQ_INPUT="frame:uiclick=x/y"` | Automated runs: a click of the window's mouse at a point of the picture (fractions), for mods' widgets. |

## Errors you may see

| Message | Meaning |
|---|---|
| `draw inside ui.begin_window ... ui.end_window` | An item drawn outside a window. |
| `end_window, but the newest thing open is a table (begin_table)` | Ends out of order. Close the newest first. |
| `..., but nothing is open` | An end with no begin. In a settings handler, the window is the runtime's. |
| `an empty label (give it one, or "##name" for none shown)` | A widget with `""` as its label. |
| `no event "x" (frame, load, battle, ...)` | `on` with an unknown event. |
| `no HUD part "x" (party_panels, ...)` | `hud.hide` with an unknown part. |
| `no button or action "x"` | `input.press` with an unknown name. |
| `no style colour "x"` | An unknown colour name for `push_style_color`. |
| `"x": when is always, first, once or appearing` | A bad `when` for `set_next_window_pos`/`_size`. |
| `took too long (its call ran out of instructions)` | A call ran too long: a loop without end, or too much work in a frame. |
| `not enough memory` | The mod passed its memory cap. |
