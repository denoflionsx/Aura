# Server scripting

For running a server, see [mmo-admins.md](mmo-admins.md); for the scripting API as an admin uses it, see
[server-admins.md](server-admins.md).

*Where this speaks of `imoq_server`, hubs, instances, `--server-saves` or `--scripts-selftest`, it
records the C++ server removed on 2026-12-12; `imoq_mmo` runs the same API
([below](#on-the-mmo-server)).*

Custom content for dedicated servers (docs/server.md): the people running a server write scripts
that add NPCs, dialogue, quests, shops and encounters players meet in The World. Scripts run on the
server only; players' games never receive code, only descriptions of what to show, which they draw
with the game's own machinery.

## Principles

- **Server-side only.** Scripts run in the dedicated server's processes: the hub for towns and the
  session as a whole, each instance for the field or dungeon room it runs. Players' games get
  messages ("a character with this body stands here", "show this line", "offer these choices"),
  never script text or bytecode, as shared looks hand over recipes rather than files
  (docs/online.md: shared looks).
- **The server decides.** As combat, loot and HP already are on a dedicated server (approach A),
  what a script gives, takes and records is decided there. A player's save is theirs and can be
  edited, so lasting quest state lives in the server's own storage, not in items alone.
- **Sandboxed.** A script can only call the API below: no files, no network, no processes, no
  loading of other code. Each call is time- and memory-limited, and an error ends that call with a
  line in the log, never the server.
- **Apart from the story.** Scripts have flags of their own and never touch the game's story
  flags, which members follow from their leader or instance (docs/online.md: the story together).
- **Only what every player has.** Bodies, NPC models, items, text: the game's own data (every
  player has the same, the content fingerprint says so). Assets of a server's own come later,
  through the shared looks pipeline.

## The language: Lua 5.5

Small (the interpreter is about 300 KB), MIT-licensed, made for embedding, and the usual choice for
game servers. It sandboxes well: the libraries that reach outside (`io`, `os`, `debug`, `package`,
`require`, `load` of binary chunks) aren't opened; an instruction hook (`lua_sethook`) bounds each
call; Lua's allocator hook caps its memory. QuickJS would do as well; Python is too large and too
hard to confine. Lua's source is built into the server (the `third_party/lua` submodule).

## Where it runs

`server-content/` beside the server (or `--content DIR`): `*.lua` files, loaded in name order into
one state per process. The hub's state runs town and session scripts; each instance's runs those
for its field or room (a script asks which it is: `server.role()`, `server.place()`). `reload`
at the server's console loads them all again: NPCs a script made
are removed first, the per-player storage kept.

## The API

Scripts register functions for events with `on(event, fn)` (any number per event, run in the
order registered, each its own call) and call actions. Callbacks run on the server's game thread
between frames, each within its budget.

**Events**

| Event | When |
|---|---|
| `on("load", fn())` | the scripts were (re)loaded |
| `on("join", fn(player))`, `on("leave", ...)` | a player joined or left the session |
| `on("enter", fn(player, place))` | a player arrived in a town, field or dungeon room |
| `npc.on_talk(player)` | a player used the action button on a script NPC |
| `on("chat", fn(player, line))` | a chat line starting with `/` (commands) |
| `on("kill", ...)`, `on("item", ...)` | an enemy died, an item was used (instances) |
| `every(seconds, fn)`, `cancel(id)` | a timer, and stopping it |

**Actions**

| Action | What |
|---|---|
| `spawn_npc{ body=, name=, town=, pos=, facing=, anim=, look= }` | a character from the game data (a body file, `cbu1body`, `administrator`, or a shopkeeper, `ctr1` to `ctr4`) in a town; returns its handle (`:move_to`, `:face`, `:anim`, `:position`, `:remove`) |
| `npc:say(player, text)` | a line in the game's message window, as an NPC's |
| `npc:ask(player, text, choices, fn)` | the game's own question (the window party invitations use); `fn(choice)` |
| `player:give_item(cat, id, n)`, `:take_item`, `:has_item`, `:item_count` | items, checked against the game's tables (`net_valid.cpp`) |
| `npc:open_shop(player, kind, list)` | the game's vendor menu on that NPC, with the script's stock (the game's prices) |
| `player:warp(area, floor, room)` | to an event area's field or dungeon (as the Warp window) |
| `spawn_enemy{ kind=, pos= }` | an enemy in an instance's field (the instance simulates it) |
| `player.data` | a table kept per player by the server (keyed by character name for now), saved as JSON |
| `post_bbs(thread, title, text)`, `send_mail(player, subject, text)` | the board and mail online already has |
| `log(text)` | the server's log |

Text is the game's: printable ASCII; the server wraps lines to the windows' widths and refuses
what can't be shown.

```lua
-- server-content/elder.lua: a quest giver in Mac Anu
local elder = spawn_npc{ body = "cbu4body", name = "Old Wiseman", town = 0, pos = {120, 5600, 0} }

function elder.on_talk(p)
  if not p.data.relic then
    elder:ask(p, "Bring me a Sea Pearl?", {"Yes", "No"}, function(c)
      if c == 1 then p.data.relic = "asked" end
    end)
  elseif p.data.relic == "asked" and p:has_item(15, 120) then
    p:take_item(15, 120)
    p:give_item(3, 12, 1)
    p.data.relic = "done"
    elder:say(p, "Thank you, traveller.")
  else
    elder:say(p, "The sea keeps its secrets.")
  end
end
```

## On the mmo server

The from-scratch mmo server (`mmo/`, docs/mmo-server.md 7h) runs the same API from its own
`server-content` (`--content DIR`), with players' games unchanged. Where it differs:

- **One server runs every place**, so `server.role()` is `"own"`, and places have numbers.
  `on("place", fn(place))` fires once a field or floor it runs knows its enemy kinds;
  `server.places()` lists them; `server.enemy_kinds(place)` and `spawn_enemy{ place = p, kind =,
  pos = }` take a place (its table or its `id`); `on("kill", fn(kind, player, pos, place))`. An
  `enter` place carries `id` when the server runs it. There's no instance's `server.place()`.
- **`player.data` is the character's** (id `account_<key>`, the key of its slot) when the server keeps
  characters, and `on("join")` waits until one is chosen and its name is known; by the character's
  name otherwise. From
  mmo-server 9b it's a row of the server's database (`<data>/mmo.db`, table `script_data`), not
  `<data>/players/<id>.json` (those files are taken in once).
- **`player.name`** is their character's name, as the other players see it.
- **Gifts** in a field the server runs count as a source for its bag check, so they stay.
- **Story reads** (read only): `player:story()` (`volume`, `clears`, `completed`),
  `player:event_done(group)`, `event_bit(group, bit)`, `event_status(id)`, `keyword_known(id)`,
  `key_item(id)`, from the server's own copy of their story; nil before it has one.
- NPC looks: `looks/NAME.look` in place of `looks/NAME.ccs`, made beforehand with
  `imoq --npc-look looks/NAME.ccs looks/NAME.look` (the mmo server can't build a look's
  recipe from the game's data); the rest as here.
- **Classes**: `player:class()` (`"Twin Blade"`, `"Blademaster"`, `"Heavy Blade"`, `"Heavy Axeman"`,
  `"Long Arm"`, `"Wavemaster"`) and `player:level()`, nil before their game has said.
  `player:set_class(class, fn(ok, why, slots, player))` has their game change it, in a town, by
  entering the town again. Their weapon goes into their bag, and so does armour over the new
  class's weight (the equip menu's rule: Wavemaster light, Twin Blade and Long Arm medium, the
  others any). What goes on instead is the best usable piece in the bag, else the game's first
  (the game has no empty slots). The game checks the bag first and changes all or nothing: `why`
  is `"bag"` (`slots`: how many more to free), `"same"`, `"place"` (not in a town) or `"busy"` (a
  trade, or another change waiting). With `{ cost = items }` before `fn`, the game takes those with
  the change (`why` `"missing"` without them). The example, `examples/server-content/class_change.lua`,
  is a whole NPC: copy it into `server-content`.
- **Conversations wait** (2026-12-22): the host's calls into scripts (`on_talk`, handlers, answers)
  each run in a coroutine, so `ask`, `exchange` and `set_class` without a function wait for the
  answer and return it. The instruction budget starts again with each answer.
- **Choices**: 1 to 24, each its text or `{ text, enabled = false }` (grey). The game shows seven rows,
  or six and "More..." (`port/game/net_dialogue.cpp`). The server takes an answer that names a
  grey row, or none that there is, as backing out.
- **`player:exchange{ take =, give = }`** (`kExchange`): up to 8 items each way, all or nothing, checked
  and made by the player's game (`net_presence.cpp`: `server_exchanges`). Its answer comes before
  its next `kInventory`, so the server credits the bag check and the story's key items with it.
- **Items by name**: wherever an item goes, `"Health Drink"` in place of its category and id;
  `server.item(name)`, `server.item_name(category, id)`. Six names are two items' and are refused.
- `server.time()`: seconds since 1970, for waits that outlast a restart.
- Not built: `warp`, `post_bbs`/`send_mail`, `on("chat")`, `on("item")`.

## Players' games

- **Script NPCs** are drawn as other players' town avatars are (`net_presence.cpp`): a body file
  or an NPC entry's, its walk, run and idle animations, a name tag; spawned, moved and removed by
  the server's messages, interpolated as avatars are.
- **Talking**: Kite's action button on a script NPC sends a talk message; the server's replies
  (lines, questions, shops) show in the game's own windows, as party invitations and the story's
  questions do online.
- **Messages** (channel 1, reliable): `kNpc` (spawn or update: id, body or NPC entry, name, place,
  position, facing, animation), `kNpcGone`, `kTalk` (player to server), `kSay`, `kAsk`, `kAnswer`,
  `kShop`. A new online build; games without them see no script NPCs.

## Server-side saves

Once the server has storage of its own (milestone 4), the same storage can hold players' saves, so
a server can play only with characters it has kept: a player's save edited at home has no effect
there.

*Built, a first version*, in the removed server (`--server-saves`; online build 6;
`port/game/net_saves.cpp`, the transport and store in `port/net/online.cpp`). `imoq_mmo` keeps
characters unless told not to (`no-keep`), in `<data>/mmo.db`, with accounts of 8 characters and
linked devices: [mmo-admins.md](mmo-admins.md#characters-saves-and-backups). As first built:

- **Accounts.** A server that keeps characters makes an id once (`<data>/characters/server-id`)
  and sends it in `kServer` (flag `kServerKeeps`). The player's game makes a random key for that
  id the first time and keeps it in `server-keys.txt` beside the game (in the game's folder), and
  sends it (`kAccount`). Keys are per server, so a server learns no key that works on another.
- **The first time**, the server has none (`kCharNew`): logging into The World, the game sends the
  card's save (`kCharacterUp`, the four volumes' slot in the file's layout, 0x8D84 bytes, then its
  extension, in parts of 1000; a character kept before the four volumes is Infection's 0x8530 bytes,
  and still loads, as an earlier volume's save does). The server
  checks it (`PC_CharacterCheck`: items the game has, 1 to 99 of each and key items to 99; levels
  1 to 99; GP to 9,999,999; Kite's equipment) and keeps it as
  `<data>/characters/<hash of the key>.sav` (the key inside, checked on reading), or refuses it,
  and the player's game says why and leaves the session.
- **After that**, the server sends the character it keeps when they join (`kCharKept`); logging
  into The World loads it in place of the card's (as the title's Continue loads a save; quick-start
  too, and the login waits up to ten seconds for it). The card's save is kept aside and put back
  at the desktop.
- **Saving** in The World from the save screen (sdmng.cpp) writes the file the player picks on the
  memory card, asking before it overwrites one, and sends the save to the server. The server's copy is
  still the one played there; the card's loads offline like any other save. An autosave and the F5 save,
  which overwrite without asking, go to the server alone. The server checks it as above, and that it's the same
  character (the player's name), keeps it and says so (`kCharSaved`: "Saved on the server."), or
  refuses it (`kCharRefused`, with the reason). With the server gone, the save screen saves to the card
  only, and says so.
- A player who joins while already in The World with their own save is told to log out and in
  again, and leaves the session.
- Tested: a player's first join (the card's character taken and kept), the card then edited (50
  Antidotes) and the player joining again (playing the server's 9, a script NPC seeing 9), a save
  in The World kept by the server and the card unchanged, and a new player's card with 150 of an
  item refused.

Not in that version (the sketch below): the server following what changes a character as it
happens, so a save is judged against what the server gave rather than only the game's ranges (a
modified game could still save in-range values it never earned), and characters kept by account
rather than by key file (`imoq_mmo` has accounts). The sketch:

- **The server keeps the character.** On a player's first join the server takes their save (the
  game's memory card file, in the PS2's layout: `PC_SaveDataUnpack`'s) as their character on that
  server, checked (`net_valid.cpp`'s tables: items, equipment, levels in range) and stored by
  account. From then on it sends that save back when they join and the player's game loads it in
  place of their own card's (as `--quick-start` loads a card file), and the server's copy is what
  counts.
- **The server writes it.** What changes a character is already the server's to decide on a
  dedicated server (combat, loot, trades, scripts' items): the server applies the same changes to
  its copy as they happen, and the player's game saving (a save point) sends its save, which the
  server compares with its own and refuses where it differs (an item it never gave).
- **Accounts.** A save is a player's on that server by a key their game keeps (a secret made at
  first join, in a file beside the game, sent with each join): no passwords to start with.
- **Local play stays local.** The memory card changes only when the player saves to it from the save
  screen: a server's character lives on the server, and the card's copy never goes back over it.
- **What it costs**: the server has to follow everything that changes a save (items, money,
  experience, keywords, story flags, the many places the game writes them), or reject what it
  can't account for. A first version could keep the server's copy authoritative for items,
  money and levels only, and take the rest from the player's game.

## Limits and open questions

- A player's save is their own unless the server keeps characters (`imoq_mmo` does, unless
  `no-keep`), and even then a save is checked only against the game's ranges: anything that must not
  be faked belongs in `player.data`.
- Script NPCs in towns need the hub to keep a town scene loaded; the server's own refresh ("work
  without a Kite", docs/server.md) is on the same path.
- Field encounters run on instances only (they simulate the field); a player-hosted session has
  no scripts.
- Story events and cutscenes of a server's own are out of scope at first (the event scripts are
  the game's bytecode, shared by every player).

## Milestones

1. **The Lua host.** Lua built into the server, a sandboxed state per process loading
   `server-content/*.lua`, `/reload`, the budget and memory cap, errors logged, `log`, `on_load`,
   `every`, `server.role()`; a self test of the sandbox (`--scripts-selftest`).
   *Built* (`port/net/scripts.cpp`; Lua from the `third_party/lua` submodule, `IMOQ_HAVE_LUA`).
   A dedicated server loads `server-content/*.lua` (`--content DIR`, passed on to its instances)
   in name order into one state, run on the game thread's frames (`PC_NetFrame`). The sandbox:
   Lua's base (less `dofile`, `loadfile`, `collectgarbage`, `require`; `load` text only, from a
   string), string (less `dump`), table, math, utf8 and coroutine. Each call has an instruction
   budget (20 million, `IMOQ_SCRIPT_BUDGET`, checked every 1000) and the state a memory cap (64 MB,
   `IMOQ_SCRIPT_MEMORY`, its allocator refusing past it); an error, the budget or the cap ends
   only that call, logged with its place, and a timer that runs out of budget twice in a row is
   cancelled. Functions: `log`/`print`, `on(event, fn)` (`"load"` so far), `every(seconds, fn)`,
   `cancel(id)`, `server.role()` ("own", "hub", "instance"), `server.time()`. The console (a hub's
   or a lone server's standard input, not an instance's): `reload`, `lua CODE` (an expression's
   values are logged), `help`. A reload starts a new state. `--scripts-selftest`: 16 checks (what
   scripts can't reach, binary chunks refused, an endless loop and a memory bomb stopped and the
   state still usable, handlers and timers after another's error, cancel, console lines, reloads),
   passing on Linux and Windows. Tested on a server and on a hub with an instance (each its own
   role). A hub's reload doesn't reach its instances yet.
2. **Script NPCs in towns**: spawn, move and remove, drawn by players' games.
   *Built.* `spawn_npc{ body = 0-17, "cbu4body", "administrator" or "ctr1" to "ctr4", name, town = 0-4, pos = {x, y, z}, facing =
   degrees, anim = "idle" | "walk" | "run" }` (a hub's or a lone server's: an instance runs a
   field) returns a handle (its `id` and `name`; its methods locked) with `:move_to(pos [, speed or
   "walk" | "run"])` (from where it is now; 150 and 400 units a second), `:face(degrees)`,
   `:anim(name)`, `:position()` and `:remove()`; at most 64. Bodies only for now (NPC table entries
   later). `kNpc` (presence channel, reliable) carries each one's motion, not its position: where
   it was, where it heads, how fast, its facing standing; every player's game moves it along that
   (online.cpp `npc_now`: facing `atan2(dx, -dy)` as fellow.cpp's, walking or running by speed), so
   a moving NPC costs a message per change, not a stream. Newcomers get them after `kServer` (a
   player takes them from a server only); a reload clears them (flag 2) before the scripts make
   their own again. Players' games take them as town avatars (`imoq_script_npcs`, peers from
   `IMOQ_NPC_PEER_BASE`, so nothing takes them for players): body, animations, name tag, no gate
   warp. Avatar slots `IMOQ_AVATAR_SLOTS` (15 players, then 8 or more NPCs), appearance's looks the same and party members after.
   Tested: a server's script putting a standing NPC and a patrolling one by Mac Anu's Chaos Gate,
   a player joining seeing both, the patrol walking its route.
   `administrator` is the game's own (the operator who turns players back in Vol. 1: `CTR1.CCS`, Mac
   Anu's shopkeeper); `ctr1` to `ctr4` are the towns' shopkeepers. They have no walk: one that moves
   slides. They take no `look`. Games older than 2026-12-19 show Kite's body in their place.
3. **Dialogue**: talk events, lines, questions.
   *Built.* Script NPCs are in the action button's object list (`ccEntryCmnd`: town NPCs' own code
   adds them, which avatars skip); the button on one (gamectrl.cpp: `PC_ScriptNpcTalk`) sends
   `kTalk` to its server instead of opening the game's talk menu. The server answers only a player
   in the NPC's town within 400 units of it (where their game last said they were), then calls the
   handle's `on_talk(player)` and every `on("talk", fn(player, npc))`; a player is a handle (`peer`,
   `name`; its metatable locked, so say and ask take only one they were given). `npc:say(player,
   text)` and `npc:ask(player, text, {choices}, fn)` (printable ASCII and line breaks, 600
   characters; 1 to 3 choices of 15) send `kDialog` to that player; `fn(choice, player)` runs on
   their `kDialogAnswer` (only theirs, once; choice from 1, 0 backed out). The player's game shows
   them in the party menu's question (menu.cpp: PartyMenu, as invitations and trades;
   `port/game/net_dialogue.cpp`): "Name: text" wrapped to 30 columns, three lines a page, a Next
   row on pages with more, the choices (or OK) on the last; each page its own question, the menu
   closing after it with nothing to say (a patch to PartyMenu's outcome step). `IMOQ_LOG_NPC=1`
   logs whether script NPCs can be talked to. Tested: a player walking up to a server's NPC by Mac
   Anu's Chaos Gate, reading its two-page line and answering its question, the script's callback
   running with the choice.
4. **Items, shops and storage**: `give_item` and its kin, `open_shop`, `player.data`.
   *Built.* Players' games report what Kite carries to their servers (`kInventory`: category, id,
   count, at most once a second and only when it changes); the server keeps it per player.
   `player:give_item(category, id[, n])` sends `kGiveItem` (the game adds it and says "Received
   ... xN." in the chat log); `player:take_item(...)` is true, and sends `kTakeItem`, only if they
   carry that many as their game last said (the game takes at most what it has);
   `player:has_item(...)` and `player:item_count(category, id)` (nil before their game has said)
   read it. Items are checked against the game's tables (`PC_NetItemValid`: categories 0-9
   equipment, 10-15 items), counts 1 to 99. `npc:open_shop(player, "item" | "equipment" | "magic",
   {{category, id}, ...})` (1 to 24) sends `kShop`; the player's game opens the vendor menu (0x18)
   on that NPC the next time Kite is free (gamectrl.cpp: `PC_ShopMenuRequest`), the NPC's type made
   the kind's shop while it's open, and BuyMenu takes the script's stock in place of the town's
   (`PC_ShopList`), at the game's prices; Talk in it goes back (there's no vendor greeting), Sell is
   the game's own. Buying is still the player's game's (GP and items in their save) until
   server-side saves. `player.data` is a table per character name, loaded from
   `<data>/players/<name>.json` the first time a script sees them (`--data DIR`, default
   `server-data` beside the game; a name's other characters escaped in the file name) and saved
   every 30 seconds and when the scripts stop or reload (written aside, then moved over); strings,
   numbers, booleans and tables of them, 16 deep, 256 KB, what can't be kept logged and left out.
   Only a hub or a server on its own keeps it (an instance's scripts' copy is in memory). Two
   players with one character name share it until server-side saves give players identities.
   Tested: `--scripts-selftest` (45 checks), and a server's merchant by Mac Anu's Chaos Gate
   giving a player two Antidotes, asking a question and opening an equipment shop of three items
   on "Browse", its visits counted in `player.data` across server restarts.
   Then a detour: **server-side saves** (above), on the same storage.
5. **Instances**: field and room events, `spawn_enemy`, `on_kill`.
   *Built.* Every server's scripts get `on("join", fn(player))` (a player's first look, with their
   character's name), `on("leave", fn(player))` (their `player.data` saved then) and
   `on("enter", fn(player, place))` when a player's game says it's somewhere new (an instance hears
   only of arrivals at its own place). A place is `{ kind = "town" | "field" | "dungeon", area,
   town (towns), zone (fields and dungeons: the keywords' seed, an event field's -number), floor,
   block (dungeons), server }`. An instance's `server.place()` is the place the hub gave it (nil
   elsewhere), and `on("place", fn(place))` runs when it gets one. `server.enemy_kinds()` lists the
   enemy kinds its place has loaded (`enemyTbl` indexes; empty until its scene is up: ask in
   `enter`), the only ones `spawn_enemy{ kind = N, pos = {x, y, z} }` can make (set on the ground
   there, 64 a place, an error for others; only an instance's, at its place); the instance
   simulates them like its field's own and players' games mirror them the same way.
   `on("kill", fn(kind, player or nil, pos))` runs when an enemy dies on the instance (the player
   is the last to hit it, if a player's proxy). `player:position()` gives x, y, z where their game
   last said. A dedicated server no longer runs the hotbar (it crashed on an enemy being made).
   Tested: `--scripts-selftest` (53 checks); a hub with instances and a player warping to area 17,
   the instance's script hearing its place and the player's arrival and making two Razine beside
   them, which went for the player's proxy. Not yet seen live: a kill through `on("kill")` and the
   client mirroring a script's enemy, since the only test save is in event 14 on area 17, where
   the player's game was sent none of the instance's enemies (its own included).
6. **Assets of a server's own** through the shared looks pipeline.
   *Built.* `spawn_npc{ ..., look = "name" }` dresses the NPC in `<content>/looks/name.ccs`: a body
   file as a mod would have it, on the NPC's body (models, textures and palettes edited, the
   shared looks' rules: `assets::looks::body_look`), at most 24 looks of 4 MB a server, a name of
   letters, digits, `-` and `_`. The server offers each as a shared look of a new kind (`kNpcLook`
   on channel 2: the body, then the body look's recipe); `kNpc` carries which look an NPC wears.
   A player's game fetches a look when one of its avatars needs it, rebuilds it on its own base
   data as a player's body look is, and makes the NPC again with it; until then, and with
   `--looks receive` off, the NPC wears its body's own. Nothing is a script or code: a look is
   replaced vertex positions, colours and pixels on the game's own file. A reload takes the looks
   back with the NPCs. Also fixed: a script NPC's avatar asked the shared looks for its look by
   its NPC peer number cut to 8 bits, so it could have worn a player's look. Tested: a server's
   two Old Wisemen, one with a recoloured texture, a joining player's game fetching that look (30
   KB), building it and showing that NPC with it; a look on the wrong body and a missing one
   refused (`--scripts-selftest`, 54 checks; `--looks-selftest`, 420).
