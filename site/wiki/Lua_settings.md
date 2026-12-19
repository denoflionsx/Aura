# Lua API: settings, savedata and layouts

A mod keeps three kinds of state. `settings` holds the player's options for the mod and is kept beside the game. `savedata` holds what belongs to the character and is kept with the save. The layout is where the player put the mod's windows.

## `settings`: saved options

`settings` is an ordinary table that the runtime saves for the mod in
`ui-settings/<mod>.json`, beside the game. It's loaded before the mod's files run, and written
when it changes (checked every two seconds, and at a reload or exit). Only plain values are kept:
numbers, strings, booleans, and tables of them. Functions and other values are skipped.

- `settings.default{ key = value, ... }` sets the keys that are missing. The player's saved
  choices win; new options get their defaults.
- `on("settings", fn)`: the Mods window gets a **Settings** button for the mod. The button opens a
  window that the runtime opens and closes (titled "<mod> settings"); `fn` draws its contents each
  frame while it's open. Don't call `begin_window`/`end_window` for it.
  `ui.end_window()` there is an error.

```lua
settings.default{ scale = 1.0, show_target = true, numbers = 1 }

on("settings", function()
  local c, v = ui.checkbox("The target's frame", settings.show_target)
  if c then settings.show_target = v end
  _, settings.scale = ui.slider("Size", settings.scale, 0.5, 2.0, "%.2f")
  _, settings.numbers = ui.combo("Numbers", settings.numbers, { "63 / 80", "79%" })
end)
```

## `savedata`: kept with the save

`savedata` is a table the runtime keeps for the mod **with the loaded save**, not beside the game:
in a separate file next to the save on the memory card (`dhmodNN`, beside `dhdataNN`), written
when the game saves (by hand or the autosave) and read when that save loads. So it goes with the
save: another save has its own, a renamed character keeps theirs, and what changed since the last
save is gone if the player quits without saving, as with everything else in the save. Use it for
what belongs to the character, such as a hotbar's slots; use `settings` for the player's options.

- It's `{}` until a save loads (at the title, or a new game until its first save), then that save's.
  `on("save_loaded", fn)` runs when one has (a mod loaded after that has it already).
- The same plain values as `settings`: numbers, strings, booleans and tables of them. Changes are
  handed over a few times a second. At most 16 KB a mod (more isn't kept, and the log says so).
- A mod that isn't loaded keeps what it had in a save: the file holds every mod's.
- A character that an MMO server keeps is saved on the server, and the server keeps only the game's
  save. Its `savedata` is kept on the player's device instead, per server and character slot
  (`ui-settings/characters/<server>_<port>_slot<N>.json` beside the game; in the browser, with the
  saves). It's written within seconds of a change and loaded with the character
  (`on("save_loaded")` runs). The first time, the memory card save's `savedata` becomes the
  character's. Another device starts without it.
- Tables are kept as JSON. A list (keys 1 to n, no gaps) stays a list. Any other table is kept by
  key, and a key that was a whole number (`slots[4]`) comes back a number, so `slots[4]` still
  finds it after a load. A string key made of digits (`slots["4"]`) comes back a number as well.

```lua
-- A hotbar of five slots: what's on them is the character's, the keys are the player's
for i = 1, 5 do input.bind("slot" .. i, "Slot " .. i, tostring(i)) end

local function slots()
  savedata.slots = savedata.slots or {}
  return savedata.slots
end

on("hotkey", function(id)
  local s = slots()[tonumber(id:match("%d+"))]
  if s and s.kind == "skill" then input.use_skill(s.id)
  elseif s then input.use_item(s.category, s.id) end
end)
```

## Layouts: where the player puts windows

The player can move and resize every UI mod window, even click-through ones:
- **Layout mode:** Ctrl+F6, or "Move windows" in the Mods window. Each window is outlined with its
  mod's name and title, and loses `no_inputs`, `no_move`, `no_resize` and `no_background` while
  it's on.
- **Dragging:** outside layout mode too, a window that takes the mouse (not `no_inputs` or
  `no_move`) can be dragged by a part without widgets; its place is kept as in layout mode.
- **Where it's kept:** with the mod's settings, by window title. The place is kept as fractions of
  the game window, and the size relative to the UI scale.
- **Afterwards:** outside layout mode, the player's place wins over the mod's
  `set_next_window_pos`/`_size`. In layout mode those calls are ignored, except on layout mode's
  first frame.
- **Auto-sized windows:** an `auto_resize` window keeps sizing itself; only its place is the
  player's. To let the player size one anyway, use `ui.layout_scale(title)`: the mouse wheel over
  a window in layout mode changes its scale (shown beside its name), and the mod multiplies its
  sizes by it.
- **Resetting:** "Reset layout" (per mod, in the Mods window) or "Reset all" (layout mode's panel)
  gives the mod its own placement back. A mod can forget one window's place itself with
  `ui.clear_layout(title)`, from a setting the player just changed (an "exact position" option,
  say); it does nothing in layout mode.
- **Empty frames:** use `ui.layout_mode()` to draw something in a frame that's empty now (no target
  yet), so the player can still find it and move it:

```lua
if game.target or ui.layout_mode() then
  if ui.begin_window("Target", opts) then
    if game.target then draw_target(game.target) else ui.text_disabled("Target") end
  end
  ui.end_window()
end
```

Give windows stable titles: a changing title is a different window, with a new layout entry.
