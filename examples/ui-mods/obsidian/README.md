# Obsidian

A complete HUD for the game in one UI mod, in the spirit of World of Warcraft's big interface
replacements: flat dark panels with thin black borders, one accent colour, class colours, its own
icons and fonts. It is also the showpiece of the UI mod API: almost every call in
[docs/ui-mods-api.md](../../docs/ui-mods-api.md) is used somewhere in it, and each file's header says
which.

To try it, copy this folder into the game's `mods/` folder and turn it on in the Mods window (then
restart), or point `IMOQ_UI_MOD` at it. Its settings are under **Settings** in the Mods window, and
its menu is in the overlay's menu bar (`` ` ``, UI mods, obsidian).

## What it does

| Part | What it shows and does | API |
|---|---|---|
| Kite's frame | Face (his 3D model's head in his own colours while the game draws it, the game's face picture otherwise; "Portraits from the 3D models" turns it off), name, HP (dark style: the class's colour where health is lost), SP, level and class, conditions and stat raises and lowerings (a badge per stat: green a raise, red a lowering) with a sweep of the time left, infection and EXP bars. The effects the game draws on characters for them (Ap Vorma's shields ...) are off while the frames show them; "Buff and condition effects on characters" brings them back. Online: click to target, hover for mouse-over casting; drop an item on it to use it. | `game.player`, `portrait` + `:game_image`, `conditions`/`conditions_total`, `stat_changes`, `hud.hide("condition_effects")`, `infection`, `exp_next`, `input.target`, `input.hover_target`, drop targets, `menu.act("use_item")` |
| Target frame | As Kite's, plus Protect Break's count, what it's casting (a cast bar), and a pulsing glow behind it when Data Drain is ready. | `game.target`, `protect_break`, `acting`, `drainable`, the `background` draw list |
| Party, enemies | The other members' frames; the enemies near Kite by distance, the target outlined, drainable ones marked. | `game.party`, `game.enemies`, `distance`, `key` |
| Minimap | The game's map picture, square, zoomed round Kite (+/- buttons or the mouse wheel), with the game's marks (portals, objects, ways up and down, places), the party and enemies as dots, Kite's arrow (the game's own hidden), tooltips. | `hud.hide("minimap"/"map_arrow")`, `:map_image` with texture coordinates, `game.map`, `game.map_to_picture`, `ui.mouse_wheel` |
| Action bar | Online: ten slots of its own, kept with the character's save, keys 1-0 (rebound in the Mods window), icons per skill kind and item category, counts, SP costs; click or key to use, drag to swap, right click to clear, skills and items dragged in from the spellbook and bags (the bar shows, greyed, wherever the Character or Bags window is open, towns too; tools too: the Fortune Wire, the Sprite Ocarina, the Fairy's Orb, greyed where the item menu greys them). Elsewhere: Kite's skills, cast through the Personal menu. | `savedata`, `on("save_loaded")`, `game.actions`, `input.use_skill`, `input.use_item`, `input.bind`, `on("hotkey")`, drag and drop, `game.skill_info`, `menu.act("use_skill")`, `input.press("personal")` |
| Data bar | Along the bottom: the place, gold, infection, the party, items, battle, frame rate, the computer's clock (session time in its tooltip), each with a tooltip; a micro menu (Character, Bags, Log, the game's Menu/Map/Options, Layout, Restart, Quit), its tooltips naming the key, mouse button or pad button as the player plays. | `game.place`, `ui.clock`, `input.press` with game actions, `input.button`, `input.bindings`, `input.last_device`, `ui.set_layout_mode`, `game.restart`, `game.quit` |
| Bags | Items as a grid or a table, sorted and searched; tooltips from the game's text; click to use (the Personal menu, or no menu when it could open) or sell (a shop's Sell page); drop on Discard to throw one away. The key items with what the game says of them, used on its Key Items page. | `game.items`, `game.key_items`, `game.item_info`, `game.personal_ready`, `input_text` (hint), a window menu bar, tables, `menu.act("use_item"/"sell"/"discard"/"use_key_item")` |
| Character | Stands in for the game's Personal menu: status (stats tables), equipment (Kite changes his, from what he carries), the spellbook by kind with a target picker, the party (Invite from the Member Address list, Remove, Disband, in towns), the Area Info page (keywords, Battle Level, Element, which keyword decides what), Gate Out and Log Out where the game's menu has them, asked first. Equipping and casting work with no menu open when the game could open its menu. "Game's menu" gives the game's menu back. | `menu.replace`/`release`/`close`, `menu.current`, `menu.act("equip"/"use_skill"/"party_add"/"party_remove"/"party_disband"/"gate_out"/"log_out")`, `menu.can`, `game.area_info`, `game.members`, `game.personal_ready`, `combo`, `collapsing_header`, `begin_child` |
| Merchant | Beside a shop: its wares with icons and prices, a count, Buy. | `game.shop`, `menu.act("buy")`, `slider_int` |
| Chaos Gate | Replaces the gate's menu: Random, New Keyword, Word List, Warp History and Other Servers as tabs, each warping with the gate's own warp (the transfer, the history, the party following online); the game's hack questions for a protected area are given back to the game. Random and New Keyword show the gate's STATUS for the words (which word decides each part of the area), and so do the lines' tooltips. With the replacement off, a panel beside the game's menu with the same lines to click. | `game.gate`, `game.gate_status`, `menu.replace("gate")`, `menu.act("gate"/"gate_town")`, `menu.close` |
| Storage | At the storage keeper: Kite's items and what's kept side by side, a click moves one across (as many as the count says), tooltips from the game's text. | `game.storage`, `menu.act("deposit"/"withdraw")` |
| Save | At a save point: the memory card choice (each slot, a card in it or not, its free space), then the card's files as a table (name, level, play time, a cleared volume's colour); a click asks first (overwriting says so), then saves, the game's own steps done for the player. | `game.save_cards`, `game.saves`, `menu.act("save_card"/"save")`, `on("menu_act")` |
| Bag full | A full bag at a treasure box: the find and Kite's items; a click asks, then throws one away for the find, or leave it. | `game.box`, `menu.act("box_take"/"box_leave")` |
| Trade, Present | A trade: their offers and Kite's items with each one's worth to them; click items in (right-click out), a bar of the worth given against the offer's (a fixed trade lists what it wants), Trade asks first. A present: Kite's items and a count. | `game.trade`, `menu.act("trade"/"present")`, `ui.is_item_clicked` |
| Party orders | While the game's chat menu is open: its tabs as buttons, its orders as the game shows them (greyed ones dimmed, the strategy in force marked); a click gives the order. | `menu.options` (`page`, `pages`, `tabs`, `current`), `menu.page`, `menu.choose` |
| Tutorial | While a tutorial menu is open: what Orca wants done now (press a button, choose a row) and a button that does it; her words in the dialog box. With "The tutorial's menus (replaced)" on, it stands in for the game's menu: the list's rows with Orca's marked and clickable (the skills lesson's whole list, under its skill types), OK or Action pressed on the pad or keyboard still does a step that waits for it, and OK does a step that waits for a row. | `game.tutorial`, `menu.act("tutorial")`, `menu.replace`/`release`, `menu.options` (page, type), `menu.choose`, `input.button` |
| Grunty | At the breeder's feeding list: the Grunty's level and traits as bars (what the picked food would add), the foods with their effects; pick, how many, ask, feed. | `game.grunty`, `menu.act("grunty_feed")` |
| Registration | On a new game, in place of the game's registration screen: its messages with an OK, a text box for each name with Default, Back and Enter, and Proceed? with Yes and No. | `game.name_entry`, `menu.act("name_next"/"name_enter"/"name_default"/"name_back"/"name_confirm")`, `hud.hide("name_entry")` |
| Options | Stands in for the game's Options menu: every setting of its screens, changed at once (choices and on/off as clicks, ranges with - and +). The data bar's Options opens it with no game menu. Reset stays the game's. | `game.options`, `menu.replace("options")`, `menu.act("option")` (with no menu open too), `menu.can("option")` |
| Speech bubbles | In place of the game's, where it puts them: the speaker's name (a party member's in their class colour), the line, a tail, fading as it runs out; each line also kept in the combat log's Said tab. | `game.bubbles`, `on("bubble")`, `hud.hide("speech_bubbles")` |
| Combat | Floating numbers over whoever took them (crits pop with CRITICAL over them; an Elemental Hit pops in its element's colour, named), nameplates over enemies, a damage meter (done, healing, taken; per fight or overall), a combat log in a monospaced font. | `on("damage")` (`elemental`, `element`), `on("battle")`, `hud.hide("damage_numbers"/"elemental_hit"/"critical_hit")`, `ui.world_to_screen`, the `foreground` list, `push_font` at any size |
| Dialog | Stands in for the game's message window: the speaker's name and face (party members), the text as it types, a blinking marker when it waits, a question's choices as buttons; a click on it goes on. Kite's thoughts over black (narration) as centred lines with a page marker, no box. In event scenes too (a setting). | `game.dialog` (`text`, `full`, `speaker`, `speaker_key`, `waiting`, `choices`), `dialog.next`, `dialog.choose`, `hud.hide("message_window")` |
| Messages | Toasts (bought, can't use, battle over, chat, what Kite picks up, autosaves), the place's name in large letters on arriving, a Level Up banner. | `on("area")`, `on("menu_act")`, `on("chat")`, `on("pickup")`, `on("autosave")`, `hud.hide("pickup_toast"/"level_up")` |
| Chat (online) | In place of the overlay's chat: fading lines, a box that takes the keyboard when T opens it, and a "click to chat" box while it's closed. A click on a line: Copy, Open link (the overlay asks first for a site), Tell; `/tell name text` sends a private line, and tells show in their own colour. In a party, an All/Party picker (and `/p`, `/s`), party lines in green. Each line shows the time it came in. | `chat.replace/log/say/tell/channels/open/close/just_opened`, a line's `time`, `ui.set_clipboard`, `ui.open_url`, `input_text` (enter, focus) |
| Settings | Size, font, accent colour, health bar style, numbers, every part on or off, map and combat options, putting windows back, what the game shows (HUD parts, keys with the keyboard and mouse bindings on them and what the player plays with, the open menu's choices to choose from or go back, the game's state). | `on("settings")`, `checkbox`, `slider`, `drag`, `combo`, `color_edit`, `radio_button`, `tree_node`, `ui.fonts`, `ui.clear_layout`, `hud.parts`/`hidden`, `input.actions`/`allowed`, `menu.list`/`options`/`choose`/`back`, `game.dialog`/`paused`/`seq`, `ui.display_size`, `ui.push_item_width`, `ui.rgba`, `ui.set_window_font_scale`, `ui.image_size`, `ui.game_image_size` |
| Hotkeys | P, B and U open the character window, the bags and the combat log (when nothing else has those keys); change them in Obsidian's settings (Change: press the new key; Clear; Default) or the Mods window. | `input.bind`, `input.hotkey`, `on("hotkey")`, `input.capture_key`, `input.set_hotkey` |

Everything steps aside outside The World and during event scenes (`game.mode`, `game.cutscene`),
as the game's own HUD does.

Every window can be moved, and scaled with the mouse wheel, in layout mode (Ctrl+F6, or Layout on
the data bar): the sizes follow `ui.layout_scale`.

## Files

| File | |
|---|---|
| `ui/00_atlas.lua` | Generated: where each icon is in `ui/icons/atlas.png`. |
| `ui/01_core.lua` | The theme (ImGui's colours and spacing pushed around each window), drawing helpers (panels, bars, icons, text with a shadow, buttons from the textures, cooldown sweeps), tooltips, the shared tables. Everything in the global `O`. |
| `ui/10_units.lua` ... `ui/90_config.lua` | One part each, as above. Files run in name order, so `01_core.lua` comes before the parts that use it. |
| `ui/icons/` | The atlas and the interface textures (slot, gloss, bar sheen, buttons, panel, glow, map frame, logo). |
| `ui/fonts/` | Roboto Medium and Cousine (see below). |
| `tools/make_icons.py` | Draws every PNG in `ui/icons` and writes `ui/00_atlas.lua`, in pure Python. Change a colour or a shape there and run it again. |

The icons are packed into one atlas because each image a mod draws takes one of the overlay's 128
texture slots (shared by all mods); the interface textures are separate because they're stretched.

## Licences

Obsidian's code, icons and textures are part of this project. The fonts come with Dear ImGui
(`third_party/imgui/misc/fonts`): **Roboto Medium** is under the Apache License 2.0 (Christian
Robertson / Google), **Cousine Regular** under the SIL Open Font License 1.1 (Steve Matteson).
