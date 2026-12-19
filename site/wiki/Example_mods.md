# Example mods

Four UI mods come with Aura's source as examples, from small to complete. Each is made only with the [[Lua_API]], and each is a good place to see how the calls fit together.

> **Note** They're in the `examples/ui-mods` folder of Aura's source. To try one, copy its folder into the `mods` folder and turn it on in the Mods window, or point `IMOQ_UI_MOD` at it.

## unit-frames

A small HUD in the spirit of FFXIV's DelvUI.

- **Kite's frame and the target's frame**, side by side under the middle of the picture: name, level, class (Kite) or distance (target), a wide HP bar coloured by what's left, SP, and conditions.
- **The party list** on the left: each member's class colour, name, level, HP and SP, and conditions.
- **The enemy list** on the right: the enemies near Kite by distance, their HP, and a marker on the target.
- **Conditions** as short coloured tags (PSN, PAR, SLP…) with the seconds left under the timed ones.
- **An action bar** at the bottom: Personal, Chat, Map and Options, each pressing the button the player gave that action.
- **Settings:** which frames and portraits show, their size and widths, how numbers read (`63 / 80`, `79%`, `63 / 80 (79%)` or `63`), and whether the enemy list shows only in battle and includes defeated enemies.

It hides the game's party panels, condition icons and target panel (a setting). Its files: `draw.lua` (bars, shadowed text, condition tags, colours), `frames.lua` (the windows), `settings.lua` (defaults and the settings window).

## Obsidian

A whole HUD in the spirit of WoW's interface replacements, and a tour of nearly every call in the API:

- unit frames, nameplates, speech bubbles and floating combat text;
- a minimap from the game's own picture;
- an action bar with drag and drop, an auto-attack button and hotkeys, and a data bar;
- bags, a character window in place of the Personal menu, a merchant's window;
- replacements for the game's menus: the Chaos Gate, Options, storage, saving, trades, loot rolls and every other list menu it can take over, and for the game's message window;
- a damage meter, toasts and a chat window;
- a full settings window.

Its own `tools/make_icons.py` (pure Python) draws its icon atlas and interface textures, and it brings its own fonts. Its README maps each part to the calls it uses.

## Aero

Aero uses the game's icons and portraits. Open Live Personal with **P** or **L2 + Start** to keep playing while you browse. Use either trigger, hold both in order, or double-tap the first trigger for more slots. **Personal → Options** sets the double-tap window and the visibility and shape of each of the four keyboard bars.

## Aether

A whole interface with movable windows, themes and a setup guide: unit frames, a hotbar you build by drag and drop, a minimap, a chat window, a combat log and damage meter, and replacements for the game's menus and message window.

## A first mod of your own

The ten-line HUD on [[UI_mods#a-first-mod|UI mods: A first mod]] is the place to start.
