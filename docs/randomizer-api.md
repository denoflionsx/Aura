# Aura randomizer API: draft spec

**Status:** draft 6, 2026-12-23. [All five phases](#phases) are built, for hosted sessions. Tokens for dedicated servers
are still a plan. Names, numbers and message shapes can still change.

This API lets an outside program, such as an Archipelago client, follow a player's progress in Aura and change
what they have. The program connects to Aura's server (`imoq_mmo`) over a WebSocket and talks JSON.

The first user is [Archipelago-Infection](https://github.com/isaiahfuller/Archipelago-Infection), whose client
reads and writes PlayStation 2 memory through PCSX2's PINE. With this API it would keep its world, options, logic,
location IDs and Archipelago connection. Only its game layer (`DotHackInterface.py`) needs a second version.

## Goals

- Everything that client reads or writes today has a named equivalent (see [Mapping](#mapping-from-archipelago-infection)).
- No memory addresses, and no polling: full state on connecting, then changes.
- A lost connection, a restart or an older save never loses or doubles an item.
- Works the same on a hosted session, alone or in a party, and on a dedicated server.

**Not goals:** running a world without an outside client, or general remote control of the game.

## Terms

- **Client:** the outside program.
- **Player:** the person whose save the client works with. A client has exactly one.
- **Binding:** the link between a save and one randomizer seed. It is kept in the save.
- **Event group and step:** Aura's own numbers for story progress. Defeating Skeith is group 31, step 0.

## Turning it on

| Where | Setting | Default |
|---|---|---|
| `imoq.ini` (hosting) | `randomizer-api = on`, or a port number | off |
| `imoq_mmo` | `--randomizer-api PORT`, `--randomizer-bind IPv4` | off, 127.0.0.1 |

A dedicated server doesn't turn it on yet, whatever its options say: it needs the tokens below first.

- The proposed port is 47271 (TCP), at `ws://127.0.0.1:47271/randomizer`.
- If the port is taken, the server logs it and runs without the API.
- Hosting starts a server on the player's PC, and the game passes the setting to it. To play alone, host and play
  there by yourself; `lobby = none` in `imoq.ini` keeps the session off the public list. Play offline has no server,
  so the API isn't there.
- A browser or phone player can use it only through a dedicated server, because neither runs a server of its own.

## Security

A web page can open a WebSocket to a program on the visitor's own PC, so listening on 127.0.0.1 isn't enough
protection by itself.

1. Refuse any request with an `Origin` header. Browsers always send one; Python's `websockets`, which Archipelago
   uses, doesn't unless asked.
2. Refuse a `Host` that isn't a loopback name or address, unless the owner set another bind address.
3. On a server that isn't the player's own, require a **token**. The game shows it in PC Settings; it belongs to one
   character and the player can replace it. It goes in `hello`, never in the URL, and is never logged.
4. Beyond this PC, require `wss://` through the owner's proxy, as for browser players.
5. The game asks the player before a save is bound (see [Binding](#binding)).

**The client can give its player any item.** A dedicated server's owner must turn the API on knowingly, and the
admin docs must say so.

## Connection

- One JSON object per text message, 64 KB at most (a late Vol. 4 save's `state` is about 7 KB). Ping and pong are
  WebSocket's own.
- Every message has a `type`. A client message may have an `id` (integer); replies to it carry `re` with that number.
- Both sides ignore fields and types they don't know. New optional fields don't change the API number; anything that
  breaks a client does.
- One client per player. A new one's `hello` replaces the old one, which closes with code 4001.
- `hello` comes first, within 20 seconds. One that isn't understood is answered with an error and closed with 1008.
- `client`, `world`, `seed` and `slot` are 1 to 64 bytes each, in UTF-8.
- `welcome` can take two seconds, while the server asks the player's game which save is in play.

```text
client                          server
  hello                 ->
                        <-      welcome
  bind (first time)     ->
                        <-      bound      (the player said yes)
                        <-      state
  rules                 ->
  give                  ->
                        <-      given
                        <-      changed ... for as long as it runs
```

### `hello` and `welcome`

```json
{"type": "hello", "api": 1, "client": "Archipelago-Infection 0.2.0",
 "world": ".hack//IMOQ", "seed": "48213377", "slot": "Kite", "token": null}
```

```json
{"type": "welcome", "api": 1, "aura": "2026-12-22",
 "save": {"status": "unbound", "character": "Kite", "volume": 1},
 "features": ["state", "give", "message", "rules", "shops", "trades"]}
```

Today `features` is `["state", "give", "message", "rules", "shops", "trades", "members"]`. `give` includes
`start.abilities`, `rules` includes `start.skip`, and `members` is `start.members`.

`features` lists what this build supports, so a client can say what is missing instead of failing halfway.

`save.status` is one of:

| Status | Meaning |
|---|---|
| `none` | no save in play yet (the player hasn't chosen The World); a `save` message follows when there is |
| `unbound` | a save that belongs to no seed |
| `bound` | bound to this `world`, `seed` and `slot`; `state` follows at once |
| `other` | bound to another seed: nothing is reported or changed |

When any of this changes, or the player logs in with another save, the server sends
`{"type": "save", "save": {...}}`. For a bound save, `state` follows.

### Binding

```json
{"type": "bind", "id": 1, "start": {
  "skip": [[2, [0, 1, 2, 62, 63]], [11, [0, 1, 2, 3, 4, 5, 6, 7]]],
  "abilities": ["data_drain"],
  "members": [{"member": "mia", "level": 1, "gear": {"head": 0, "body": 40, "arms": 40, "legs": 40, "weapon": 0}}]
}}
```

1. The game asks the player: *Play this save with Archipelago-Infection? This is for good.* A refusal answers with
   error `declined`. It asks on the desktop as they choose The World, before the story's first scene, where it waits
   for the program if it isn't connected yet. A player who goes on without it is asked in a town instead, once Kite
   is free there.
2. `start` is applied once, with the binding, and never again.
3. The server answers `{"type": "bound", "re": 1}` and then sends `state`.

`skip` marks story steps as done without playing them or giving what they would give: each entry is an event group and
its steps, numbered as in `events`. Everything in `start` is optional. If any of it is wrong, the player isn't asked and
nothing is bound.

`members` is for the world's Equal Start option. Each entry names a party member, once:

- `level` is 1 to 99. The stats are what the game's own growth gives at that level, and EXP starts at 0. Helba's HP and SP
  stay high even at level 1.
- `gear` has `head`, `body`, `arms`, `legs` and `weapon`, each a number in the game's table for that part. A weapon's is in
  the table of the member's class. What they wore before is gone.
- Anything left out stays as it is.
- When the story moves on to the next volume, the game sets every member who hasn't joined in the story to that volume's
  own level and gear, so this is lost for them.

`state` comes twice when the save is bound on the desktop: at once, with `place.area` as `desktop`, and again as Kite
logs in.

Until a build does what `start` asks for, it refuses the whole `bind` with `unsupported`: a binding made without it
couldn't be put right later.

On a hosted session the binding is in the player's save, so it lasts only if they save the game. A save from before
it is `unbound` again.

A binding can't be undone in that save. Playing without the randomizer means using another save.

## State

`state` is sent after binding, on each connection and whenever a save is loaded. It is always complete.

```json
{"type": "state",
 "applied": 12,
 "place": {"area": "town", "server": "delta"},
 "kite": {"level": 9, "class": "Twin Blade", "gp": 4210, "infection": 14},
 "counters": {"areas": 6, "portals": 31, "fields_cleared": 2, "dungeons_cleared": 3,
              "chests": 24, "breakables": 57, "symbols": 4, "statues": 3, "data_drains": 8},
 "events": {"14": [0, 1, 10]},
 "kills": {"0": 4, "1": 2},
 "areas_received": {"delta": [14, 15], "theta": []},
 "key_items": {"12": 1},
 "bought": ["MAWS1"],
 "traded": []}
```

`changed` has the same fields, but only those that changed, each with its **new value** and not a difference. Within
`events`, `kills` and `key_items` only the changed entries are sent; an entry that is gone is `null`. Other lists
are sent whole.

```json
{"type": "changed", "counters": {"chests": 25}, "events": {"31": [0]}}
```

| Field | Meaning |
|---|---|
| `applied` | how many of the client's gifts this save has (see [Giving](#giving)) |
| `place.area` | `desktop`, `town`, `field`, `dungeon` or `none`; `place.server` is there in a town, field or dungeon |
| `counters` | counted from the binding on, and not while paused by `rules`; the save's own totals aren't touched |
| `events` | each event group's flags that are set: a step's number, 62 for the whole group done, 63 for closed. A group's 63rd step and those after it are numbered from 64. Groups with none are left out |
| `kills` | kills by monster number, for those above 0 |
| `areas_received` | areas on each server's Word List, by area number, hidden ones included |
| `bought`, `traded` | the client's own shop and trade entries the player has taken |

- **Timing:** changes are sent within half a second, `key_items` within about five. Several may come together.
- **Older saves:** loading one sends `state` with lower numbers. The client keeps what it already told Archipelago, and
  gives again from `applied`.
- **Parties:** the leader's story steps count for a member who is at the same point of the story. One who borrows the
  leader's story keeps their own as it was, and `events` shows their own. Each player's client sees only its own player.

## Rules

What the world locks. The client sends the whole set whenever it changes; it replaces the last one.

```json
{"type": "rules", "id": 7,
 "open": {"servers": ["delta"], "members": ["mia", "black_rose"], "areas": [14, 15], "ryu_books": [1]},
 "counters_paused": ["portals", "fields_cleared", "dungeons_cleared"],
 "class": "Twin Blade",
 "read_mail": true,
 "keep": [{"key_item": 12, "count": 1}]}
```

| Field | Effect |
|---|---|
| `open.servers` | exactly these can be chosen at the Chaos Gate |
| `open.members` | exactly these can be invited, whether or not the story gave their address |
| `open.areas` | areas received but not listed here are hidden on the Word List; listing one doesn't give it. The player can still go to one by picking keywords they know |
| `open.ryu_books` | exactly these (1 to 8) are among the key items and can be read; `state`'s `key_items` still has the ones the save itself has |
| `counters_paused` | these don't count for now |
| `class` | Kite's class. The change waits until he is free in a town and has room in his bag for the weapon he puts away, and for armor the new class can't wear |
| `read_mail` | mail is marked as read a few seconds after it comes, or once Kite is in The World |
| `keep` | a key item is topped up to this count within a few seconds when it falls below; `count` is 1 if left out |

- A part left out of `open` leaves that to the game, and so does `class`. An empty list opens nothing.
- **Names:** servers are `delta`, `theta`, `lambda`, `sigma` and `omega`. Members are `mia`, `orca`, `marlo`, `sanjuro`,
  `nuke_usagimaru`, `balmung`, `moonstone`, `piros`, `wiseman`, `elk`, `natsume`, `rachel`, `gardenia`,
  `terajima_ryoko`, `black_rose`, `mistral` and `helba`. Classes and counters are named as in `state`.
- Good rules get no answer. If anything in them is wrong, the answer is an `error` and the last rules stay.
- The server sends a connected client's last rules again when the player loads another save of the same seed.
- **Rules are kept in the save.** They hold while the client is away, so closing it doesn't unlock anything.
- **Rules limit the player's choices, not the story.** The save's own record of servers and members isn't changed, a
  scene can still move Kite or bring in a member, and the story's conditions read the unlocked record. This differs
  from the PINE client, which clears the real flags.
- A lock never strands a player: a server or member already in use stays until they leave.

## Giving

Gifts are one numbered list for the whole seed, in the order Archipelago sent them.

```json
{"type": "give", "id": 8, "first": 12, "gifts": [
  {"item": {"category": 10, "id": 0}, "count": 1, "to": "storage", "text": "Received Health Drink", "color": "#40E0E0"},
  {"key_item": 12, "count": 1},
  {"infection": -100},
  {"none": true, "text": "Received Theta Server"}
]}
```

| Gift | Effect |
|---|---|
| `item` | `category` and `id` from the game's tables, or `"name": "Health Drink"`; `to` is `storage` (default) or `bag` |
| `key_item` | adds to that key item's count |
| `area` | adds an area to its server's Word List and its three words |
| `infection` | changes Kite's infection by this much, never below 0 |
| `gp` | adds to Kite's GP |
| `ability` | `data_drain` |
| `none` | nothing by itself, such as an unlock sent in `rules`; it keeps the numbers in step |

- A gift has exactly one of these. `count` is 1 to 99 (1 when left out), `infection` -100 to 100, `gp` 1 to 9,999,999.
- `text` is shown when the gift arrives, in `color` (`#RRGGBB`). Without `text`, an item is named in the game's own
  words and the rest arrives silently.
- Kite can have 99 of a key item, 9,999,999 GP and 100% infection. What goes past that is lost.

1. `first` is the number of the first gift, counted from 0. Those the save has, or that wait already, are skipped.
2. A gap (`first` above the next number) is refused with `gap` and the number wanted. 4096 gifts can wait; more are
   refused with `busy`.
3. The game applies gifts in order at a calm moment, with no menu, scene or trade open, in a town, field or dungeon.
4. The count goes into the save together with the gift, so one can't be saved without the other.
5. The server then hears of it and counts it as a source, so its bag check doesn't take the item back.
6. The answer is `{"type": "given", "applied": 14}`, sent as the number goes up. If the save has them all already, it
   comes at once.
7. After connecting, and whenever `state` comes, give again from its `applied`: what hadn't arrived is forgotten.

A gift that doesn't fit yet holds up those after it: `{"type": "waiting", "gift": 14, "why": "storage_full"}` (or
`bag_full`), sent once. All of its `count` must fit, 99 of an item at most. The player is told too, and it arrives when
there is room.

An unknown item, or a gift that isn't understood, is an error for that gift only, with its number in `gift`. It still
counts and its `text` is shown, so a mistake in a world's data can't block a seed.

A member borrowing the party leader's story gets key items, areas and infection in their own story. Virus cores, Grunty
food and Ryu Books are of use at once.

## Messages

```json
{"type": "message", "text": "Sent Bursting Passed Over Aqua Field to Alice", "color": "#D8A0D8"}
```

One line in the game's chat window, cut to 200 characters. Two are shown a second and twenty can wait; more are dropped
with error `busy`. The save must be bound. A
gift's `text` is shown when the gift arrives, so it needs no message of its own.

## Shops and trades

The client puts entries of its own into shops and trade lists. Each has an `id` the client picks.

```json
{"type": "stock", "id": 9,
 "shops": [{"shop": "delta_weapon", "id": "MAWS1", "name": "AP Item", "text": "I wonder what's inside?", "price": 1450}],
 "trades": [{"trader": {"member": "mia"}, "id": "Mia1", "name": "AP Item", "value": 1450},
            {"trader": {"npc": 0}, "id": "Wing", "name": "AP Item", "value": 1450}]}
```

- Like `rules`, this is the whole list, it replaces the last one, and the save keeps it. They stay in the shops with
  the client closed. A new list shows once no menu is open.
- Buying one takes the GP and adds its `id` to `bought`. Trading adds it to `traded`. The entry then leaves the list
  for good. The player gets no item from it.
- An `id` that was taken isn't offered again, even when a later `stock` still lists it. Loading an older save brings back
  what was taken after it: `bought` and `traded` get shorter, and those entries are for sale again.
- `shop` is a server (`delta`, `theta`, ...) and a kind (`weapon`, `item`, `magic`).
- `trader` is a party member by name, or the number of a town NPC's trade list: 0 to 44, or 48 to 53. The NPCs that ask
  for fixed items in return have no such list.
- `value` is in GP: the trader takes items worth that much at the game's usual rate for trades.
- Entries come after the shop's own. In a trade list they come after the trader's own, or among them.
- A player buys or trades for one entry at a time, and needs no free space in their bag.

| Limit | |
|---|---|
| Entries in all | 256, and 8,000 bytes with their texts (the same text counts once) |
| In one shop | 20 |
| For one trader | 6 |
| `id` | 1 to 32 bytes. Not twice in `shops`, nor twice in `trades`; the same one may be in both. |
| `name` | 16 letters |
| `text` | 120 letters, which the game breaks into three lines |
| `price`, `value` | 1 to 9,999,999 |

Names and texts are in the game's own letters: a letter outside ASCII shows as `?`, and `#` as a space. A list with
anything wrong in it is refused whole, and the last one stays.

This replaces rewriting five key items' names and prices, and working out purchases from Kite's GP and the menu cursor.

## Errors

`{"type": "error", "re": 8, "code": "gap", "want": 12, "message": "..."}`

| Code | Meaning |
|---|---|
| `bad_message` | not understood; `message` says which field |
| `api` | this server doesn't speak that API number |
| `token` | missing or wrong; the connection closes |
| `no_save`, `not_bound`, `other_save` | nothing to act on now |
| `declined` | the player refused the binding |
| `gap` | gifts are missing before `first`; `want` is the number to give from |
| `unknown` | no such item, server, member, shop or event |
| `busy` | too many at once; try again shortly |
| `unsupported` | this build doesn't do that yet (see `features`) |

## Mapping from Archipelago-Infection

Read from its `main` branch on 2026-12-22. Its save addresses match Aura's own save layout, so its numbers carry over.

| Client code | Today | With the API |
|---|---|---|
| `get_ingame_status` | game state and overlay | `save.status`, `place` |
| `check_locations`, events and goals | flag bits | `events` ([table](#its-events)) |
| `stat_check` | nine counters and Kite's level | `counters`, `kite.level` |
| `stat_check` without the Ryu Book | writes the real counter to 0 | `counters_paused` |
| Monster hunt | kill counts | `kills`; the number is `address - 0xA46287` |
| `scan_word_list` | Word List order, status byte | `areas_received`, `open.areas` (its `address` is the area number) |
| `scan_server`, `scan_party_member` | flags rewritten each pass | `open.servers`, `open.members` |
| `scan_ryu_books` | key item counts rewritten each pass | `open.ryu_books` |
| `scan_kite_class`, `scan_emails` | rewritten each pass | `class`, `read_mail` |
| `add_consumable`, `add_weapon`, `add_armor` | writes a storage slot | `item`; category is `value >> 16`, id is `value & 0xFFFF` |
| `add_key` | key item count | `key_item`; the number is `address - 0xA406CC` |
| `add_reset_rate` | infection minus 100 | `{"infection": -100}` |
| `LastItemIdx` | written over event group 0's flags | `applied` |
| `infection_initial_state` | flags set on every pass | `start.skip`, `start.abilities`, `keep` |
| `setup_equal_start` | party stats | `start.members` |
| `infection_show_message` | PS2 code patch | `text` on a gift, `message` |
| `setup_sanity`, `monitor_decrease` | shop memory, GP and cursor | `stock`, `bought` |
| `inject_ap_items` | trade memory | `stock`, `traded`; NPC number is `(address - 0xA40C64) / 64`, rounded down |

Counters: `AreasVisited` is `areas`, `PortalsOpened` is `portals`, `AllFieldPortalsOpened` is `fields_cleared`,
`AllDungeonPortalsOpened` is `dungeons_cleared`, `ChestsOpened` is `chests`, `BreakablesBroken` is `breakables`,
`SymbolsActivated` is `symbols`, `GottOpened` is `statues` and `TotalDataDrains` is `data_drains`.

### Its events

| Event | Group | Step | Event | Group | Step |
|---|---|---|---|---|---|
| `FirstDataBug` | 14 | 10 | `SkeithDefeated` | 31 | 0 |
| `LearnGateHacking` | 17 | 17 | `ParasiteDragonDefeated` | 62 | 4 |
| `SavedPiros` | 15 | 8 | `Stehony` | 50 | 8 |
| `BoardProtected` | 18 | 20 | `Jonue` | 51 | 8 |
| `BlackRoseDungeon` | 20 | 18 | `Zyan` | 52 | 8 |
| `ElkMiaFavorite` | 21 | 15 | `Albert` | 53 | 8 |
| `PirosDiary` | 22 | 29 | `Martina` | 54 | 8 |
| `MistralMeetUp` | 25 | 0 | `Sanjuro` | 58 | 8 |
| `Epitaph00` | 25 | 16 | `Gardenia` | 59 | 18 |
| `DescendentsOfFianna` | 28 | 0 | `Natsume` | 61 | 7 |
| `EpitaphQ` | 29 | 0 | `GracefulBook` | 60 | 8 |
| `MetMeg` | 30 | 0 |  |  |  |

An address and bit become a group and step like this: `n = address - 0xA44EC8`, group `n // 8`, step
`(n % 8) * 8 + bit`.

### What changes in its client

- `DotHackInterface.py` gets a second version behind the same calls. The PCSX2 one can stay beside it.
- Checks run when `state` or `changed` arrives, instead of every half second.
- Location and item IDs, options, rules and the Archipelago connection stay as they are.

## What Aura needs

| Part | Work |
|---|---|
| Server, `randomizer.rs` | **Built:** the listener, on a port apart from the players' WebSocket, the binding, `state` and `changed`. Needs tokens for dedicated servers. |
| Server's story copy | **Built:** events, Word Lists and key items are read from it. It takes in gifts and `skip` too. |
| Game to server | **Built:** one message (`kRandomizer`) for counters, kills, level, GP, infection and the binding; gifts, lines and rules go the other way. The stock goes to the game, and what was bought or traded for comes back. |
| Game, `port/game/randomizer.cpp` | **Built:** the reports, the question before binding, gifts, and the rules, which the menus ask where they read servers, members, the Word List and key items. Needs the token in PC Settings. |
| Save | **Built:** a section in the save extension with the binding, `applied`, the counter bases and the rules, one with the stock, and one with the `id`s taken from it. |
| Shops and trades | **Built:** the entries, in the game's own menus and in what UI mods read of them. |
| Docs | A page for client authors, plus settings in `docs/environment.md` and `docs/mmo-admins.md`. |

It belongs on the `online` branch, with the server.

## Phases

1. **Read only:** connection, security, binding, `state` and `changed`. Covers events, counters, level, monsters and
   Word List checks. Built for hosted sessions; tokens for dedicated servers are left.
2. **Giving:** `give`, `message` and `start.abilities`. Built for hosted sessions.
3. **Rules:** `rules` and `start.skip`. Built for hosted sessions. The world is playable from here, without Equal Start,
   Shopsanity and Tradesanity.
4. **Shops and trades:** `stock`. Built for hosted sessions.
5. **Equal Start:** `start.members`. Built for hosted sessions.

### Tests that decide a phase is done

- A request with an `Origin` header, a foreign `Host` or a wrong token is refused.
- The client is stopped while gifts arrive, then started again: each arrives once.
- The game is closed right after a gift and an older save is loaded: the gifts after that save come again, once each.
- A gift received inside a server's field stays in the bag.
- With the client closed, locked servers and members stay locked.
- Two players in a party, each with a client: neither sees or gets anything of the other's.
- A save bound to another seed is left alone.
- Vol. 1 is played from a new game to Skeith with a real Archipelago room and the author's client.

## Open questions

**For the author of Archipelago-Infection**

1. Is replacing the PINE layer acceptable, and should PCSX2 stay supported beside Aura?
2. Should locks stop only the player's choices, as written here, or the story's own checks too?
3. Do counters start at 0 when a save is bound? The PS2 client starts at whatever a new game has.
4. Are later volumes planned? Event numbers continue through all four, but Aura goes straight from one volume to the
   next, while the world ends with Vol. 1.

**For Aura**

1. Should a bound save stop at the end of its volume? The PINE experiment does that.
2. Does the PINE experiment (Aura answering the client's PINE calls itself) get finished for use in the meantime, or dropped for this?
