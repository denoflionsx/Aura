# Glossary

Words that come up across the wiki.

| Word | Meaning |
|---|---|
| **base.zip** | The game's data, kept beside the game and built from your own disc images the first time it starts. Mods are read over it; it's never changed. |
| **Body** | One of the player models a character can have: the cast's 18, and new ones from mods ([[New_bodies]]). |
| **CCS** | The games' model file format (`.CCS`): meshes, skeletons, textures, palettes and animations together. |
| **Category** | A folder of the main archive, such as `spc` (characters in the field), `pc`, `equip` (weapons and armour), `effect`, `menu`. |
| **Content fingerprint** | A hash of the shared game data and mods, compared when joining an online session ([[Mods_online]]). |
| **DATA.BIN** | The games' main archive of data files, by category and name. In a mod: `DATA/DATA.BIN/<category>/<file>/`. |
| **Key (texture)** | A texture's name in a texture pack: a hash of its palette indices, size and depth ([[Texture_packs]]). |
| **Key (character)** | In the Lua API, a character's unique `key` while it exists: what `input.target` takes ([[Lua_game]]). |
| **Load order** | The order mods are read in; later mods win ([[Getting_started#load-order|Load order]]). |
| **Look** | Your character's body and voice as other players see them online ([[Mods_online#shared-looks|Shared looks]]). |
| **Motion kit** | A folder of animation clips played over a body's stands, walk and run ([[New_bodies#motion-kits|Motion kits]]). |
| **Overlay** | The window layer over the game: the tools menu (`` ` ``), the Mods window, and UI mods' windows. |
| **Palette** | The colours an indexed texture is drawn with. Recolours change the palette, not the pixels. |
| **STREAM** | The cutscene archives. In a mod: `STREAM/<file>/<member>/`. |
| **Swap** | A character's file put in another's place, its names renamed to match ([[Models#character-swaps|Character swaps]]). |
| **Text unit** | A block of the game's text or a table, as JSON (`TEXT/<unit>.json`). |
| **UI mod** | A mod with Lua scripts in `ui/` that draw an interface over the game ([[UI_mods]]). |
| **Unpacked tree** | The game's data written out as folders and JSON (`imoq --unpack`). A mod folder has its layout. |
