# Aura randomizer API

This API lets a randomizer's client, such as an Archipelago client, follow a player's progress in Aura and change what
they have. It is JSON over a WebSocket: no memory addresses, and no polling. You get the full state on connecting, then
each change.

The API is version 1. Names and message shapes can still change before it is released.

- [Turning it on](#turning-it-on)
- [A first client](#a-first-client)
- [Connection](#connection): `hello`, `welcome` and `save`
- [Binding a save](#binding-a-save): `bind`
- [State](#state): `state` and `changed`
- [Giving](#giving): `give`, `given` and `waiting`
- [Rules](#rules): `rules`
- [Shops and trades](#shops-and-trades): `stock`
- [Messages](#messages): `message`
- [Errors](#errors)
- [Names and numbers](#names-and-numbers)
- [Coming from PlayStation 2 addresses](#coming-from-playstation-2-addresses)

## Turning it on

The player puts this in `imoq.ini` and hosts a session:

```ini
randomizer-api = on
```

The client then connects to `ws://127.0.0.1:47271/randomizer` on the same PC. A port number (1024 to 65535) in place of
`on` uses that port.

- The API works with the hosting player's save only. Friends can join the session, but a client can't work with theirs.
- To play alone, host with `lobby = none` in `imoq.ini`, which keeps the session off the public list.
- It isn't available when playing offline, on dedicated servers, in the browser or on a phone.
- If nothing answers, look in `hosting/server.log`: it says which address programs connect to, or that the port is taken.

Requests with an `Origin` header are refused, so a web page can't use the API. So are those whose `Host` isn't this PC.
Python's `websockets` works as it is.

## A first client

This connects, binds the save if it isn't bound yet, gives one Health Drink and prints what happens:

```python
import asyncio, json
import websockets

async def main():
    async with websockets.connect("ws://127.0.0.1:47271/randomizer") as ws:
        async def send(**message):
            await ws.send(json.dumps(message))

        await send(type="hello", api=1, client="My client 1.0", world="My world", seed="1234", slot="Kite")
        async for raw in ws:
            m = json.loads(raw)
            print(m)
            if m["type"] in ("welcome", "save") and m["save"]["status"] == "unbound":
                await send(type="bind", id=1)
            elif m["type"] == "state" and m["applied"] == 0:
                await send(type="give", id=2, first=0, gifts=[
                    {"item": {"name": "Health Drink"}, "text": "Received Health Drink"}])

asyncio.run(main())
```

A whole client does this:

1. Send `hello`. When the save is `unbound`, send `bind`.
2. When `state` comes, check it against your locations, send `rules` and `stock`, and give everything from `applied` on.
3. When `changed` comes, check the locations it touches.
4. When Archipelago sends an item, `give` it with the next number.

## Connection

- Each text message is one JSON object, 64 KB at most.
- Every message has a `type`. Yours may have an `id` (an integer), and replies to it carry that number as `re`.
- Ignore fields and types you don't know: new ones can be added within API version 1. Aura ignores those it doesn't know,
  except in `start` (see [Binding a save](#binding-a-save)).
- One client is connected at a time. A new one's `hello` closes the old connection with code 4001.

### `hello`

```json
{"type": "hello", "api": 1, "client": "Archipelago-Infection 0.2.0",
 "world": ".hack//IMOQ", "seed": "48213377", "slot": "Kite"}
```

This comes first, within 20 seconds. `client` is the name the player sees. `world`, `seed` and `slot` together say which
seed a save belongs to. All four are 1 to 64 bytes of text. A `hello` with something wrong in it gets an error, and the
connection closes with code 1008.

### `welcome`

```json
{"type": "welcome", "api": 1, "aura": "2026-12-22",
 "save": {"status": "unbound", "character": "Kite", "volume": 1},
 "features": ["state", "give", "message", "rules", "shops", "trades", "members"]}
```

It can take two seconds. `features` is what this version of Aura supports: `give` includes `start.abilities`, `rules`
includes `start.skip`, `shops` and `trades` are `stock`, and `members` is `start.members`.

| `save.status` | Meaning |
|---|---|
| `none` | no save is in play: the player hasn't chosen The World yet |
| `unbound` | the save belongs to no seed |
| `bound` | the save is bound to your `world`, `seed` and `slot`; `state` follows |
| `other` | the save is bound to another seed; you can't read or change it |

### `save`

When the status changes, or the player loads another save, you get `{"type": "save", "save": {...}}`. For a bound save,
`state` follows.

## Binding a save

A save is bound to one seed, for good. Until then you can't read or change it.

```json
{"type": "bind", "id": 1, "start": {
  "skip": [[2, [0, 1, 2, 62, 63]], [11, [0, 1, 2, 3, 4, 5, 6, 7]]],
  "abilities": ["data_drain"],
  "members": [{"member": "mia", "level": 1, "gear": {"head": 0, "body": 40, "arms": 40, "legs": 40, "weapon": 0}}]
}}
```

The game asks the player whether to play this save with your client. If they agree, you get `{"type": "bound", "re": 1}`
and then `state`. If they don't, you get the error `declined`.

- **When it asks:** on the desktop as the player chooses The World, before the story's first scene. The game waits there
  for your client if it isn't connected yet. A player who goes on without it can be asked later, in a town.
- **Saving:** the binding is part of the save, so it lasts only if the player saves. An older save is `unbound` again.
- **On the desktop, `state` comes twice:** at once, with `place.area` as `desktop`, and again as Kite logs in.

`start` sets up a new game. It is applied once, with the binding. Everything in it is optional. If any of it is wrong or
not supported, the whole `bind` is refused and the player isn't asked.

| `start` | Effect |
|---|---|
| `skip` | marks story steps as done, without playing them or giving what they would give. Each entry is an event group and its steps, numbered as in `events` |
| `abilities` | `data_drain` is the only one |
| `members` | sets party members' levels and gear |

In `members`, each entry names a [member](#names-and-numbers), once. What is left out stays as it is.

- `level` is 1 to 99. The stats are what the game's own growth gives at that level, and EXP starts at 0. Helba's HP and SP
  stay high even at level 1.
- `gear` has `head`, `body`, `arms`, `legs` and `weapon`, each an item number in that part's category. A weapon's category
  is the member's class. What they wore before is gone.
- When the story moves on to the next volume, the game sets every member who hasn't joined in the story to that volume's
  own level and gear.

## State

`state` comes after binding, on each connection and whenever a bound save is loaded. It is always complete.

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
| `applied` | how many of your gifts this save has (see [Giving](#giving)) |
| `place.area` | `desktop`, `town`, `field`, `dungeon` or `none`; `place.server` is there in a town, field or dungeon |
| `counters` | counted from the binding on, and not while paused by `rules` |
| `events` | each event group's flags that are set: a step's number, 62 for the whole group done, 63 for closed. A group's 63rd step and those after it are numbered from 64. Groups with none are left out |
| `kills` | kills by monster number, for those above 0 |
| `key_items` | how many Kite has of each key item, by number |
| `areas_received` | areas on each server's Word List, by area number, hidden ones included |
| `bought`, `traded` | the `id`s of your shop and trade entries the player has taken |

- **Timing:** changes are sent within half a second, `key_items` within about five. Several may come together.
- **Older saves:** loading one sends `state` with lower numbers. Keep what you already told Archipelago, and give again
  from `applied`.
- **Parties:** `events` shows the player's own story. Playing through another player's part of the story doesn't add to it,
  unless both are at the same point.

## Giving

Gifts are one numbered list for the whole seed, counted from 0, in the order Archipelago sent them. The save keeps how
many it has, so a lost connection, a restart or an older save never loses or doubles one.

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
| `item` | `category` and `id` from the game's tables, or a name: `{"name": "Health Drink"}`. Six names belong to two items and are refused; `to` is `storage` (default) or `bag` |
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

**Numbering**

- `first` is the number of the first gift in the message. Gifts the save has, or that wait already, are skipped.
- A `first` past the next number is refused with `gap`, and `want` is the number to give from.
- After each `state`, give again from its `applied`. Gifts that hadn't arrived by then are forgotten.
- 4096 gifts can wait. More are refused with `busy`.

**Arrival**

- Gifts arrive in order while Kite is in a town, field or dungeon with no menu, scene or trade open.
- `{"type": "given", "applied": 14}` comes as the number goes up, or at once if the save has them all already.
- A gift that doesn't fit holds up those after it until there is room. You get
  `{"type": "waiting", "gift": 14, "why": "storage_full"}` (or `bag_full`) once, and the player is told too. All of its
  `count` must fit, and Kite can have 99 of an item.
- A gift with a mistake in it gives nothing and gets an error with its number in `gift`. It still counts and its `text` is
  shown, so one mistake doesn't block a seed.

## Rules

What your world locks. Send the whole set whenever it changes; it replaces the last one.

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
- Good rules get no answer. If anything in them is wrong, the answer is an `error` and the last rules stay.
- **Rules are kept in the save**, so closing your client doesn't unlock anything. While it is connected, they are set again
  when the player loads another save of the same seed.
- **Rules limit the player's choices, not the story.** A scene can still move Kite or bring in a member, and the story's own
  conditions don't see the locks.
- A server or member already in use stays until the player leaves it.
- `open.areas` takes 400 areas and `keep` 32 key items.

## Shops and trades

You can put entries of your own into shops and trade lists. Each has an `id` you pick.

```json
{"type": "stock", "id": 9,
 "shops": [{"shop": "delta_weapon", "id": "MAWS1", "name": "AP Item", "text": "I wonder what's inside?", "price": 1450}],
 "trades": [{"trader": {"member": "mia"}, "id": "Mia1", "name": "AP Item", "value": 1450},
            {"trader": {"npc": 0}, "id": "Wing", "name": "AP Item", "value": 1450}]}
```

- Like `rules`, this is the whole list, it replaces the last one, and the save keeps it. They stay in the shops when
  your client is closed. A new list shows once no menu is open.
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

## Messages

```json
{"type": "message", "text": "Sent Bursting Passed Over Aqua Field to Alice", "color": "#D8A0D8"}
```

This shows one line in the game's chat window, cut to 200 characters. `color` is optional. The save must be bound. Two
lines are shown a second and twenty can wait; more are dropped with the error `busy`. A gift's `text` is shown when it
arrives, so it needs no message of its own.

## Errors

```json
{"type": "error", "re": 8, "code": "gap", "want": 12, "message": "gift 12 comes next"}
```

| Code | Meaning |
|---|---|
| `bad_message` | not understood; `message` says why |
| `api` | this server doesn't speak that API version; the connection closes |
| `no_save`, `not_bound`, `other_save` | no save is in play, it isn't bound, or it is bound to another seed |
| `declined` | the player refused the binding |
| `gap` | gifts are missing before `first`; `want` is the number to give from |
| `unknown` | no such item, area, server, member, class, shop, trader, ability or event |
| `busy` | too many at once, or the player is being asked already; try again shortly |
| `unsupported` | this version of Aura doesn't do that (see `features`) |

## Names and numbers

- **Servers:** `delta`, `theta`, `lambda`, `sigma`, `omega`.
- **Party members:** `mia`, `orca`, `marlo`, `sanjuro`, `nuke_usagimaru`, `balmung`, `moonstone`, `piros`, `wiseman`, `elk`,
  `natsume`, `rachel`, `gardenia`, `terajima_ryoko`, `black_rose`, `mistral`, `helba`.
- **Classes:** `Twin Blade`, `Blademaster`, `Heavy Blade`, `Heavy Axeman`, `Long Arm`, `Wavemaster`.
- **Counters:** `areas`, `portals`, `fields_cleared`, `dungeons_cleared`, `chests`, `breakables`, `symbols`, `statues`,
  `data_drains`.
- **Item categories:** 0 to 5 are weapons, in the order of the classes above. 6 is head, 7 body, 8 arms and 9 legs. 10 is
  recovery items, 11 scrolls, 12 books, 13 special items, 14 dolls and cards, and 15 key items.

Items, key items, areas, monsters and event groups have the game's own numbers. A UI mod can list Kite's items with their
categories and numbers: see `game.items` in [ui-mods.md](ui-mods.md).

### Story events

A story step is an event group and a step in it. These are the ones Archipelago-Infection uses, by its names:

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

## Coming from PlayStation 2 addresses

A client that reads PlayStation 2 memory, such as
[Archipelago-Infection](https://github.com/isaiahfuller/Archipelago-Infection), can work out most of Aura's numbers from
its own.

| Number | From |
|---|---|
| Event group and step | `n = address - 0xA44EC8`; the group is `n // 8`, the step `(n % 8) * 8 + bit` |
| Monster in `kills` | `address - 0xA46287` |
| Key item | `address - 0xA406CC` |
| Item | category `value >> 16`, id `value & 0xFFFF` |
| Trader's `npc` | `(address - 0xA40C64) // 64` |

What Archipelago-Infection's client does today, and what does it here:

| In the client | With the API |
|---|---|
| `get_ingame_status` | `save.status`, `place` |
| `check_locations`, events and goals | `events` |
| `stat_check` | `counters`, `kite.level`; `counters_paused` without the Ryu Book |
| Monster hunt | `kills` |
| `scan_word_list` | `areas_received`, `open.areas` (its `address` is the area number) |
| `scan_server`, `scan_party_member`, `scan_ryu_books` | `open.servers`, `open.members`, `open.ryu_books` |
| `scan_kite_class`, `scan_emails` | `class`, `read_mail` |
| `add_consumable`, `add_weapon`, `add_armor`, `add_key` | `item`, `key_item` |
| `add_reset_rate` | `{"infection": -100}` |
| `LastItemIdx` | `applied` |
| `infection_initial_state` | `start.skip`, `start.abilities`, `keep` |
| `setup_equal_start` | `start.members` |
| `infection_show_message` | `text` on a gift, or `message` |
| `setup_sanity`, `monitor_decrease`, `inject_ap_items` | `stock`, `bought`, `traded` |

Its counters are `AreasVisited` (`areas`), `PortalsOpened` (`portals`), `AllFieldPortalsOpened` (`fields_cleared`),
`AllDungeonPortalsOpened` (`dungeons_cleared`), `ChestsOpened` (`chests`), `BreakablesBroken` (`breakables`),
`SymbolsActivated` (`symbols`), `GottOpened` (`statues`) and `TotalDataDrains` (`data_drains`).
