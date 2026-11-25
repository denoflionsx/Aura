# Running a server: the admin's guide and scripting API

This is for people who run a dedicated server: how to start one, what its folders hold, and the
Lua API its scripts use to add NPCs, dialogue, shops, items, spawned enemies and custom looks.
How it all works inside is in [server.md](server.md) and [server-scripting.md](server-scripting.md).

Contents:

- [Starting a server](#starting-a-server)
- [Folders](#folders)
- [Updating](#updating)
- [The console](#the-console)
- [Server-kept characters](#server-kept-characters)
- [Scripting basics](#scripting-basics)
- [API reference](#api-reference)
  - [Globals](#globals) · [server](#the-server-table) · [Events](#events) · [NPCs](#npcs) ·
    [Dialogue](#dialogue) · [Items and shops](#items-and-shops) · [Player data](#player-data) ·
    [Enemies (instances)](#enemies-instances) · [NPC looks](#npc-looks)
- [Reference tables](#reference-tables)
- [Examples](#examples)
- [Limits](#limits)
- [Not available yet](#not-available-yet)
- [Troubleshooting](#troubleshooting)

---

## Starting a server

A package has `imoq_server` (`imoq_server.exe` on Windows). It's the game with no window, drawing
nothing. Use it for servers: `imoq` with `--server` opens a window.

What it needs beside it:

- **The game data**, `base.zip`. Running the game once with your disc image (`--iso game.iso`, or
  the launcher's Data page) builds it, and the image isn't needed after that.
- **A save, optionally.** The server logs into The World as a hidden Kite, with the save in memory
  card file 1 of `memcard/` (or the folder `IMOQ_MEMCARD` names) if there is one (any save that
  reaches a town works), else with one built into it (in a town, its player named "Server"); a
  hub's instances do the same.

A server on its own (one process runs the town and the fields):

```
imoq_server --server --name "My Server"
```

A hub with instances (recommended: the hub runs the towns and starts an instance process for each
field or dungeon room players are in):

```
imoq_server --server --instances 4 --instances-min 1 --name "My Server" --server-saves
```

| Option | What |
|---|---|
| `--server` | be a dedicated server: host a session with no player in it |
| `--name NAME` | the session's name, as the lobby lists it |
| `--port N` | UDP port (default 47267). Open it on your router/firewall |
| `--lobby ADDR` | list the session on a lobby server (`ADDR` or `ADDR:PORT`, UDP 47268) |
| `--instances N` | be a hub: up to N instances at once, each running one place (folders and logs in `instances/`) |
| `--instances-min M` | instances started at once and kept (default 1). When all are busy another starts; a spare unused for two minutes stops, down to M |
| `--content DIR` | the scripts' folder (default `server-content` beside the server). The hub passes it on to its instances |
| `--data DIR` | where scripts' player data and kept characters go (default `server-data` beside the server) |
| `--server-saves` | keep players' characters on the server (see [below](#server-kept-characters)) |
| `--looks MODE` | shared looks: `on` (default), `send`, `receive` or `off`. NPC looks need `on` or `send` |
| `--config PATH` | an options file (default `imoq.ini`): the same options as `key = value`, without the `--` |

Players join with the launcher, or with `imoq --join ADDR[:PORT]`. Players and the server must run
the same package build (the online build number has to match) and the same game data and mods.

The log is `imoq.log` beside the server (each instance's is in `instances/<n>/`). Script output
goes there, prefixed `[script]`.

## Folders

```
imoq_server(.exe)
imoq_server_update(.exe)     the updater (see Updating)
version.txt, built.txt       the installed build, for the updater
base.zip                     the game data
memcard/                     the server's own save (file 1)
server-content/              your scripts (--content)
    *.lua                    loaded in name order: 10_npcs.lua before 20_shops.lua
    looks/NAME.ccs           NPC looks (see NPC looks)
server-data/                 written by the server (--data)
    players/NAME.json        each character's player.data
    characters/              kept characters (--server-saves)
        server-id            this server's identity: keep it, or every player starts over
        <hash>.sav           one per player key
instances/<n>/               a hub's instances: their logs and save copies
```

Back up `server-data/`. Deleting `characters/server-id` makes the server a new one to every
player's game: their keys for it no longer match, and they all start again from their own saves.

## Updating

`imoq_server_update` (in the server package) installs the latest server package over its folder.
Stop the server first, with its instances and any lobby run from that folder: it refuses while
`imoq_server` or `imoq_lobby` is running.

```
imoq_server_update            install the latest server package, if there's a newer one
imoq_server_update --check    only say whether there is one (exit code 10 when there is)
```

- It keeps what's yours: `imoq.ini`, `server-content/`, `server-data/`, `instances/`,
  `server-update.ini`, `base.zip`, `memcard/`, the logs. Everything else is the package's.
- It reads `server-update.json` (the server packages' update file, published beside them), from
  `https://dothack.online/server-update.json` by default. Another source: `--url URL`, or
  `update-url = URL` in `server-update.ini` beside it; a server whose certificate isn't a public
  one: `--ca FILE` or `update-ca = FILE`.
- It never installs an older build than the one there, and checks the download's size and
  checksum against the update file.
- It needs `curl` and `tar`, which Windows 10 (1803 and later) and every Linux distribution have.
- Exit codes: 0 updated or up to date, 10 an update is there (`--check`), 1 an error, 2 the
  folder isn't a server package (no `version.txt`). So a scheduled job can run
  `imoq_server_update --check` and restart the server through the update when it returns 10.

## The console

A hub, or a server on its own, reads commands from its standard input (the terminal it runs in):

| Command | What |
|---|---|
| `reload` | load every script again, from a fresh state (see [reloading](#reloading)) |
| `lua CODE` | run a line of Lua in the scripts' state. An expression's value is logged: `lua #server.enemy_kinds()`, `lua npc:position()` |
| `help` | list these |

Instances have no console: they share the hub's input. Reload the hub, and restart instances by
letting them stop (they stop when unused) or by restarting the hub.

## Server-kept characters

With `--server-saves` the server keeps each player's character, so a save edited at home has no
effect on it:

- **First join:** when the player logs into The World, their game sends its save to the server.
  The server checks it against what the game itself allows (items the game has, 1 to 99 of each,
  key items up to 99, levels 1 to 99, GP up to 9,999,999, Kite's equipment) and keeps it, or
  refuses it, and the player's game says why and leaves the session.
- **After that:** the server sends its copy each time they join, and their game plays that copy
  in place of the card's. Saving in The World saves to the server, which checks it the same way
  and that it's the same character. The memory card is never touched: the player's own save comes
  back when they return to the desktop.
- **Keys:** each player's game makes a random key for your server the first time and keeps it in
  `server-keys.txt` beside their game. That file is their character on your server: if they lose
  it, they start again from their card's save. Keys are per server, so your server never learns
  one that works elsewhere.

What this does *not* do yet: saves are judged by the game's ranges, not by what the server
actually gave out, so a modified game could still save values it never earned as long as they're
in range. Anything that must not be faked belongs in [player data](#player-data), which only your
scripts write.

---

## Scripting basics

Scripts are **Lua 5.5** files in `server-content/`. Every `.lua` file is loaded in name order into
one state per process: the hub (or the server on its own) runs one, and each instance runs its own
copy of the same files. A script asks where it is running with `server.role()`.

A script does its work by **registering handlers** for events (`on`), **starting timers**
(`every`) and **calling actions** (spawning NPCs, giving items, opening shops). The file's top
level runs once at load time. Everything else runs later, on the server's game thread, between
frames.

```lua
-- server-content/10_hello.lua
log("hello from", server.role())

on("join", function(player)
  log(player.name, "joined")
end)

every(60, function()
  log("still running after", math.floor(server.time()), "seconds")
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
- **Player data is saved first, and kept.** It comes back from disk as players are seen again.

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
| `log(...)` / `print(...)` | write the values to the server's log, tab-separated (`[script] file.lua:LINE: ...`) |
| `on(event, fn)` | call `fn` on `event` (see [Events](#events)). Any number per event, run in the order registered |
| `every(seconds, fn)` | call `fn` every `seconds` (at least 0.05). Returns a timer id. At most 1024 timers |
| `cancel(id)` | stop a timer. Returns `true` if there was one |
| `load(text [, name [, mode [, env]]])` | Lua's `load`, text only |
| `spawn_npc{...}` | make an NPC in a town (hub or server on its own). See [NPCs](#npcs) |
| `spawn_enemy{...}` | make an enemy in an instance's place. See [Enemies](#enemies-instances) |

### The `server` table

| Function | What |
|---|---|
| `server.role()` | `"hub"`, `"instance"` or `"own"` (a server with no instances) |
| `server.time()` | seconds since the scripts were (re)loaded |
| `server.place()` | an instance's place (a place table); `nil` on a hub or a server on its own, and on an instance before the hub gives it one |
| `server.enemy_kinds()` | the enemy kinds an instance's place has loaded, as a list of numbers. Empty elsewhere, and until the place's scene has loaded (ask in `enter`, not in `place`) |

### Events

Register with `on(event, fn)`. The handler's arguments:

| Event | Arguments | Where | When |
|---|---|---|---|
| `"load"` | — | all | every file has loaded (also after a reload) |
| `"join"` | `player` | all | a player's game first reports their character (name known) |
| `"leave"` | `player` | all | a player left the session. Their `player.data` is saved right after |
| `"enter"` | `player, place` | all | a player arrived somewhere new (a town, a field, a dungeon room). On an instance, only arrivals at its own place |
| `"talk"` | `player, npc` | hub, own | a player used the action button on one of your NPCs (after the NPC's own `on_talk`) |
| `"place"` | `place` | instance | the hub gave this instance a place to run |
| `"kill"` | `kind, player or nil, pos` | instance | an enemy died. `kind` is its enemy kind, `player` the last player to hit it (if a player), `pos` where it died |

`enter` fires when a player's game reports a different area, town, field or room, so it also
fires when they come back to the hub's town from a field.

### NPCs

NPCs live in **towns**, so only a hub or a server on its own can make them.

```lua
local elder = spawn_npc{
  body   = "cbu4body",       -- or a number 0-17 (see Bodies)
  name   = "Old Wiseman",    -- printable ASCII, up to 23 characters (default "NPC")
  town   = 0,                -- 0-4 (see Towns; default 0)
  pos    = {-120, 5250, 600},
  facing = 180,              -- degrees (default 0)
  anim   = "idle",           -- "idle", "walk" or "run" while standing (default "idle")
  look   = "redcoat",        -- optional: looks/redcoat.ccs (see NPC looks)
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
| `npc:ask(player, text, choices, fn)` | a question (see [Dialogue](#dialogue)) |
| `npc:open_shop(player, kind, items)` | a shop (see [Items and shops](#items-and-shops)) |
| `npc:remove()` | take it away. Its handle then errors with "that NPC was removed" |

At most 64 NPCs per server. A handle's methods can't be replaced (its metatable is locked).

**Finding positions:** have an NPC log where players talk to it, or log arrivals:

```lua
on("talk", function(p) log(p.name, "is at", p:position()) end)
```

A player's F3 report (Copy) also lists Kite's position.

### Dialogue

```lua
npc:say(player, "Welcome to Mac Anu.\nMind the canals.")

npc:ask(player, "Will you help an old man?", {"Gladly", "Not now"}, function(choice, who)
  if choice == 1 then npc:say(who, "Bless you.") end
end)
```

- Lines show in the game's own window as `"Name: text"`, wrapped at 30 characters and three lines
  a page. Longer text gets a Next row between pages.
- `say` text and `ask` questions: up to **600 characters**.
- `ask` takes **1 to 3 choices** of up to **15 characters** each.
- The callback gets `choice` (1 for the first choice, 0 if the player backed out) and the player.
  It runs once, and only for that player's answer.
- At most 1024 questions may wait for answers at once.
- `say` and `ask` take only a player handle your script was given (from an event, `on_talk` or a
  callback).

### Items and shops

Items are `(category, id)` pairs from the game's own tables (see [Item categories](#item-categories)).
Every call checks them: an item the game doesn't have, or a count outside 1-99, is an error.

| Method | What |
|---|---|
| `player:give_item(category, id [, count])` | add `count` (default 1) to their inventory. Their game says "Received NAME xN." in the chat log |
| `player:take_item(category, id [, count])` | if they carry at least `count`, take them and return `true`; otherwise take nothing and return `false` |
| `player:has_item(category, id [, count])` | whether they carry at least `count` (default 1) |
| `player:item_count(category, id)` | how many they carry; `nil` before their game has reported its inventory |
| `npc:open_shop(player, kind, items)` | open the game's vendor menu on that NPC for that player |

What a player carries is what their game last reported. It reports when its inventory changes, at
most once a second. `give_item` and `take_item` update the server's copy at once.

`open_shop`:

```lua
shopkeep:open_shop(player, "equipment", { {0, 1}, {0, 2}, {1, 1} })
```

- `kind` is `"item"`, `"equipment"` or `"magic"`: which of the game's menus it is.
- `items` is a list of 1 to 24 `{category, id}` pairs.
- The menu opens on that NPC once the player's Kite is free (after the dialogue window closes).
  Buy shows your list at the game's own prices; Sell is the game's usual one. Talk goes back to
  the menu (there's no vendor greeting).
- Buying is done by the player's game: it spends their GP and adds the item, as any shop does.

### Player data

`player.data` is a table kept per **character name**, saved between sessions and restarts.

```lua
npc.on_talk = function(p)
  p.data.visits = (p.data.visits or 0) + 1
  npc:say(p, "You've been here " .. p.data.visits .. " times.")
end
```

- It's saved as JSON in `server-data/players/NAME.json` every 30 seconds, when the player leaves,
  and when the scripts reload or the server stops.
- It keeps strings, numbers, booleans and tables of those: keys that are strings, or lists
  (`1..n`), up to 16 tables deep and 256 KB a player. Anything else (functions, for one) is left
  out, and the log says so.
- Every handle for the same character shares the same table.
- Only a hub or a server on its own writes it. An instance keeps its scripts' `player.data` in
  memory only.
- Two players whose characters have the same name share it.

### Enemies (instances)

An instance runs one field or dungeon room, simulates its enemies, and its players' games show
them. Its scripts can add enemies there:

```lua
on("enter", function(p, place)
  if server.role() ~= "instance" then return end
  local x, y, z = p:position()
  local kinds = server.enemy_kinds()
  if x and #kinds > 0 then
    spawn_enemy{ kind = kinds[1], pos = { x + 200, y + 150, z } }
  end
end)

on("kill", function(kind, p, pos)
  if p then
    p.data.kills = (p.data.kills or 0) + 1
    if p.data.kills % 10 == 0 then p:give_item(10, 0) end
  end
end)
```

| Function | What |
|---|---|
| `spawn_enemy{ kind = N, pos = {x, y, z} }` | make one enemy of kind N, set on the ground at `pos`. Returns `true` if made, `false` if the instance isn't at its place right now. An error if `kind` isn't loaded there, or on a hub |
| `server.enemy_kinds()` | the kinds this place has loaded: the only ones that can be made |
| `player:position()` | `x, y, z` where their game last said they were (`nil` before it has) |

- Only kinds the place has loaded can be made, since players' games have to have them loaded too.
  Each field loads its own few kinds.
- At most 64 script enemies per place (the count starts again when the instance gets a new place).
- A spawned enemy is made the way the game makes a field's enemies, and the instance simulates it
  like the place's own: it goes for the players there. Its death reaches `on("kill")` through
  the same path as theirs. (Not yet confirmed in a live test: a kill of a script's enemy, and
  every player's game showing it. Try it on your server before relying on it.)

### NPC looks

An NPC can wear a look of your own: a body file edited the way a body mod edits one (recoloured
textures, new palettes, reshaped models on one of the game's 18 bodies).

```
server-content/looks/redcoat.ccs     a modded copy of the body's file (here cbu4body's)
```

```lua
spawn_npc{ body = "cbu4body", name = "Redcoat", pos = {-120, 5250, 600}, look = "redcoat" }
```

- The file must be a modded version of the **NPC's body**. A look used with another body is an
  error.
- It's shared under the [shared looks](online.md) rules: only models, textures and palettes can
  change, with the same vertices and the same file structure as the game's. Nothing in it runs:
  players' games rebuild it on their own data.
- Names are letters, digits, `-` and `_`. At most **24 looks of 4 MB** per server.
- Players' games fetch a look when they first need it (`[looks] fetching player 0's NPC look` in
  their log). Until it arrives, and for players with `--looks off` or `send`, the NPC wears its
  body's own look.
- If a look can't be shared, `spawn_npc` errors and says why (for instance, a model with different
  vertices).

---

## Reference tables

### Player handles

| Field | What |
|---|---|
| `player.peer` | their number in the session |
| `player.name` | their character's name |
| `player.data` | their [player data](#player-data) table |

Methods: `give_item`, `take_item`, `has_item`, `item_count`, `position`.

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

These are the player character bodies (0 is Kite's). NPC-only models from the game's NPC tables
aren't available yet.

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

Enemy kinds are indexes into the game's enemy table (0-302). Use `server.enemy_kinds()` on an
instance to see which its place has loaded.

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
    elder:ask(p, "My medicine ran out. Bring me 3 Antidotes?", {"Gladly", "Not now"},
      function(c, who)
        if c == 1 then
          who.data.antidotes = "asked"
          elder:say(who, "Thank you, traveller.")
        end
      end)
  elseif q == "asked" then
    if p:take_item(10, 3, 3) then
      p:give_item(0, 2)        -- a weapon as the reward
      p.data.antidotes = "done"
      elder:say(p, "Bless you! Take this blade.")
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

### Field events on instances

```lua
-- server-content/40_fields.lua
if server.role() == "instance" then
  on("place", function(place)
    log("now running", place.kind, place.zone)
  end)

  on("enter", function(p, place)
    p.data.fields = (p.data.fields or 0) + 1    -- (in memory only on an instance)
    local x, y, z = p:position()
    local kinds = server.enemy_kinds()
    if x and #kinds > 0 and math.random() < 0.3 then
      for i = 1, 3 do
        spawn_enemy{ kind = kinds[math.random(#kinds)], pos = { x + 150 * i, y + 300, z } }
      end
    end
  end)

  on("kill", function(kind, p)
    if p and math.random() < 0.1 then p:give_item(10, 0) end
  end)
end
```

---

## Limits

| What | Limit |
|---|---|
| Instructions per call | 20,000,000 (`IMOQ_SCRIPT_BUDGET`) |
| Script memory | 64 MB (`IMOQ_SCRIPT_MEMORY`) |
| Timers | 1024, each at least 0.05 s apart |
| NPCs | 64 per server |
| NPC names | 23 characters, printable ASCII |
| Lines and questions | 600 characters; 1-3 choices of 15 |
| Questions waiting | 1024 |
| Talk reach | 400 units, same town |
| Shop lists | 1-24 items |
| Item counts | 1-99 per call |
| Player data | 256 KB, 16 levels deep, per character |
| Script enemies | 64 per instance place |
| NPC looks | 24 per server, 4 MB each |

## Not available yet

These are planned in [server-scripting.md](server-scripting.md) but not built:

- chat commands (`on("chat")`), and scripts sending chat lines
- `player:warp(...)`, board posts and mail from scripts
- an `on("item")` event for items used
- NPCs from the game's NPC tables (only the 18 player bodies)
- custom voice lines for NPCs
- characters kept by account (they're kept by the key file in each player's game folder)

## Troubleshooting

- **"this build has no Lua"**: the build was made without `third_party/lua`. Use a package, or run
  `git submodule update --init third_party/lua` and build again.
- **"no scripts in ..."**: the folder has no `.lua` files. Check `--content` and the path in that
  log line.
- **An NPC doesn't appear**: it must be in a town (`town` 0-4) and spawned by the hub, not an
  instance. Players see it once they're in that town.
- **Talking does nothing**: players must be within 400 units of the NPC, in its town. Check the
  log for "from too far".
- **`spawn_enemy` errors "isn't loaded in this place"**: use a kind from `server.enemy_kinds()`,
  and call it after the place's scene is up (in `enter`, not `place`).
- **A look doesn't show**: check the log for `NPC look NAME: ...` (offered) or the error. Players
  with `--looks off` see the NPC's own body.
- **Players can't join**: same package build, same game data and mods, and the UDP port open.
- **A player's character was refused** (`--server-saves`): the log says why
  (`[characters] NAME's character refused: ...`). A save edited past the game's limits can't join.
