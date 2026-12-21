# Lua API: input

`input` acts for the player: it presses the pad's buttons, targets characters, uses skills and items, and gives a mod hotkeys of its own. Every action needs the player's click, drop or hotkey press.

**The rule:** a mod acts only for the player.
- `input.press` works only in a call where the player acted on that mod: clicked one of its widgets
  (`button`, `small_button`, `invisible_button`, `selectable`, `menu_item` or `is_item_clicked`
  returning true), pressed Enter in one of its text boxes, dropped something on it, or pressed one
  of its hotkeys.
- Each action allows one press.
- Nothing is pressed in layout mode, or without a scene.

So a mod can be a skill bar or a clickable frame, but it can't play the game by itself.

| Function | |
|---|---|
| `input.press(name [, name...])` → `bool` | Presses those buttons together for the next two game frames (a tap). Returns false (and does nothing) when the mod may not act now. |
| `input.allowed()` → `bool` | Whether `press` would act now. |
| `input.target(key)` → `bool` | Kite's target becomes the character with that `key` (a party member, an enemy, the target), held as the game's targeting lock holds one (Tab). The same click rule as `press`. False when it may not act or the key isn't a live character in `game`; true when asked, though the game may still refuse (out of range, a menu open), and `game.target` shows the result. False for Kite himself. The keyboard's Tab, Shift+Tab and Esc use the same lock. |
| `input.auto_attack(on)` → `bool` | Turns auto-attack on (`true`) or off, whatever Aura Settings' Auto-attack row says (that row only controls the player's R key and holding the attack button). The same rule as `press`. False when the mod may not act now; true when asked, though the game may still refuse (outside a field or dungeon a short notice says so), and `game.auto_attack` shows the result. While it's on, it presses Action as the player would. |
| `input.hover_target(key)` | Mouse-over casting: call it each frame a character's frame is under the mouse. A skill or item the player then uses (`input.use_skill`/`use_item` without a key, from a hotkey) goes to that character when it may (a party skill to a member, Data Drain to a drainable enemy, an enemy's skill in reach), else to the usual target; the current target stays. No click needed; it lapses a tenth of a second after the last call. It only matters with `use_skill` and `use_item`. |
| `input.use_skill(id [, key])` → `bool` | Kite uses that skill now, as the skill menu would but without one (the game's own skill request): on the character with `key` when it may go there, else the usual target: Kite's target or the nearest in reach, or, for a skill cast on the party, Kite or the member chosen with Ctrl+F1-F3. The player's click or a hotkey's press, once (targeting and using count as one action). False when it may not act, or Kite can't use it now (`game.actions` doesn't list it usable). |
| `input.use_item(category, id [, key])` → `bool` | The same for an item Kite carries (the item menu's use). A tool goes through the item menu's own use, as `menu.act("use_item")` (so only when the Personal menu could open: out of battle, no menu open); if the game refuses it after all ("no treasure near"), a short notice gives the reason. |
| `input.button(action)` → `string` or nil | The pad button the player gave an action (`"map"` gives `"select"`), or nil without a scene. |
| `input.bindings(name)` → `{ keys, mouse, wheel, pad }` or nil | What the controls put on a pad button, or on a game action's button (`"ok"`: nil while there's no scene), as they are now (changes in the Controller window too). Each a list of names: `keys` as SDL names them (`"F"`, `"Return"`, `"PageDown"`), `mouse` (`"left"`, `"middle"`, `"right"`, `"x1"`, `"x2"`), `wheel` (`"up"`, `"down"`), `pad` (SDL's gamepad names: `"a"`, `"leftshoulder"`, `"righttrigger"`, `"leftx-"`). |
| `input.last_device()` → `device, pad_type, cursor, source` | The kind of input the player used last: `"keyboard"`, `"mouse"` or `"pad"` (nil before any), and the chosen gamepad's family: `"xbox"`, `"playstation"`, `"nintendo"`, `"other"` (nil without one). The controller pointer reports `"mouse"` and sets `cursor` to true. Its source is `"stick"` or `"trackpad"`, otherwise nil. |
| `input.buttons()`, `input.actions()` | The names below. |

**Names:**
- **Pad buttons:** `cross`, `circle`, `square`, `triangle`, `l1`, `r1`, `l2`, `r2`, `l3`, `r3`,
  `start`, `select`, `up`, `down`, `left`, `right`.
- **Game actions:** these press the button the player assigned in the game's options, so prefer
  them: `action`, `personal`, `chat`, `option`, `map`, `ok`, `cancel`, `cam_in`, `cam_out`,
  `cam_reset`, `cam_mode`.

```lua
if ui.button("Map") then input.press("map") end
if ui.is_item_hovered() then ui.tooltip("Presses " .. (input.button("map") or "?")) end
```

The window holding such buttons must take the mouse, so leave out `no_inputs`. Clicks on it don't
reach the game.

## Controller chords and live panels

In `on("frame")`, call `input.bind_pad(id, modifier, button)` each frame the binding applies.
Use `l2`, `r2`, `l2+r2`, `r2+l2`, `l1` or `r1` with a different button from `cross`, `circle`, `square`, `triangle`,
`left`, `right`, `up`, `down`, `l1`, `r1` or `start`. Pressing that button with the modifier down
fires `on("hotkey")` once and allows one action. `input.pad_held(button)` reports the controller
state for highlighting. On-screen pad buttons also support chords and use PlayStation prompts.
Browsers report standard gamepads as `other`.

Both triggers take priority over single triggers. Bind both orders for the same button to distinguish
which trigger came first. A lone `l2+r2` binding accepts either order. Simultaneous presses start on
the left. `input.pad_held("r2+l2")` and `input.pad_held("l2+r2")` always check order. Releasing
one trigger makes the other the new first trigger. The HUD editor suspends chords and held states.

Use `input.bind_pad(id, trigger, button, double_id [, ms])` to give the second press
of a trigger a different action. Tap, release, then hold the same trigger and press
the button. For ordered chords, double-tap the first trigger. Check the active set
with `input.pad_held(trigger, true)`. The interval between presses defaults to 200 ms
(50–1000). Use the same interval for every binding on a trigger. A single unused tap
waits for the interval to end. A chord consumes the tap.

An unused modifier sends a tap to the game on release. Bind `input.bind_pad(id, button)` with
a single shoulder, trigger, `l3` or `r3` to handle its tap instead. A bound button loses its native hold action.

Call `input.navigate()` each frame a live panel is open. The D-pad, arrows, OK, Enter and
Space operate its widgets. Modified shortcuts such as Shift+Space still fire their hotkeys.
The left stick and WASD still control movement. The right stick controls the camera unless a focused panel has scrollable details. Cancel, controller Back, Escape and Backspace send the panel's mod a `nav_cancel` hotkey. Chords and live
navigation yield to native menus, cutscenes, dialogue, text entry and controller settings.
In a replaced menu, call `input.navigate()` to handle Cancel with `nav_cancel` while a confirmation
or slot picker is open. Otherwise Cancel closes the game menu. A focused replacement can use
`input.bind_pad` alongside `input.navigate()` to capture a chord before ordinary navigation.

```lua
local panel, focus = false, false
on("hotkey", function(id)
  if id == "panel" then panel, focus = true, true end
  if id == "nav_cancel" then panel = false end
end)
on("frame", function()
  input.bind_pad("panel", "r2", "start")
  if not panel then return end
  input.navigate()
  if ui.begin_window("Actions", { focus = focus }) then
    if ui.button("Close") then panel = false end
  end
  ui.end_window()
  focus = false
end)
```

## Hotkeys

A mod can register keys the player presses for it: its own menus, windows, a meter's reset.

| Function | |
|---|---|
| `input.bind(id, name, default_key)` → `key` or `nil, why` | Registers a hotkey (at load is best). `name` is what the Mods window shows; `default_key` is a key name as SDL names it, with `Ctrl+`, `Shift+`, `Alt+` before it if wanted: `"P"`, `"F7"`, `"Ctrl+Shift+K"`, `"Keypad 1"` (an unknown name is an error). Returns the key it got, or nil and why not (`"P is the game's Cross"`). Calling it again with the same id updates the name and default. At most 64 per mod. |
| `input.hotkey(id)` → `string` | The key it's on now, `""` when none. |
| `input.set_hotkey(id, key)` → `ok [, why]` | Puts one of the mod's hotkeys on `key`, as the Mods window's rebinding does. `key` is a key name as `input.bind` takes it, `""` for none, or nil for the mod's default. The choice is kept in `ui-settings/hotkeys.txt`. Returns true, or false and why: what already has the key (`"F2 is the overlay's …"`), `"no such hotkey"`, or `"no click"` (it works only on the player's action). |
| `input.capture_key()` → `key` / `nil` | For a "press the new key" button: the call after the player's click starts it (`nil`), later calls give `nil` while it waits, then, once a key is pressed, its name with `Ctrl+`/`Shift+`/`Alt+` (`"Ctrl+J"`), `""` for Backspace or Delete (none), `false` for Esc (cancelled). That key doesn't reach the game or fire hotkeys, and the call that gives it counts as the player's action (an `input.set_hotkey` in it is taken). `nil, "no click"` without a click; `nil, "busy"` while another mod or the Mods window waits for a key. |

`on("hotkey", function(id) ... end)` runs when the player presses one (not while a text box has the
keyboard or in layout mode, not on a key's repeat, and with exactly its modifiers). That call is the
player's action: an `input.press`, `menu.act` or `chat.open` in it counts as a click's.

- **A key that's taken stays unbound:** one the game's controls use (the Controller window), the
  overlay's own (`` ` ``, Tab, F2, Alt+Enter, Ctrl+F1-F3, Ctrl+F5, Ctrl+F6, Esc, Backspace and Delete;
  R with the Auto-attack row on; online, its window keys),
  or another mod's hotkey. The Mods window shows it with what has the key.
- **The player rebinds them** in the Mods window, under the mod: click the key, press another
  (Backspace for none, Esc to cancel), or Default for the mod's. Their choice is kept in
  `ui-settings/hotkeys.txt`, whatever the mod's default says later.

```lua
input.bind("personal", "SmurfUI Personal menu", "P")
on("hotkey", function(id)
  if id == "personal" then show_personal = not show_personal end
end)
```
