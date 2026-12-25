# Mods in the browser player

The [browser player](../play/) reads the same `mods` folder as the Windows and Linux versions: its folders, zips and texture packs. Nothing is uploaded. Files are read from your disk as the game needs them.

## Choosing the folder

On the player's start screen, under **Mods folder**, click **Choose folder** and pick the native game's `mods` folder.

- In Chrome and Edge the page remembers the folder, and asks to read it again at each visit.
- In other browsers, choose it at each visit.

Turn mods on and off in **Aura Settings**, **Data**, **Mods**. Your choices are kept in the browser with your saves, and apply at the next start (**Restart now**).

## What works

| | Browser player |
|---|---|
| Folder and zip mods (text, models, sound, cutscenes) | Yes |
| UI mods (Lua) | Yes, drawn by WebGPU. `` ` `` opens their window: load again, move windows, settings, hotkeys. |
| The minimap picture and model portraits for UI mods | Yes |
| Blender edits and imported characters | Yes. Packed model files are kept in the browser, so the next start doesn't pack them again. |
| Texture packs | Yes |

## Your folder is never written

The game writes some files beside a mod's files: a glTF import's converted pictures, the unpacked copy of a zipped mod. In the browser those go to memory for that session, and to the browser's own storage, never into your folder.

## See also

- [[Getting_started]]
- [[UI_mods]]
