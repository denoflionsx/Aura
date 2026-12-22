# Aura modding wiki

Aura is a source port of the four .hack games. Use mods to edit game data or build a new interface in Lua.

Start with [[Getting_started]] to install a mod. To make one, use [[Aura_Studio]] or create a [[Mod_folders|mod folder]]. Your original files stay intact.

## What you can mod

| Area | What it covers | Where to read |
|---|---|---|
| **Text and tables** | Items, equipment, skills, enemies, shops, treasure, dialogue, mail, the board, menus | [[Aura_Studio]], [[Mod_folders#text-and-tables|Text and tables]] |
| **Translations** | A selectable language with optional artwork | [[Mod_folders#translations|Translations]] |
| **Textures** | Recoloured or redrawn textures in the game's files, and HD texture packs drawn at up to 8× | [[Texture_packs]], [[Aura_Studio#pictures|Studio: Pictures]] |
| **Models** | Characters, weapons, enemies and towns, edited in Blender; character swaps; imported characters | [[Models]] |
| **New bodies** | Extra player bodies, chosen in character creation, with moves borrowed from the cast or from a motion kit | [[New_bodies]] |
| **New weapons** | Extra weapons with their own stats, skills, models and prices, sold in the towns' shops | [[New_weapons]] |
| **Sound** | Voice lines, sound effects, music (samples and sequences), cutscene audio | [[Aura_Studio#sound|Studio: Sound]], [[Mod_folders]] |
| **Fonts and movies** | The English font sheets and spacing; the opening movies replaced by modern video files | [[Mod_folders#fonts|Fonts]], [[Mod_folders#movies|Movies]] |
| **Interface** | UI mods: Lua scripts drawing unit frames, hotbars, minimaps, menus or a whole HUD with Dear ImGui | [[UI_mods]], [[Lua_API]] |

## The Lua API

UI mods run in a Lua 5.5 sandbox. Each frame, they read a snapshot of the game. Players can trigger actions with widgets and hotkeys.

- [[Lua_API]]: the globals, the events, and how calls are checked
- [[Lua_ui]]: windows, text, widgets, tables, layout, style, menus, drag and drop
- [[Lua_drawing]]: free shapes, the mod's own images and fonts, the game's own pictures, the minimap
- [[Lua_game]]: the party, the target, enemies, the place, items, the map, the shop, the Chaos Gate…
- [[Lua_menu]]: the game's menus, the message window, and acting through them
- [[Lua_hud]]: hiding and showing the game's own HUD parts
- [[Lua_settings]]: saved options, data kept with the save, the player's window layout
- [[Lua_input]]: pad presses, targeting, skills and items, hotkeys
- [[Lua_chat]]: the chat in online play

## Ground rules

- Share only your changes. Leave original game files out of the mod.
- Disable mods in the Mods window or launch with `--no-mods`.
- Use the same gameplay and story mods as the server. Visual and UI mods can differ. See [[Mods_online]].

## Pages

[[Getting_started]] · [[Mod_folders]] · [[Aura_Studio]] · [[Texture_packs]] · [[Models]] · [[New_bodies]] · [[New_weapons]] · [[Mods_online]] · [[Browser_player_mods]] · [[UI_mods]] · [[Example_mods]] · [[Tools_reference]] · [[Glossary]]
