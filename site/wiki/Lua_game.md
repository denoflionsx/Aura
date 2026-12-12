# Lua API: game

`game` is the game's state as a mod sees it: the party, the target, the enemies, the place, Kite's items, the open shop, the Chaos Gate, the minimap and much more. It's a fresh read-only copy every frame. Acting on what it shows goes through [[Lua_menu]] and [[Lua_input]].

`game` is a fresh table every frame: the snapshot the game took at its last frame. A mod can
change its copy; that changes nothing in the game or for other mods. The game only takes
snapshots while some UI mod draws.

| Field | |
|---|---|
| `game.valid` | A scene is running. Without one, only `screen`, and the empty `party`, `enemies` and `items` lists, are there. |
| `game.screen` | `x, y, w, h`: the game's picture in window pixels, and `scale`, the overlay's UI scale. Always there. |
| `game.frames` | The game's frame count (buffer swaps). |
| `game.seq` | Counts snapshots. |
| `game.paused` | |
| `game.mode` | What the game is doing, from its status: `"world"` (playing in The World), `"desktop"`, `"title"`, `"demo"` (the opening and logos), `"entering"` (the setup of a new game or a log-in, before The World runs), `"game_over"`, `"boot"` (starting, or between two of those). Always there. A HUD shows in `"world"`. |
| `game.cutscene` | An event scene plays: the game has turned its own HUD off for it (the story's scenes, a field's or dungeon's arrival scene, the tutorial's scripted scenes with the camera moving on its own, the cathedral's scenes over black), between its lines too; a movie (a volume's opening); the Springs of Myst's scene once a piece is thrown in. A menu opened in one (the tutorial's) isn't: it's the player's to play. Talking to someone, a menu or a notice isn't one. |
| `game.hud_hidden` | The game has its own party panels off (or fading out) now, for whatever reason: an event scene, a menu, a notice. |
| `game.dialog` | The game's message window while it's up, or nil: `{ kind, x, y, w, h }`, its rectangle in window pixels (as `game.screen`). `kind`: `"message"` (what someone says; a menu's help line too, which uses the same window), `"notice"` ("Data loaded.", a trap removed), `"choice"` (a yes/no question in it), `"narration"` (words with no window: Kite's thoughts as white lines over black; `x`, `y`, `w`, `h` where their text is drawn, nil when nothing is, as when a mod hides it with `hud.hide("message_window")`, which hides these lines and their cursor too; `dialog.next()` goes on from them). Menus are `menu.current()`. What it says: `text` (its lines as typed so far), `full` (the whole lines of this page), `speaker` (the name in its name box, or nil), `speaker_key` (that character's `key` when they're in the party), `waiting` (the page is done: OK goes on), and for a question `choices` (`{ "Yes", "No" }`, its own words) and `selected` (the cursor, from 1). Event scenes' messages count too (subtitles). The pad's button marks in the game's text come as △ ○ □ × (a font without them shows boxes: Obsidian writes them as words). The game doesn't know how many pages a message has, so there's no page count. |
| `game.battle.active` | In battle. |
| `game.place` | `kind` (`"town"`, `"field"`, `"dungeon"`, `"none"`), `area`, `server`, `town`, `field`, `dungeon`, `floor`, `block`, `level`. |
| `game.player` | Kite: the same table as `game.party[1]`, with `infection` (his infection from Data Drain, 0 to `infection_max`, 100) and `infection_level`: `"safe"`, `"warning"` from 60, `"danger"` from 80, where the game's drain panel warns. |
| `game.party` | The party members present, Kite first (up to 3). |
| `game.target` | The character Kite targets (as the game's command target has it), or nil. |
| `game.enemies` | The enemies the game has near Kite. |
| `game.npcs` | The people here Kite can talk to, nearest first (24 at most; the party left out): `{ key, name, kind, type, pos, distance, height, targeted, x, y, on_screen }`. `kind`: what Action on them opens, `"cast"` (one of the cast, not in the party), `"player"` (a player character), `"npc"`, `"merchant"`, `"elf_shop"`, `"save_keeper"`, `"breeder"` or `"spring"` (the Springs of Myst's Monsieur). `x`, `y`: over their head in the window's pixels (as the game raises speech bubbles, 0.9 of `height` above `pos`), `on_screen` when that point is in front of the camera and on the picture. With `hud.hide("npc_names")` a mod draws their names itself. |
| `game.key_items` | Kite's key items, as the Key Items page lists them (its pages in order): each `{ id, category (15), name, description = { lines }, count, page, usable }`. `usable` is the page's own greying (Grunty's food only for Grunty, the flute in a field). |
| `game.options` | Each setting the Options menu's screens show, in their order: `{ id, group, label, kind, value, choices, min, max }`. `kind` is `"choice"` (`value` an index into `choices`), `"toggle"` (`true`/`false`) or `"range"` (a whole number from `min` to `max`); `group` is the screen (`"Controller"`, `"Vibration"`, `"Screen"`, `"Sound"`, `"Voice"`, `"Text Window"`). Ids: `controller`, `vibration`, `screen_x`, `screen_y`, `main_volume`, `bgm_volume`, `se_volume`, `output`, `voice`, `text_window`. The Options menu's Reset (back to the title) stays the game's own screen. |
| `game.members` | The Member Address list (who the Party menu's Add lists): each `{ id, name, job, job_name, level, in_party, available }`, Kite left out. `available`: they'd come if called now. |
| `game.storage` | While the storage keeper's menu is open (any of its pages), what's kept: `{ items = { { name, category, id, count }, ... }, capacity }` (40 slots, 99 of each). nil otherwise. |
| `game.save_cards` | While the save screen asks which memory card: `{ { slot, label, present, free_kb, selected }, ... }` for slots 1 and 2 (`present`: a card in it; `free_kb` its free space; `selected` the screen's cursor). nil otherwise. In this port only slot 1 has a card. |
| `game.saves` | While the save screen lists the card's files (after its card is chosen), the twelve files: `{ { slot, used, label, level, playtime, volume, parody }, ... }` (`label` the name the screen shows; `playtime` in seconds; `volume` the volumes cleared, `parody` the game's parody mode: its colours). An empty file has only `slot` and `used = false`. nil otherwise. |
| `game.box` | A full bag at a treasure box (or a drained item), while the game asks what to throw away for it: `{ item = { name, category, id } }`, the find. nil otherwise. |
| `game.bubbles` | The speech bubbles over characters' heads up now (the party's chatter, NPCs' remarks, Grunty), oldest first: `{ { key, name, text, time, x, y, w, h }, ... }`: the speaker's key and name, the line, the seconds left, and where the game draws it in window pixels (when it's on the screen). Empty when there are none. |
| `game.trade` | A trade (with a party member, or an NPC that trades), while its lists wait for a choice: `{ stage, partner = { name, key }, fixed, offers, items }`. `stage`: `"choose"` (what Kite wants) or `"offer"` (what he gives for it). `offers`: what the partner offers, `{ name, category, id, count, worth }`; a fixed trade's (`fixed`, some NPCs) have `wants` instead of `worth`, the items it takes (`{ category, id, count }`). `items`: Kite's items as `game.items` with each one's `worth` to this partner. A trade goes when what's given is worth at least the offer's `worth` (an item the same as the offer counts nothing). nil otherwise. |
| `game.tutorial` | While one of the tutorial's menus is open (Orca walking Kite through the Personal, Party, gate, skill, target and chat menus, and a treasure; `menu.current()` id `"tutorial"`), what its step waits for: `{ step, button, row, page, label }`. `step`: `"press"` (a button: `button` `"personal"`, `"chat"`, `"action"` or `"ok"`), `"choose"` (row `row`, on page `page` when it has pages, then OK; `label` its text when `menu.options` has it), `"wait"` (it's talking, or between steps: its words are `game.dialog`). With the menu replaced, an `"action"` or `"ok"` press still reaches the game, and OK does a `"choose"` step (`menu.replace`). The tutorial's lists are also `menu.options` (the rows it doesn't want greyed); the skills lesson's and the chat lesson's lists give all their pages as one list (as `menu.options` does for the Personal menu's Skills), and `row` and `label` point into it (`page` is the page the row is on). |
| `game.grunty` | The Grunty being fed, while the breeder's feeding list waits for a choice: `{ name, key, level, eaten, traits, foods }`. `traits`: `{ size, smell, crooked, cruel, iq, pure }`, what its food has made of it so far; `eaten` how many foods. `foods`: the foods Kite has (key items), `{ id, category, name, count, effects }`, `effects` what one does to each trait. nil otherwise. The breeder's own first page (feeding, the lessons) is `menu.options`. |
| `game.name_entry` | The new game's registration screen while it's up (its messages, the user and character name with its letter grid, the Proceed? question), else nil: `{ stage, message, waiting, field, user, character, max, selected }`. `stage`: `"info"` (a message: OK goes on), `"entry"` (typing a name), `"confirm"` (the names and Proceed? with YES / NO), `"between"` (going from one to the next). `message`: its lines as shown; `waiting`: the message is done; `field`: `"user"` or `"character"`, the one being typed; `user`, `character`: the names so far; `max`: `{ user, character }`, the longest each may be; `selected` (at the question) 1 YES, 2 NO. |
| `game.area_info` | The Area Info page's details for the field or dungeon Kite is in, nil in a town: `{ words = { three texts }, battle_level, element, rows }`, `rows` as `game.gate_status`'s (which keyword decides each part of the area). |
| `game.personal_ready` | The game's Personal menu could open now (no menu or scene up, Kite free to act, out of battle): the Personal actions of `menu.act` run without it. |
| `game.items` | Kite's items: each `{ name, category, id, count, usable }` (`usable`: the item menu would let him use it now, as it greys them: the Fortune Wire with a treasure in reach and on screen, the Sprite Ocarina in a dungeon out of battle). |
| `game.shop` | While a shop is open: `{ kind ("items", "equipment", "magic"), items = { game.item_info tables } }` (the price is what it asks; it pays `sell_price`). Shops don't run out. The game names no shop. |
| `game.map` | The minimap the game draws now (nil without one: a battle, a scene without a map): `{ kind ("town", "field", "dungeon"), kite = { u, v, facing }, icons, explored }`, in the minimap picture's coordinates (`u`, `v`: 0–1 across `ui.map_image`'s picture; outside 0–1 when off it). `facing` is the arrow's rotation (radians, as the game turns it). `icons`: what the game marks on it, each `{ kind, u, v }`: `"portal"` (with `used`: its symbol fading, opened), `"object"` (a dungeon's marked object, with `name`, the game's), `"up"` and `"down"` (a floor's ways up and down), `"place"` (a town's marked place, the point of its bubble, by `index`), `"dungeon"` (a field's dungeon entrance); those the game keeps a world position for have `pos = { x, y }`. Only what the game's map shows: unexplored rooms' objects aren't there. `explored` (dungeons): the centres of the rooms the map shows, `{ { x, y }, ... }` in world units. |
| `game.map_to_picture(x, y)` → `u, v` | Where a point of the world (`character.pos`'s x and y) is on the minimap's picture, as the game places things on its map (the map moves with Kite). nil without a map. |
| `game.gate` | While the Chaos Gate is open: `{ server (0-4), server_name ("Delta" ... "Omega"), words = { {column 1's}, {2's}, {3's} } (the words Kite knows), recent = { {w1, w2, w3}, ... } (the warp history, newest first), events = { {w1, w2, w3}, ... } (the story's keywords), towns = { { server, name }, ... } (Other Servers: the root towns Kite may warp to now; empty while the story keeps him on this server) }`. |
| `game.gate_status(word1, word2, word3)` → `{ rows }` or `nil, reason` | The gate's STATUS window for three words (texts as `game.gate` lists them, as `menu.act("gate")` takes them): `rows` is the game's nine, `{ label, ranks = { r1, r2, r3 } }` (`"Field Type"`, `"Dungeon"`, `"Weather"`, `"Ground Level"`, `"Structures"`, `"Area Level"`, `"Monsters"`, `"Items"`, `"Magic Portals"`). Each word that affects a row has a rank, 1 for the one that decides it (the highest priority among those that affect it), as the game colours its marks; `false` for a word that doesn't. `gems = { g1, g2, g3 }` the same as the game's gem colours: `"red"` (rank 1, it decides), `"green"`, `"blue"`, or `false`. The game shows marks, not values, and so does this. Also what the gate's Warp/Cancel screen shows for the words: `battle_level` (its Battle Level), `element` (`"Earth"`, `"Water"`, `"Fire"`, `"Wood"`, `"Thunder"`, `"Darkness"`), `protected` (the warp stops at the gate's hack questions first) and `story` (a story area). The game works those out by generating the area, so the first call for three words asks it and returns `pending = true` without them; a later call has them (a frame or so; kept for each three words while the gate stays open). Asking from the gate's first page only (a replaced gate stays there). While the gate is open (`"menu not open"`, `"unknown words"`). |
| `game.restart()`, `game.quit()` → `bool` | Ask the player (the game's own question, Restart or Cancel, Quit or Cancel) to restart the game from its start, as a console reset (it starts again with the same command line), or to quit it, as closing the window does. Only on the player's click; false otherwise. The overlay's Game menu has the same two. |
| `game.skill_info(id)` | What the game says of a skill: `{ id, name, description = { lines }, sp_cost, kind, target ("party" or "enemy"), level }`, or nil. |
| `game.item_info(category, id)` | What the game says of an item: `{ category, id, name, description = { lines }, price, sell_price, skill }`; equipment also `equip_slot`, `level` (the class level the equipment menu needs), `job` and `job_name` (weapons), `skills` (the ids of the skills it gives: `game.skill_info` names them), `stats` and `effects` (its bonuses, those not 0). nil when there's no such item. |

**A character** (in `party`, `player`, `target`, `enemies`):

| Field | |
|---|---|
| `name`, `id`, `type`, `level` | `id` is the cast member for the party, the enemy's kind for enemies: two Goblins share it. |
| `key` | This character while it exists, unique: what `input.target` takes, and what to track a character by across frames. |
| `hp`, `hp_max`, `sp`, `sp_max` | Exact values, for enemies too. |
| `job`, `job_name` | Party members only: 0–5, and Twin Blade, Blademaster, Heavy Blade, Heavy Axeman, Long Arm or Wavemaster. |
| `gold` | Kite only. |
| `pos` | `{ x, y, z }` in the game's units (z is up). |
| `facing` | Radians on the ground plane. |
| `distance` | From Kite, in the game's units. |
| `conditions` | The conditions on now, each with its time left (see below). Missing ones aren't in the table. |
| `conditions_total` | Each condition's length as it was applied (its time left when it came on, or was put on again), for a bar's full width. |
| `stat_changes` | Stat raises and lowerings on it now (Ap Vorma, Dek Vorma, Pure Water and the other Bloods and Waters, fountains, statues, traps), party, enemies and bosses alike: `{ { stat, index, amount, time, total }, ... }` in `stats`' order. `stat` is the status page's name ("Physical attack" ... "Darkness", "Spirit", "Body") and `index` its place (1-16); `amount` the change in the status page's points (positive a raise, negative a lowering: Ap Vorma 5, Pure Water 10); `time` its time left as the game counts it (one a game update) and `total` its length as applied, as `conditions_total`. The game doesn't keep what applied it. The game's own row of status icons shows these with the conditions. |
| `speed_value` | The speed condition's amount. |
| `targeted`, `dead` | Booleans. |
| `stats` | The party's: the status page's stats, `{ { name, value }, ... }` as it shows them: Physical attack, defense, accuracy, evade, the same Magical, Earth, Water, Fire, Wood, Thunder, Darkness, Spirit, Body. |
| `effects` | The party's added effects (Life Drain, Skill Drain, Critical Hit, Death, No Damage) that are on, `{ { name, value } }`. |
| `exp`, `exp_next` | The party's EXP towards the next level, and what's left (1000 a level). |
| `equipment` | The party's: `{ { slot, item = { category, id, name } or nil }, ... }`, slots Weapon, Head, Body, Hand, Leg. |
| `skills` | The party's: `{ { id, name, sp_cost, kind, usable }, ... }`. `kind` is the skill menu's tab: `"attack"`, `"magic"`, `"recovery"`, `"strengthen"`, `"weaken"`, `"data_drain"`. `usable` is the skill menu's own check (Kite's: not in a town, enough SP, a target for it). |
| `protect_break` | Enemies in Protect Break: the game's count left (300 when it begins, one a game update; bosses keep their own counts). nil when not in it. |
| `drainable` | The target menu would offer Data Drain on it now: in Protect Break, in Data Drain's reach, a kind it takes, alive and in view (the game's own check). |
| `acting` | The skill it's using now, `{ id, name, state, item }`, or nil. `state` is `"requested"`, then `"acting"` as Kite's or a party member's action starts (enemies may stay `"requested"` throughout); `item` is true for an item's effect. There's no progress or total: the game times skills by their animations. The normal attack isn't counted. |
| `portrait` | Party members (and the target when it's one of them): `{ file, texture, u0, v0, u1, v1, rendered [, face] }`, ready for `ui.game_image(p.file, p.texture, w, h, nil, p.u0, p.v0, p.u1, p.v1)` or a draw list's `:game_image`. With the Vulkan renderer it's the character's head drawn from its 3D model as it stands now, in its own colours: `rendered` true, `file` `"@head"`, square, on a clear background; `face` is then the game's face panel picture. Otherwise (another renderer, a scene with no model, the first moments) it's that face picture, `rendered` false; it follows what the panel shows. nil for enemies and NPCs. |

**Conditions:** `poison`, `paralysis`, `sleep`, `confusion`, `charm`, `curse`, `speed`,
`regen_hp`, `regen_sp`, `drain_hp`, `drain_sp`, `invincible`, `critical`, `dying`, `hold`, `dead`.
Each value is the game's own count of time left, counted down once per game update; poison starts
at 5400. `critical`, `dying`, `hold` and `dead` are states rather than timers. To show seconds,
divide by the game's update rate. The unit-frames sample assumes 60 a second; that hasn't been
measured.

Names are the game's text in ASCII. Other bytes show as `?` (some enemies' names are corrupted on
purpose in the game).

## Damage events

`on("damage", fn(ev))` runs once for each number the game shows over a character (even with the
`"damage_numbers"` HUD part hidden), in the order they happened, before the frame's handlers:

| Field | |
|---|---|
| `source`, `source_id` | The attacker's `key` and `id`, or nil when the game doesn't know it (poison and other conditions name the victim). |
| `target`, `target_id` | Who the number is over. |
| `amount` | What the number shows (0 for a miss). |
| `miss` | The number was MISS. |
| `heal`, `sp` | A heal (HP or SP), an SP number. |
| `skill`, `skill_id` | The skill's name and id, or nil for a normal attack. Heals name theirs too (a healing skill, or an item that works as one); a heal over time or a drain has none. |
| `crit` | A critical hit. |
| `elemental`, `element` | An Elemental Hit: the game showed its Elemental Hit popup for this hit (the skill's element is the enemy's own, so it does double damage). `element` is the attack's element in the game's words (`"Earth"`, `"Water"`, `"Fire"`, `"Wood"`, `"Thunder"`, `"Darkness"`), nil when not elemental. |
