# Lua API: hud

`hud` hides and gives back the game's own HUD parts, so a mod can draw its own in their place.

| Function | |
|---|---|
| `hud.hide(part)`, `hud.show(part)` | Hide or give back one of the game's parts. |
| `hud.hidden(part)` → `bool` | Whether any mod hides it. |
| `hud.parts()` | The parts' names. |
| `hud.hide_effect(kind [, party_only])`, `hud.show_effect(kind [, party_only])` | Hide or give back one kind of the effects drawn on characters (`"condition_effects"` below hides them all), on everyone, or on the party only with `party_only`. The game draws one effect per character at a time, the first kind on in its order (`hud.effect_kinds`), so a hidden kind gives way to the next one that's on: with Ap Vorma's shields hidden, poison's bubbles show instead. The character's tint (poison, paralysis, sleep, confusion, charm, curse) follows the effect drawn. The conditions themselves stay on. |
| `hud.effect_hidden(kind [, party_only])` → `bool` | Whether any mod hides that kind (on the party only, with `party_only`). For a stat's name alone, or `"speed"`, it's true only when both kinds are hidden. |
| `hud.effect_kinds()` | The kinds' names, in the game's order: `"paralysis"`, `"sleep"`, `"confusion"`, `"charm"`, `"haste"`, `"slow"`, the stat changes as `stat_changes` names them with `" up"` or `" down"` (`"Physical attack up"`, ... `"Darkness down"`), `"regen_hp"`, `"regen_sp"`, `"poison"`, `"curse"`. A stat's name alone (`"Physical defense"`) means both its raise and its lowering, and `"speed"` both haste and slow. |

| Part | The game's |
|---|---|
| `"party_panels"` | Face, HP and SP panels along the bottom. |
| `"conditions"` | Condition icons on those panels. |
| `"target"` | The target's name and HP panel (the cursor over the target stays). |
| `"minimap"` | The map in the top right corner, with the icons over it. |
| `"damage_numbers"` | Damage numbers and their words (MISS, ...). |
| `"enemy_bars"` | The HP gauges over the enemies on screen, and Protect Break's under them (the pointers to enemies off the screen stay). |
| `"hotbar"` | Gone: the port's own hotbar was retired (a hotbar is a mod's own now). Still accepted; hiding it does nothing. |
| `"level_up"` | The LEVEL UP text over a character who gains a level (the level-up itself, its sound and the stats are unchanged). |
| `"elemental_hit"` | The Elemental Hit popup over an enemy hit on its element (the sparks, the camera shake and the damage stay). |
| `"pickup_toast"` | The quick pickup toasts (the "obtained" lines that don't stop the game). |
| `"message_window"` | The message window (what characters say, notices, event scenes' lines, a menu's help line): its box, text and cursors. It still runs, so `game.dialog` still has its words and place. |
| `"mail_notice"` | The unread mail alert in town. The sound still plays. See `game.new_mail`. |
| `"speech_bubbles"` | The speech bubbles over characters' heads: drawn clear (their places still found), their text not at all. They still come and go, so `game.bubbles` still has them. |
| `"name_entry"` | The new game's registration screen: its windows, grid, face and text. It still runs, so `game.name_entry` has it; while it's hidden the pad and the keyboard are your window's (as with `menu.replace`), and the screen's own typing is off. |
| `"critical_hit"` | The CRITICAL text over a character struck by a critical hit (the sparks, the doubled damage and its number stay). |
| `"condition_effects"` | The effects drawn on characters while a condition or a stat change lasts (Ap Vorma's shields, the sparkles of a raise, poison's bubbles), on everyone. The conditions and stat changes stay on. |
| `"party_condition_effects"` | The same, on the party only. |
| `"condition_glow"` | The tint a condition gives a character (poison's purple, paralysis' and sleep's, charm's, confusion's, curse's), on everyone; the conditions and their effects stay. Hiding one kind with `hud.hide_effect` takes its tint with it (the tint follows the effect drawn). |
| `"npc_names"` | The name plate of a person Kite targets (one of the people `game.npcs` lists), and Monsieur's name tag at the Springs of Myst. Enemies' and party members' target panels stay; `"target"` hides those. |
| `"player_names"` | Online builds: the names over the other players' heads, in Kite's party or not (staff tags too). `game.players` and `game.npcs` (which leaves the party out) have what a mod needs to draw its own. Elsewhere there are none, and hiding it does nothing. |
| `"auto_attack"` | Online builds: the Auto-attack label in the picture's bottom-right corner while auto-attack is on (bright while it swings). `game.auto_attack` has what a mod needs to draw its own. |
| `"loot_roll"` | The online builds' loot roll window (Need, Greed, Pass and the results). The rolls go on: `game.loot` has them and `game.loot_choose` answers. Elsewhere there's no window, and hiding it does nothing. |
| `"map_arrow"` | Kite's arrow on the minimap, on the screen and in `ui.map_image`'s picture. The game turns it by `-game.map.kite.facing`: at 0 it points up in fields and dungeons, and down in towns. |

A part stays hidden only while a mod that hid it still draws: if an error stops that mod's frame
handlers, or it has no `frame` handler at all, the game's part comes back. The Mods window lists
what each mod hides. Call `hide`/`show` at load, or every frame to follow a setting.
