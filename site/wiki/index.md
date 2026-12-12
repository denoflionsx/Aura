# Aura modding wiki

Welcome to the modding wiki for **Aura**, the native PC port of the four games. A mod can change almost anything the game reads from its data: text and tables, textures, models, voices, music, cutscenes. A UI mod can also draw a whole new interface over the game, written in Lua.

Mods never touch your game data. They sit in a folder of their own beside the game, and the game lays them over its data each time it starts. Take a mod out of the folder, and the game is back the way it was.

> **New here?** Start with [[Getting_started]], then [[Mod_folders]] for how a mod is laid out. To change the game's data without writing files by hand, use [[Aura_Studio]].

## What you can mod

| Area | What it covers | Where to read |
|---|---|---|
| **Text and tables** | Items, equipment, skills, enemies, shops, treasure, dialogue, mail, the board, menus | [[Aura_Studio]], [[Mod_folders#text-and-tables|Text and tables]] |
| **Textures** | Recoloured or redrawn textures in the game's files, and HD texture packs drawn at up to 8× | [[Texture_packs]], [[Aura_Studio#pictures|Studio: Pictures]] |
| **Models** | Characters, weapons, enemies and towns, edited in Blender; character swaps; imported characters | [[Models]] |
| **Sound** | Voice lines, sound effects, music (samples and sequences), cutscene audio | [[Aura_Studio#sound|Studio: Sound]], [[Mod_folders]] |
| **Fonts and movies** | The English font sheets and spacing; the opening movies replaced by modern video files | [[Mod_folders#fonts|Fonts]], [[Mod_folders#movies|Movies]] |
| **Interface** | UI mods: Lua scripts drawing unit frames, minimaps, menus or a whole HUD with Dear ImGui | [[UI_mods]], [[Lua_API]] |

## The Lua API

UI mods are Lua 5.5 scripts, sandboxed, that run beside the game and read a copy of its state each frame. They can hide parts of the game's own HUD and draw their own in their place. They act on the game only when the player clicks one of their widgets or presses one of their hotkeys.

- [[Lua_API]]: the globals, the events, and how calls are checked
- [[Lua_ui]]: windows, text, widgets, tables, layout, style, menus, drag and drop
- [[Lua_drawing]]: free shapes, the mod's own images and fonts, the game's own pictures, the minimap
- [[Lua_game]]: the party, the target, enemies, the place, items, the map, the shop, the Chaos Gate…
- [[Lua_menu]]: the game's menus, the message window, and acting through them
- [[Lua_hud]]: hiding and showing the game's own HUD parts
- [[Lua_settings]]: saved options, data kept with the save, the player's window layout
- [[Lua_input]]: pad presses, targeting, and hotkeys

## Ground rules

- **Your own discs.** Aura and its mods distribute no game data. A mod holds only what it changes. Don't put the game's original files in a mod you share.
- **Mods are the player's choice.** Every mod can be turned off in the Mods window, and the game starts without mods with `--no-mods`.

## Pages

[[Getting_started]] · [[Mod_folders]] · [[Aura_Studio]] · [[Texture_packs]] · [[Models]] · [[Browser_player_mods]] · [[UI_mods]] · [[Example_mods]] · [[Tools_reference]] · [[Glossary]]
