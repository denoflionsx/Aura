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
| `input.auto_attack(on)` → `bool` | Turns auto-attack on (`true`) or off, whatever PC Settings' Auto-attack row says (that row only controls the player's own key and pad combo). The same rule as `press`. False when the mod may not act now; true when asked, though the game may still refuse (outside a field it says so in the chat window), and `game.auto_attack` shows the result. While it's on, it presses Action as the player would. Online builds only. |
| `input.hover_target(key)` | Mouse-over casting: call it each frame a character's frame is under the mouse. A skill or item the player then uses (`input.use_skill`/`use_item` without a key, from a hotkey) goes to that character when it may (a party skill to a member, Data Drain to a drainable enemy, an enemy's skill in reach), else to the usual target; the current target stays. No click needed; it lapses a tenth of a second after the last call. It only matters with `use_skill` and `use_item`, so it's useful only in online builds. |
| `input.use_skill(id [, key])` → `bool` | Kite uses that skill now, as the skill menu would but without one (the game's own skill request): on the character with `key` when it may go there, else the usual target: Kite's target or the nearest in reach, or, for a skill cast on the party, Kite or the member chosen with Ctrl+F1-F3. The player's click or a hotkey's press, once (targeting and using count as one action). False when it may not act, or Kite can't use it now (`game.actions` doesn't list it usable). Online builds only. |
| `input.use_item(category, id [, key])` → `bool` | The same for an item Kite carries (the item menu's use). A tool goes through the item menu's own use, as `menu.act("use_item")` (so only when the Personal menu could open: out of battle, no menu open); if the game refuses it after all ("no treasure near"), the reason goes to the chat as a system line. Online builds only. |
| `input.button(action)` → `string` or nil | The pad button the player gave an action (`"map"` gives `"select"`), or nil without a scene. |
| `input.bindings(name)` → `{ keys, mouse, wheel, pad }` or nil | What the controls put on a pad button, or on a game action's button (`"ok"`: nil while there's no scene), as they are now (changes in the Controller window too). Each a list of names: `keys` as SDL names them (`"F"`, `"Return"`, `"PageDown"`), `mouse` (`"left"`, `"middle"`, `"right"`, `"x1"`, `"x2"`), `wheel` (`"up"`, `"down"`), `pad` (SDL's gamepad names: `"a"`, `"leftshoulder"`, `"righttrigger"`, `"leftx-"`). |
| `input.last_device()` → `device, pad_type` | The kind of input the player used last: `"keyboard"`, `"mouse"` or `"pad"` (nil before any), and the chosen gamepad's family: `"xbox"`, `"playstation"`, `"nintendo"`, `"other"` (nil without one). |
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

## Hotkeys

A mod can register keys the player presses for it: its own menus, windows, a meter's reset.

| Function | |
|---|---|
| `input.bind(id, name, default_key)` → `key` or `nil, why` | Registers a hotkey (at load is best). `name` is what the Mods window shows; `default_key` is a key name as SDL names it, with `Ctrl+`, `Shift+`, `Alt+` before it if wanted: `"P"`, `"F7"`, `"Ctrl+Shift+K"`, `"Keypad 1"` (an unknown name is an error). Returns the key it got, or nil and why not (`"P is the game's Cross"`). Calling it again with the same id updates the name and default. At most 32 per mod. |
| `input.hotkey(id)` → `string` | The key it's on now, `""` when none. |
| `input.set_hotkey(id, key)` → `ok [, why]` | Puts one of the mod's hotkeys on `key`, as the Mods window's rebinding does. `key` is a key name as `input.bind` takes it, `""` for none, or nil for the mod's default. The choice is kept in `ui-settings/hotkeys.txt`. Returns true, or false and why: what already has the key (`"F2 is the overlay's …"`), `"no such hotkey"`, or `"no click"` (it works only on the player's action). |
| `input.capture_key()` → `key` / `nil` | For a "press the new key" button: the call after the player's click starts it (`nil`), later calls give `nil` while it waits, then, once a key is pressed, its name with `Ctrl+`/`Shift+`/`Alt+` (`"Ctrl+J"`), `""` for Backspace or Delete (none), `false` for Esc (cancelled). That key doesn't reach the game or fire hotkeys, and the call that gives it counts as the player's action (an `input.set_hotkey` in it is taken). `nil, "no click"` without a click; `nil, "busy"` while another mod or the Mods window waits for a key. |

`on("hotkey", function(id) ... end)` runs when the player presses one (not while a text box has the
keyboard or in layout mode, not on a key's repeat, and with exactly its modifiers). That call is the
player's action: an `input.press`, `menu.act` or `chat.open` in it counts as a click's.

- **A key that's taken stays unbound:** one the game's controls use (the Controller window), the
  overlay's own (`` ` ``, F2, Ctrl+F5, Ctrl+F6; Esc, Backspace and Delete; online, its window keys),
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
