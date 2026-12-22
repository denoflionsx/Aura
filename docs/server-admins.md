# The server scripting API

The Lua API a server's scripts use to add NPCs, dialogue, shops, items, spawned enemies and custom
looks, as `imoq_mmo` runs it. Starting a server, its folders, console, saves and updates are in
[mmo-admins.md](mmo-admins.md). The API was first written for a C++ server removed on 2026-12-12;
its design and history are in [server-scripting.md](server-scripting.md).

Contents:

- [Scripting basics](#scripting-basics)
- [API reference](#api-reference)
  - [Globals](#globals) · [server](#the-server-table) · [Events](#events) · [NPCs](#npcs) ·
    [Dialogue](#dialogue) · [Items and shops](#items-and-shops) · [Player data](#player-data) ·
    [Classes](#classes) · [Their story](#their-story) · [Enemies](#enemies) · [NPC looks](#npc-looks)
- [Reference tables](#reference-tables)
- [Examples](#examples)
- [Limits](#limits)
- [Not available yet](#not-available-yet)
- [Troubleshooting](#troubleshooting)

---

## Scripting basics

Scripts are **Lua 5.5** files in `server-content/` beside the server, else in the folder it starts
in (or `--content DIR`). Every `.lua` file is loaded in name order into one state, which serves
every town, field and dungeon the server runs.

A script does its work by **registering handlers** for events (`on`), **starting timers**
(`every`) and **calling actions** (spawning NPCs, giving items, opening shops). The file's top
level runs once at load time. Everything else runs later, on the server's game thread, between
frames.

```lua
-- server-content/10_hello.lua
log("hello from", server.role())
local started = server.time()

on("join", function(player)
  log(player.name, "joined")
end)

every(60, function()
  log("still running after", server.time() - started, "seconds")
end)
```

### The sandbox

Scripts get Lua's `base`, `string`, `table`, `math`, `utf8` and `coroutine` libraries, and the
functions below. They don't get `io`, `os`, `debug`, `package`/`require`, `dofile`, `loadfile`,
`collectgarbage` or `string.dump`: a script can't read or write files, run programs or reach the
network. `load` takes text only (no precompiled chunks).

### Budgets and errors

- Each call into your scripts (a file's top level, one handler, one timer tick, one console line)
  may run **20 million Lua instructions** (`IMOQ_SCRIPT_BUDGET`). Past that it's stopped with
  "took too long".
- The whole state may hold **64 MB** (`IMOQ_SCRIPT_MEMORY`, in MB). Past that, the call that
  allocated is stopped with "not enough memory".
- An error stops only the call it happened in. It's logged with its file and line, and every
  other handler and timer keeps running.
- A timer that runs out of its budget **twice in a row** is cancelled.
- A file that doesn't parse is logged and left out. The others still load.

### Reloading

`reload` at the console throws the whole state away and loads every file again, from scratch:

- Global variables are gone. Handlers and timers are registered again by the files.
- **NPCs your scripts made are removed** from players' games first, then made again by the files.
- **NPC looks** are taken back and offered again.
- Questions waiting for answers are forgotten. A player's answer to one then does nothing.
- Players who are on aren't announced again: `join` doesn't run for them. `place` does, for each
  place already running.
- **Player data is saved first, and kept.** It comes back from the server's database as players are
  seen again.

So write scripts to set everything up from their top level and their `load` handler, and to keep
anything lasting in `player.data`.

### Text

Text shown to players (NPC names, lines, choices) is **printable ASCII**: the game's font. Lines
may contain `\n`. Anything else is refused with an error.

---

## API reference

Below, `player` is a player handle, `npc` an NPC handle, and `place` a place table (see
[Reference tables](#reference-tables)). Positions are `{x, y, z}` in the game's world units.

### Globals

| Function | What |
|---|---|
| `log(...)` / `print(...)` | write the values to the server's log, tab-separated (`scripts: file.lua:LINE: ...`) |
| `on(event, fn)` | call `fn` on `event` (see [Events](#events)). Any number per event, run in the order registered (4096 handlers in all) |
| `every(seconds, fn)` | call `fn` every `seconds` (at least 0.05). Returns a timer id. At most 1024 timers |
| `cancel(id)` | stop a timer. Returns `true` if there was one |
| `load(text [, name [, mode [, env]]])` | Lua's `load`, text only |
| `spawn_npc{...}` | make an NPC in a town . See [NPCs](#npcs) |
| `spawn_enemy{...}` | make an enemy in a field or dungeon floor. See [Enemies](#enemies) |

### The `server` table

| Function | What |
|---|---|
| `server.role()` | always `"own"`: one server runs every place |
| `server.time()` | the time in seconds since 1970, for waits that outlast a restart |
| `server.places()` | the fields and dungeon floors the server runs now, as a list of place tables with their `id` |
| `server.enemy_kinds(place)` | the enemy kinds that place (its table or its `id`) has loaded, as a list of numbers. Empty until the first player's game there has said (wait for `place`); an error for a place the server doesn't run |

### Events

Register with `on(event, fn)`. The handler's arguments:

| Event | Arguments | When |
|---|---|---|
| `"load"` | — | every file has loaded (also after a reload) |
| `"join"` | `player` | a player came on and their character's name is known |
| `"leave"` | `player` | a player left the server. Their `player.data` is saved right after |
| `"enter"` | `player, place` | a player arrived somewhere new (a town, a field, a dungeon room). `place.id` is set when the server runs the place |
| `"talk"` | `player, npc` | a player used the action button on one of your NPCs (after the NPC's own `on_talk`) |
| `"place"` | `place` | a field or dungeon floor the server runs knows its enemy kinds: once for each |
| `"kill"` | `kind, player or nil, pos, place` | an enemy died. `kind` is its enemy kind, `player` the last player to hit it (if a player), `pos` where it died |

`enter` fires when a player's game reports a different area, town, field or room, so it also
fires when they come back to a town from a field.

### NPCs

NPCs live in **towns**.

```lua
local elder = spawn_npc{
  body   = "cbu4body",       -- or a number 0-17, or a shopkeeper (see Bodies)
  name   = "Old Wiseman",    -- printable ASCII, up to 23 characters (default "NPC")
  town   = 0,                -- 0-4 (see Towns; default 0)
  pos    = {-120, 5250, 600},
  facing = 180,              -- degrees (default 0)
  anim   = "idle",           -- "idle", "walk" or "run" while standing (default "idle")
  look   = "redcoat",        -- optional: looks/redcoat.look (see NPC looks)
}
```

`spawn_npc` returns a handle. It's drawn in every player's game in that town, with its name tag,
and is in the action button's list, so players can talk to it.

| Method or field | What |
|---|---|
| `npc.id`, `npc.name` | its number and name |
| `npc.on_talk = function(player) ... end` | called when a player talks to it (within 400 units, in its town) |
| `npc:move_to(pos [, speed])` | walk there from where it is. `speed`: `"walk"` (150 units/s, the default), `"run"` (400) or a number (1-2000). It faces its way, and keeps facing it on arrival |
| `npc:face(degrees)` | stop where it is and turn |
| `npc:anim(name)` | `"idle"`, `"walk"` or `"run"` while standing |
| `npc:position()` | its position now, as three numbers `x, y, z` (moving NPCs included) |
| `npc:say(player, text)` | a line in that player's dialogue window (see [Dialogue](#dialogue)) |
| `npc:ask(player, text, choices [, fn])` | a question (see [Dialogue](#dialogue)) |
| `npc:open_shop(player, kind, items)` | a shop (see [Items and shops](#items-and-shops)) |
| `npc:remove()` | take it away. Its handle then errors with "that NPC was removed" |

At most 64 NPCs per server. A handle's methods can't be replaced (its metatable is locked).

**Finding positions:** have an NPC log where players talk to it, or log arrivals:

```lua
on("talk", function(p) log(p.name, "is at", p:position()) end)
```

The game's **Debug > Performance** window (menu key `` ` ``), **Copy report**, also lists Kite's
position.

### Dialogue

```lua
npc:say(player, "Welcome to Mac Anu.\nMind the canals.")

if npc:ask(player, "Will you help an old man?", {"Gladly", "Not now"}) == 1 then
  npc:say(player, "Bless you.")
end
```

- Lines show in the game's own window as `"Name: text"`, wrapped at 30 characters and three lines
  a page. Longer text gets a Next row between pages.
- `say` text and `ask` questions: up to **600 characters**.
- `ask` takes **1 to 24 choices** of up to **15 characters** each. More than seven go in pages of
  six with a "More..." row; backing out goes back a page, and from the first page out.
- A choice is its text, or `{ "Text", enabled = false }`: shown grey, and can't be chosen.
- `ask` waits for the answer and returns it: 1 for the first choice, 0 if the player backed out.
  The rest of the server goes on meanwhile. If the player leaves first, the rest of the
  conversation never runs.
- Waiting works in `on_talk`, in `on(...)` handlers (but `"load"`) and in callbacks. Elsewhere (a timer,
  the console), or to go on without waiting, give a function: `npc:ask(player, text, choices,
  function(choice, who) ... end)`. It runs once, and only for that player's answer.
- At most 1024 questions may wait for answers at once.
- `say` and `ask` take only a player handle your script was given (from an event, `on_talk` or a
  callback).

### Items and shops

An item is its name (`"Health Drink"`, in any case) or a `category, id` pair from the game's own
tables (see [Item categories](#item-categories)). Every call checks them: an item the game doesn't
have, or a count outside 1-99, is an error. Six names belong to two items (Demonic Sword, Marine
Spear, Moon Knife, Spark Sword, Steelblade, Tonosama Sword): give those by category and id.

| Method | What |
|---|---|
| `player:exchange({ take = items, give = items } [, fn])` | take and give all of it, or nothing (see below) |
| `player:give_item(item [, count])` | add `count` (default 1) to their inventory. Their game says "Received NAME xN." in the chat log. What has no room in their bag is lost: `exchange` checks first |
| `player:take_item(item [, count])` | if they carry at least `count`, take them and return `true`; otherwise take nothing and return `false` |
| `player:has_item(item [, count])` | whether they carry at least `count` (default 1) |
| `player:item_count(item)` | how many they carry; `nil` before their game has reported its inventory |
| `npc:open_shop(player, kind, items)` | open the game's vendor menu on that NPC for that player |
| `server.item_name(category, id)` | the item's name; `nil` if there's none |
| `server.item(name)` | its category and id; `nil` if no item, or more than one, has that name |

What a player carries is what their game last reported. It reports when its inventory changes, at
most once a second. `give_item` and `take_item` update the server's copy at once.

`exchange` is for trades and prices. The player's game checks that they carry everything in `take`
and have room for everything in `give`, then does both, or neither:

```lua
local ok, why, slots = player:exchange{
  take = { "Health Drink", 5 },                   -- one item and its count,
  give = { { "Antidote", 2 }, { 15, 11, 1 } },    -- or a list of up to 8
}
```

- Without a function it waits for their game's answer, as `ask` does, and returns it; with one,
  `fn(ok, why, slots, player)`.
- When not `ok`, nothing changed and `why` is `"missing"` (they don't carry it), `"bag"` (no room:
  `slots` is how many more to free, 0 when they'd have over 99 of something) or `"busy"` (they're
  trading).
- What they wear isn't in their bag, so it can't be taken.

`open_shop`:

```lua
shopkeep:open_shop(player, "equipment", { {0, 1}, {0, 2}, {1, 1} })
```

- `kind` is `"item"`, `"equipment"` or `"magic"`: which of the game's menus it is.
- `items` is a list of 1 to 24 items: names, or `{category, id}` pairs.
- The menu opens on that NPC once the player's Kite is free (after the dialogue window closes).
  Buy shows your list at the game's own prices; Sell is the game's usual one. Talk goes back to
  the menu (there's no vendor greeting).
- Buying is done by the player's game: it spends their GP and adds the item, as any shop does.

### Player data

`player.data` is a table kept per **character**, saved between sessions and restarts.

```lua
npc.on_talk = function(p)
  p.data.visits = (p.data.visits or 0) + 1
  npc:say(p, "You've been here " .. p.data.visits .. " times.")
end
```

- It's saved as JSON in the server's database (`mmo-data/mmo.db`) every 30 seconds, when the player
  leaves, and when the scripts reload or the server stops.
- It keeps strings, numbers, booleans and tables of those: keys that are strings, or lists
  (`1..n`), up to 16 tables deep and 256 KB a player. Anything else (functions, for one) is left
  out, and the log says so.
- Every handle for the same character shares the same table.
- Each of an account's characters has its own. With `no-keep` there are no accounts: it's kept by
  the name of the character they came on with, so two characters with the same name can get each
  other's.

### Classes

| Method | What |
|---|---|
| `player:class()` | `"Twin Blade"`, `"Blademaster"`, `"Heavy Blade"`, `"Heavy Axeman"`, `"Long Arm"` or `"Wavemaster"`; `nil` before their game has said |
| `player:level()` | their level; `nil` before their game has said |
| `player:set_class(class [, { cost = items }] [, fn(ok, why, slots, player)])` | have their game change their class, in a town. Their weapon, and armour the new class can't wear, go into their bag. `cost` (as `exchange`'s `take`) is taken with the change, never without it. Returns, or calls `fn` with, `ok` once it's done, or why not, with nothing changed: `"bag"` (`slots`: how many more to free), `"missing"` (the cost), `"same"`, `"place"` (not in a town) or `"busy"` |

`examples/server-content/class_change.lua` in Aura's source is a whole class change NPC, and
`core_decompiler.lua` beside it one that takes Virus Cores apart into simpler ones.

### Their story

Read only, from the server's own copy. All are `nil` before it has one.

| Method | What |
|---|---|
| `player:story()` | `{ volume = 1-4, clears = volumes cleared, completed = {event groups} }` |
| `player:event_done(group)` | whether that event group is complete |
| `player:event_bit(group, bit)` | whether one step of it is done |
| `player:event_status(id)` | an event status counter |
| `player:keyword_known(id)` | whether they know that Chaos Gate keyword |
| `player:key_item(id)` | how many of that key item they have |

### Enemies

The server runs the fields and dungeon floors players are in, and their enemies. Scripts can add
enemies there:

```lua
on("enter", function(p, place)
  if not place.id then return end    -- a town, or a place the server doesn't run
  local x, y, z = p:position()
  local kinds = server.enemy_kinds(place)    -- empty for the first player there, until "place"
  if x and #kinds > 0 then
    spawn_enemy{ place = place, kind = kinds[1], pos = { x + 200, y + 150, z } }
  end
end)

on("kill", function(kind, p, pos, place)
  if p then
    p.data.kills = (p.data.kills or 0) + 1
    if p.data.kills % 10 == 0 then p:give_item(10, 0) end
  end
end)
```

| Function | What |
|---|---|
| `spawn_enemy{ place = P, kind = N, pos = {x, y, z} }` | make one enemy of kind N in place P (its table or its `id`), set on the ground at `pos`. Returns `true`, or `false` past the place's 64. An error if `kind` isn't loaded there, or the server doesn't run P |
| `server.enemy_kinds(place)` | the kinds that place has loaded: the only ones that can be made |
| `player:position()` | `x, y, z` where their game last said they were (`nil` before it has) |

- Only kinds the place has loaded can be made, since players' games have to have them loaded too.
  Each field loads its own few kinds.
- At most 64 script enemies per place (the count starts again when the place has closed and opens
  anew).
- The server runs a spawned enemy like the place's own: it goes for the players there, and its
  death reaches `on("kill")`.

### NPC looks

An NPC can wear a look of your own: a body file edited the way a body mod edits one (recoloured
textures, new palettes, reshaped models on one of the game's 18 bodies).

```
server-content/looks/redcoat.look    made from a modded copy of the body's file (here cbu4body's)
```

Make the `.look` once, with the game (from the file, or a mod's unpacked folder of it):

```
imoq --npc-look CBU4BODY.CCS server-content/looks/redcoat.look
```

```lua
spawn_npc{ body = "cbu4body", name = "Redcoat", pos = {-120, 5250, 600}, look = "redcoat" }
```

- The look must be made from the **NPC's body**. A look used with another body is an error, and
  shopkeepers take none.
- It's shared under the [shared looks](online.md) rules: only models, textures and palettes can
  change, with the same vertices and the same file structure as the game's. Nothing in it runs:
  players' games rebuild it on their own data.
- Names are letters, digits, `-` and `_`. At most **24 looks of 4 MB** per server.
- Players' games fetch a look when they first need it (`[looks] fetching player 0's NPC look` in
  their log). Until it arrives, and for players with `--looks off` or `send`, the NPC wears its
  body's own look.
- If a look can't be shared (a model with different vertices, for instance), `imoq --npc-look` says
  why. `spawn_npc` errors when the `.look` is missing or for another body.

---

## Reference tables

### Player handles

| Field | What |
|---|---|
| `player.peer` | their number in the session |
| `player.name` | their character's name, as the other players see it |
| `player.data` | their [player data](#player-data) table |

Methods: `exchange`, `give_item`, `take_item`, `has_item`, `item_count`, `position`, `class`, `level`,
`set_class`, `story`, `event_done`, `event_bit`, `event_status`, `keyword_known`, `key_item`.

A handle is given to your handlers. Make your own (`{peer = 1}`) and the API refuses it.

### Places

```lua
{ kind = "town", area = 0, town = 0, server = 0 }
{ kind = "field", area = 1, zone = 1002003, server = 0 }
{ kind = "dungeon", area = 2, zone = 1002003, floor = 1, block = 4, server = 0 }
```

| Field | What |
|---|---|
| `kind` | `"town"`, `"field"` or `"dungeon"` |
| `area` | 0 town, 1 field, 2 dungeon |
| `town` | towns: which (see Towns) |
| `zone` | fields and dungeons: the keywords' seed (A×1,000,000 + B×1,000 + C); an event area's field is its negative number (area 17 is `-17`) |
| `floor`, `block` | dungeons: the floor and room |
| `server` | the game's server (Δ, Θ, ...) |
| `id` | the place's number while the server runs it, for `server.enemy_kinds` and `spawn_enemy`; not set in towns |

### Towns

| `town` | Root town |
|---|---|
| 0 | Mac Anu (Δ) |
| 1 | Dun Loireag (Θ) |
| 2 | Carmina Gadelica (Λ) |
| 3 | Fort Ouph (Σ) |
| 4 | Lia Fail (Ω) |

### Bodies

`body` takes the number or the body file's name:

| # | Name | # | Name | # | Name |
|---|---|---|---|---|---|
| 0 | `ctu1body` | 6 | `cbu1body` | 12 | `cbu5body` |
| 1 | `cbu3body` | 7 | `ctu3body` | 13 | `cla2body` |
| 2 | `cbu4body` | 8 | `cha1body` | 14 | `cha2body` |
| 3 | `cbu2body` | 9 | `cwm3body` | 15 | `chb1body` |
| 4 | `chb2body` | 10 | `cwm1body` | 16 | `cwm4body` |
| 5 | `cla1body` | 11 | `ctu2body` | 17 | `cwm2body` |

These are the player character bodies (0 is Kite's). `"ctr1"` to `"ctr4"` are the towns' shopkeepers
and `"administrator"` the Administrator. They have no walk (one that moves slides) and take no
`look`. The game's other NPC models aren't available yet.

### Item categories

| Category | What | Ids |
|---|---|---|
| 0-5 | weapons, one category per class | 0 to 81, 76, 96, 74, 73, 75 |
| 6 | head armour | 0-68 |
| 7 | body armour | 0-67 |
| 8 | arm armour | 0-66 |
| 9 | leg armour | 0-67 |
| 10 | items | 0-23 (3 is Antidote) |
| 11 | items | 0-71 |
| 12 | items | 0-33 |
| 13 | items | 0-2 |
| 14 | items | 0-21 |
| 15 | key items | 0-290 |

Ids follow the game's own item tables. A quick way to identify one is `give_item` it to yourself
and read the "Received ..." line.

### Enemy kinds

Enemy kinds are indexes into the game's enemy table (0-302). Use `server.enemy_kinds(place)` to see
which a place has loaded.

---

## Examples

### A quest giver

```lua
-- server-content/20_elder.lua
local elder = spawn_npc{ body = "cbu4body", name = "Old Wiseman", town = 0,
                         pos = {-120, 5250, 600}, facing = 180 }

function elder.on_talk(p)
  local q = p.data.antidotes
  if not q then
    if elder:ask(p, "My medicine ran out. Bring me 3 Antidotes?", {"Gladly", "Not now"}) == 1 then
      p.data.antidotes = "asked"
      elder:say(p, "Thank you, traveller.")
    end
  elseif q == "asked" then
    local ok, why = p:exchange{ take = { "Antidote", 3 }, give = { 0, 2, 1 } }  -- a weapon as the reward
    if ok then
      p.data.antidotes = "done"
      elder:say(p, "Bless you! Take this blade.")
    elseif why == "bag" then
      elder:say(p, "Make room in your bag for a blade first.")
    else
      elder:say(p, "Three Antidotes, please.")
    end
  else
    elder:say(p, "The canals are calm today.")
  end
end
```

### A shop with a patrol

```lua
-- server-content/30_market.lua
local merchant = spawn_npc{ body = 6, name = "Merchant", town = 0, pos = {150, 5000, 600} }

function merchant.on_talk(p)
  merchant:ask(p, "Care to see my wares?", {"Browse", "No thanks"}, function(c, who)
    if c == 1 then
      merchant:open_shop(who, "equipment", { {0, 1}, {0, 2}, {6, 1}, {7, 1} })
    end
  end)
end

local guard = spawn_npc{ body = "cwm1body", name = "Guard", town = 0, pos = {150, 4600, 600} }
local out = false
every(6, function()
  out = not out
  guard:move_to(out and {150, 4200, 600} or {150, 4600, 600})
end)
```

### Field events

```lua
-- server-content/40_fields.lua
on("place", function(place)
  log("now running", place.kind, place.zone, table.concat(server.enemy_kinds(place), " "))
end)

on("enter", function(p, place)
  if not place.id then return end    -- a town, or a place the server doesn't run
  p.data.fields = (p.data.fields or 0) + 1
  local x, y, z = p:position()
  local kinds = server.enemy_kinds(place)
  if x and #kinds > 0 and math.random() < 0.3 then
    for i = 1, 3 do
      spawn_enemy{ place = place, kind = kinds[math.random(#kinds)], pos = { x + 150 * i, y + 300, z } }
    end
  end
end)

on("kill", function(kind, p)
  if p and math.random() < 0.1 then p:give_item(10, 0) end
end)
```

---

## Limits

| What | Limit |
|---|---|
| Instructions per call | 20,000,000 (`IMOQ_SCRIPT_BUDGET`) |
| Script memory | 64 MB (`IMOQ_SCRIPT_MEMORY`) |
| Handlers | 4096 |
| Timers | 1024, each at least 0.05 s apart |
| NPCs | 64 per server |
| NPC names | 23 characters, printable ASCII |
| Lines and questions | 600 characters; 1-3 choices of 15 |
| Questions waiting | 1024 |
| Talk reach | 400 units, same town |
| Shop lists | 1-24 items |
| Item counts | 1-99 per call |
| Player data | 256 KB, 16 levels deep, per character |
| Script enemies | 64 per place |
| NPC looks | 24 per server, 4 MB each |

## Not available yet

These are planned in [server-scripting.md](server-scripting.md) but not built:

- chat commands (`on("chat")`), and scripts sending chat lines
- `player:warp(...)`, board posts and mail from scripts
- an `on("item")` event for items used
- NPCs from the game's NPC tables (only the 18 player bodies, the shopkeepers and the Administrator)
- custom voice lines for NPCs

## Troubleshooting

- **"no scripts in ..."**: the folder has no `.lua` files. **"no content folder"**: there's no
  `server-content/` beside the server or where it starts. Check `--content` and the path in that log
  line.
- **An NPC doesn't appear**: it must be in a town (`town` 0-4). Players see it once they're in that
  town.
- **Talking does nothing**: players must be within 400 units of the NPC, in its town. A talk from
  farther off is ignored.
- **`spawn_enemy` errors "isn't loaded in that place"**: use a kind from
  `server.enemy_kinds(place)`, once the place knows its kinds (from `place` on).
- **A look doesn't show**: check the log for `NPC look NAME: ...` (offered) or the error. Players
  with `--looks off` or `send` see the NPC's own body.
- **Players can't join, or a character is refused**: see
  [Troubleshooting](mmo-admins.md#troubleshooting) in the admin's guide. For a refused save the log
  has `characters: NAME's save refused:` and why.
