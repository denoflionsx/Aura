# UI mods

Client-side mods that add to, change or replace the game's interface with Dear ImGui parts, written
in Lua. The end goal: a mod can be a whole custom HUD, in the spirit of FFXIV's DelvUI. That means
unit frames for Kite, his party and his target, cast and skill bars, and a party list, each movable,
resizable and configured in the mod's own settings window. The game's own panels are hidden where
the mod replaces them.

Branch: `modern-ui-mods`, from `modern`. It merges back into `modern` when it's ready, then up the
usual chain.

## Principles

- **Presentation only.** A UI mod shows things and reads the game. It doesn't change the game's
  state, its saves or what's sent online; anything it does is what a player could do with the pad.
  So, as looks-only mods already can (docs/online.md), UI mods can differ between players in an
  online session.
- **What the player could know.** The API gives what the game shows or what Kite's game holds
  about itself, its party and what's on screen, not hidden data (other players' items, unseen
  enemies' stats). Where a stat the game never shows is useful (an enemy's exact HP), it's a
  deliberate, listed choice.
- **Sandboxed, as the server's scripts are** (docs/server-scripting.md):
  - Lua 5.4 without `io`, `os`, `debug`, `package` or binary chunks;
  - an instruction budget per call and a memory cap per mod;
  - an error disables that mod's callback, with a line in the log and a notice in the overlay,
    never a crash.
- **Off the game's thread.** Mods run where the overlay draws (the host's thread). They read a
  snapshot of the game's state, copied once per game frame, so the game is never stopped or raced.
- **Both renderers.** Everything draws through the overlay's ImGui, which the GPU renderer and the
  Vulkan renderer (PR #1) both present.

## Where mods live

In the existing mods system (`mods/`, `load_order.txt`, the Mods window): a mod folder or zip with a
`ui/` folder holding `*.lua` files, plus the mod's own images (`ui/*.png`). One Lua state per mod,
loaded in load order. A mod's settings are saved by the runtime as JSON beside the game
(`ui-settings/<mod>.json`), not inside the mod. A reload key (and a button in the Mods window)
loads them again.

## The API (first sketch)

**Events:**
- `on("frame", fn(dt))`: each presented frame, where the mod draws.
- `on("load", fn())`.
- `on("battle", fn(started))`.
- `on("area", fn(place))`.
- `on("settings", fn())`: the mod's settings window is open; draw its contents.

**Reading the game** (read-only tables, refreshed each game frame):
- `game.player`: name, class, level, HP/SP and their maximums, conditions (buffs, debuffs, each
  with time left where the game has it), position, facing.
- `game.party[1..2]`: the same for the party members.
- `game.target`: what Kite targets: an enemy, NPC or object, its name, HP as the game shows it, and
  its distance.
- `game.enemies`: those the game has on screen in a battle.
- `game.battle`: whether in battle, the battle's state, the selected command.
- `game.place`: town, field or dungeon, floor and room, and the time.
- `game.skills`, `game.items`: Kite's lists, as the menus show them.
- `game.screen`: the picture's rectangle in the window, and the UI scale, so a mod can anchor to the
  picture or to the window.

**Drawing:** ImGui, bound closely so ImGui's own documentation applies:
- windows (`ui.begin_window`, flags for no title, no background, click-through);
- text, buttons, sliders, checkboxes, colour pickers, combos, tables, progress bars, tooltips;
- a draw list for free shapes (rects, rounded rects, circles, lines, polygons, text);
- `ui.image(name, ...)`, where `name` is one of the mod's PNGs or a game picture by name (item and
  skill icons, portraits);
- fonts and sizes from the overlay's font set, scaled with the UI scale.

**Replacing the game's UI:** `hud.hide(part)` and `hud.show(part)` for the game's own panels:
- `"party_panels"`: the face, HP and SP panels (`ccMenuCtrl::FacePanelDisp`);
- `"conditions"`;
- `"minimap"` (world.cpp, dungeon.cpp; `port/game/hud_scale.cpp` already places it);
- `"battle_commands"`;
- `"damage_numbers"`;
- `"message_window"` (only to restyle it; its text still has to reach the player).

Each is a hook where the game draws that part. A part is hidden only while a mod that asked for it
is on, and the overlay lists which mod hid what.

**Settings:** `settings` is a table the runtime saves and loads for the mod. A mod declares its
defaults, and the overlay's Mods window gets a Settings button that opens the mod's settings
window.

**Later (not presentation-only, needs care):** acting on the game the way the pad does, e.g.
clicking a party frame to target that member, or a skill bar that sends the same input as choosing
the skill. That would go through the input layer (`PC_PadPress`-style), never by writing game
state.

```lua
-- mods/simple-hud/ui/hud.lua: Kite's HP and SP as two bars, the game's panels hidden
hud.hide("party_panels")
settings.default{ x = 40, y = 600, width = 260 }

on("frame", function()
  local p = game.player
  ui.set_next_window_pos(settings.x, settings.y, "first")
  if ui.begin_window("Kite", { no_title = true, no_background = true, auto_resize = true }) then
    ui.text(p.name .. "  Lv " .. p.level)
    ui.progress(p.hp / p.hp_max, settings.width, 14, string.format("%d / %d", p.hp, p.hp_max), 0xff40c060)
    ui.progress(p.sp / p.sp_max, settings.width, 10, nil, 0xffc08030)
  end
  ui.end_window()
end)
```

## Milestones

1. **Lua host on the client.** *Built* (`port/host/ui_mods.cpp`):
   - `IMOQ_UI_MOD=dir[;dir]` loads mod folders besides the mods folder's, for trying a mod;
   - `IMOQ_UI_BUDGET` sets a frame call's instructions (2 million);
   - `IMOQ_UI_MEMORY` sets a mod's MB (32);
   - `--ui-mods-selftest` runs 18 checks; their result is in `imoq.log`.
   
   The plan for it:
   - Lua 5.4 (`third_party/lua`, as on the server) with the server's sandbox: budget, memory cap,
     errors.
   - `ui/*.lua` loaded from the mods that are on, one state each.
   - `on("frame")` run inside the overlay's frame; a minimal `ui` (window, text, button).
   - Reload; errors shown in the overlay.
   - A self-test, as the server's has.
2. **The ImGui binding:** the widgets above, the draw list, fonts and the UI scale, mod and game
   images.
3. **The game snapshot:**
   - the game thread fills a plain struct each game frame (player, party, target, battle, place,
     screen), copied under a lock;
   - the runtime turns it into the read-only `game` table.
4. **Hiding the game's parts:** hooks in the HUD drawing code for each part, driven by `hud.hide`.
5. **Settings:** the saved table, defaults, the Settings button, moving and resizing a mod's windows
   with the mouse and keeping where they were put.
6. **A sample HUD mod** (in the repository's `mods/` examples): unit frames for Kite, the party and
   the target, a party list, conditions with timers, an enemy list in battle. It doubles as the
   test of the API.
7. **Later:** acting through the input layer (targeting, skill bars), and sharing a UI mod with a
   session or not (online).

## Open questions

- **Online.** Can UI mods be on in online sessions? They're presentation-only, so the default
  would be yes, as for looks-only mods.
- **Hidden information.** Which hidden numbers may the API show: an enemy's exact HP, its level,
  resistances?
- **The Vulkan PR (#1).** It changes the overlay (`debug_overlay.cpp` rewritten, ImGui 1.93). The
  binding should only use the overlay's ImGui context and frame, so it works with either.
