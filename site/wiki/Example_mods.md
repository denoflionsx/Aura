# Example mods

Three UI mods come with Aura's source as examples, from small to complete. Each is made only with the [[Lua_API]], and each is a good place to see how the calls fit together.

> **Note** Find these examples in [the source repository](https://github.com/denoflionsx/Aura/tree/main/examples/ui-mods). To try one, copy its folder into the `mods` folder and turn it on in the Mods window, or point `IMOQ_UI_MOD` at it.

## unit-frames

A small HUD in the spirit of FFXIV's DelvUI.

- **Kite's frame and the target's frame**, side by side under the middle of the picture: name, level, class (Kite) or distance (target), a wide HP bar coloured by what's left, SP, and conditions.
- **The party list** on the left: each member's class colour, name, level, HP and SP, and conditions.
- **The enemy list** on the right: the enemies near Kite by distance, their HP, and a marker on the target.
- **Conditions** as short coloured tags (PSN, PAR, SLP…) with the seconds left under the timed ones.
- **An action bar** at the bottom: Personal, Chat, Map and Options, each pressing the button the player gave that action.
- **Settings:** which frames show, their size and widths, how numbers read (`63 / 80`, `79%`), the enemy list only in battle.

It hides the game's party panels, condition icons and target panel (a setting). Its files: `draw.lua` (bars, shadowed text, condition tags, colours), `frames.lua` (the windows), `settings.lua` (defaults and the settings window).

## Obsidian

A whole HUD in the spirit of WoW's interface replacements, and a tour of nearly every call in the API:

- unit frames, nameplates and floating combat text;
- a minimap from the game's own picture;
- a data bar;
- bags, a character window in place of the Personal menu, a merchant's window;
- a Chaos Gate panel;
- a damage meter and notices;
- a full settings window.

Its icons and interface textures are drawn by its own `tools/make_icons.py` (pure Python) into one atlas, and it brings its own fonts. Its README maps each part to the calls it uses.

## Aero

Another whole interface, in the game's own look with its own icons, for keyboard and mouse or a controller.

## A first mod of your own

The ten-line HUD on [[UI_mods#a-first-mod|UI mods: A first mod]] is the place to start.
