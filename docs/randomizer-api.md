# Aura randomizer API

Use Aura's randomizer API to track a player's progress, send gifts, and control which servers, areas, and party
members are available. Your client exchanges JSON messages with Aura over a WebSocket. Once the player binds a
save to your seed, Aura sends a full snapshot followed by updates. You don't need to poll the game or read its memory.

This guide covers API version 1. Field names and message formats may change before release.

- [Enabling the API](#enabling-the-api)
- [Example client](#example-client)
- [Connection](#connection) (`hello`, `welcome`, `save`)
- [Binding a save](#binding-a-save) (`bind`, `bound`)
- [State](#state) (`state`, `changed`)
- [Sending gifts](#sending-gifts) (`give`, `given`, `waiting`)
- [Rules](#rules) (`rules`)
- [Shops and trades](#shops-and-trades) (`stock`)
- [Messages](#messages) (`message`)
- [Errors](#errors)
- [Names and numbers](#names-and-numbers)
- [Porting a PlayStation 2 client](#porting-a-playstation-2-client)

## Enabling the API

To enable the API, add this line to `imoq.ini` and host a session on your PC.

```ini
randomizer-api = on
```

Run your client on the host PC and connect to `ws://127.0.0.1:47271/randomizer`. To use a different port, replace
`on` with a number from 1024 to 65535 and use that port in the URL.

- Only the host's save is accessible through the API, even when friends join the session.
- For solo play, set `lobby = none` in `imoq.ini` to keep the hosted session off the public list.
- The API is unavailable offline, on dedicated servers, in browsers, and on mobile devices.
- If the connection fails, check `hosting/server.log` for the WebSocket URL or an error such as a port already in use.

Aura rejects WebSocket requests that include an `Origin` header, which prevents web pages from connecting. The `Host`
header must specify `localhost` or a loopback address such as `127.0.0.1`. Python's `websockets` library works with
its default settings.

## Example client

This Python client prints each message it receives and requests a binding if the save is unbound. It sends one
Health Drink as the first gift when the save matches the example seed and `applied` is 0.

Try this example with a test save. **The binding becomes permanent when the player saves the game.**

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

An Archipelago client also needs to track locations and deliver items as they arrive.

1. Send `hello`. If `welcome` or a later `save` reports `unbound`, send `bind`.
2. On each `state`, check which locations the player has completed. Send your `rules` and `stock`, then send any
   outstanding gifts starting at index `applied`.
3. On each `changed`, update your copy of the state and recheck the affected locations.
4. Whenever Archipelago sends an item, send it to Aura with `give` using the next gift index.

## Connection

- Send one JSON object per WebSocket text message, up to 64 KiB.
- Every message has a `type`. You can include an integer `id` in a request. Aura echoes it as `re` in direct replies.
- Ignore unfamiliar fields and message types so your client can handle additions to API version 1. Aura does the
  same except when validating [starting conditions](#starting-conditions).
- Only one client can be active at a time. When a new client sends a valid `hello`, Aura closes the previous
  connection with code 4001.

### `hello`

```json
{"type": "hello", "api": 1, "client": "Archipelago-Infection 0.2.0",
 "world": ".hack//IMOQ", "seed": "48213377", "slot": "Kite"}
```

Send `hello` as your first message within 20 seconds of connecting. Set `api` to `1`. The player sees the name in
`client` when Aura asks to bind the save. Aura uses `world`, `seed`, and `slot` together to identify the binding.
Each of these four strings must be 1 to 64 bytes long in UTF-8.

If the API version or any of the four strings is invalid, Aura sends an `error` and closes the connection with code 1008.

### `welcome`

```json
{"type": "welcome", "api": 1, "aura": "2026-12-22",
 "save": {"status": "unbound", "character": "Kite", "volume": 1},
 "features": ["state", "give", "message", "rules", "shops", "trades", "members"]}
```

Aura waits up to two seconds for the game to report the active save before replying with `welcome`.
Check `features` to see what this build supports. The `give` feature includes `start.abilities`, `rules` includes
`start.skip`, and `members` enables `start.members`. The `shops` and `trades` features cover the corresponding
lists in `stock`.

| `save.status` | Meaning |
|---|---|
| `none` | Aura has no active save yet. Wait for the player to select The World. |
| `unbound` | The save has no binding. Send `bind` to request one. |
| `bound` | The save matches your `world`, `seed`, and `slot`. Aura sends `state` next. |
| `other` | At least one of `world`, `seed`, or `slot` differs. Your client can't read or change this save. |

### `save`

When the player loads another save or the save status changes, Aura sends a `save` message. Its `save` object has
the same format as in `welcome`. If the status is `bound`, a full `state` follows.

## Binding a save

When `save.status` is `unbound`, send `bind` to request access to the save. After binding, only clients with the
same `world`, `seed`, and `slot` can read the player's progress or change the save through the API.

```json
{"type": "bind", "id": 1, "start": {
  "skip": [[2, [0, 1, 2, 62, 63]], [11, [0, 1, 2, 3, 4, 5, 6, 7]]],
  "abilities": ["data_drain"],
  "members": [{"member": "mia", "level": 1, "gear": {"head": 0, "body": 40, "arms": 40, "legs": 40, "weapon": 0}}]
}}
```

Aura asks the player to confirm the binding. If they accept, Aura replies with `{"type": "bound", "re": 1}` and
then sends `state`. If they decline, Aura returns the `declined` error.

- When the player selects The World on the in-game desktop, Aura waits for your client before the first story scene.
  If the player continues without a client, they can still confirm a binding later in town.
- If the player accepts on the desktop, expect two `state` messages. The first has `place.area` set to `desktop`.
  The second arrives when Kite logs in.
- The player must save the game to keep the binding. Loading a copy from before the binding restores the unbound save.

### Starting conditions

Use the optional `start` object to set starting conditions. Aura applies them once, when the player accepts the
binding. You can omit any field. If an option is invalid or unsupported, Aura rejects the entire request before
prompting the player.

| `start` | Effect |
|---|---|
| `skip` | Marks story steps as complete without playing the scenes or granting their rewards. Each entry is a pair `[group, [steps]]` using the flag numbers in [`events`](#state). |
| `abilities` | Grants the listed abilities. Currently, only `data_drain` is supported. |
| `members` | Sets party members' levels and equipment. |

List each [party member](#names-and-numbers) at most once in `start.members`. Omitted levels and equipment slots
stay unchanged.

- Set `level` to a value from 1 to 99. The game calculates stats using its normal growth rates and resets EXP to
  zero. Helba retains high HP and SP even at level 1.
- For each `gear` slot (`head`, `body`, `arms`, `legs`, or `weapon`), supply an item ID from the corresponding
  category. The member's class determines the weapon category. The game discards any equipment you replace.
- Party members who haven't joined yet receive the next volume's default levels and equipment when that volume
  begins.

## State

Aura sends a full `state` after binding, on each connection with a matching save, and whenever the player loads
a matching save. Replace your local copy of the state each time.

```json
{"type": "state",
 "applied": 12,
 "place": {"area": "town", "server": "delta"},
 "kite": {"level": 9, "class": "Twin Blade", "gp": 4210, "infection": 14},
 "counters": {"areas": 6, "portals": 31, "fields_cleared": 2, "dungeons_cleared": 3,
              "chests": 24, "breakables": 57, "symbols": 4, "statues": 3, "data_drains": 8},
 "events": {"14": [0, 1, 10]},
 "kills": {"0": 4, "1": 2},
 "areas_received": {"delta": [14, 15], "theta": [], "lambda": [], "sigma": [], "omega": []},
 "key_items": {"12": 1},
 "bought": ["MAWS1"],
 "traded": []}
```

Between snapshots, Aura sends `changed` messages with **new values**. In this example, the chest count goes from
24 to 25 and the player completes step 0 of event group 31. All other counters and event group 14 stay unchanged.

```json
{"type": "changed", "counters": {"chests": 25}, "events": {"31": [0]}}
```

Merge each object one entry at a time. Keep omitted entries, replace arrays in full, and remove entries set to
`null`. For example, `"kills": {"3": null}` removes monster 3 from `kills`.

| Field | Meaning |
|---|---|
| `applied` | Number of gifts this save has processed. Use it as the [next gift index](#sending-gifts) after a snapshot. |
| `place.area` | Kite's location (`desktop`, `town`, `field`, `dungeon`, or `none`). |
| `place.server` | The current server. Present only in a town, field, or dungeon. |
| `kite` | Kite's level, class, GP, and infection percentage. |
| `counters` | Totals since binding, excluding progress made while each counter was paused by [`rules`](#rules). |
| `events` | List of active flags for each [story event group](#story-events). Aura omits groups with no flags set. |
| `kills` | Kill count by monster ID. Aura omits zero counts. |
| `key_items` | Quantity of each key item Kite owns, by item ID. Aura omits zero counts. |
| `areas_received` | Area IDs on each server's Word List, including hidden areas. |
| `bought`, `traded` | IDs of the [custom entries](#shops-and-trades) the player has bought or traded for. |

In `events`, flags 0 through 61 represent the first 62 steps in a group. Flag 62 marks the group as complete,
and flag 63 marks it as locked. Step numbering resumes at 64 for the 63rd step.

Most changes arrive within half a second. Updates to `key_items` can take about five seconds. Aura may combine
several changes in one message.

Loading an older save can lower counts in `state`. Keep any locations you've already reported to Archipelago and
resume sending gifts from the new `applied` value.

In a party, `events` tracks the player's own story. Progress in the leader's story counts only when both players
are at the same point in the story.

## Sending gifts

Keep one list of gifts for the player's slot in a seed. Number them from 0 in the order Archipelago sends them.
In the snapshot above, `applied` is 12, so the save has processed gifts 0 through 11. Set `first` to 12 in your
next `give` request.

```json
{"type": "give", "id": 8, "first": 12, "gifts": [
  {"item": {"category": 10, "id": 0}, "count": 1, "to": "storage", "text": "Received Health Drink", "color": "#40E0E0"},
  {"key_item": 12, "count": 1},
  {"infection": -100},
  {"none": true, "text": "Received Theta Server"}
]}
```

Each gift must contain exactly one of the following fields.

| Field | Effect |
|---|---|
| `item` | Gives an item by `category` and `id` or by name, as in `{"name": "Health Drink"}`. Set `to` to `storage` (default) or `bag`. |
| `key_item` | Adds the specified key item by ID, up to 99 copies. |
| `area` | Adds the area to its server's Word List and unlocks its three keywords. |
| `infection` | Changes Kite's infection by the specified number of percentage points (−100 to 100). The result stays between 0% and 100%. |
| `gp` | Adds 1 to 9,999,999 GP. Kite can hold up to 9,999,999 GP. |
| `ability` | Grants an ability. Currently, only `data_drain` is supported. |
| `none` | Reserves a gift index without granting anything. Use `{"none": true}` for an unlock handled by `rules`. |

For `item` and `key_item`, `count` defaults to 1 and can range from 1 to 99. Six names in the game's tables refer
to more than one item. For those items, use [`category`](#item-categories) and `id` to avoid an `unknown` error.

Add `text` to display a message on delivery and `color` to set its color (`#RRGGBB`). Without `text`, Aura shows
the in-game name for items and key items. Other gifts arrive silently.

### Numbering and retries

- Set `first` to the index of the first gift in the message. Aura skips gifts it has already processed or queued
  on this connection.
- If `first` skips an index, Aura returns a `gap` error. Retry with `first` set to the `want` value in the error.
- **After every `state`, resend all gifts starting at `applied`.** This includes gifts you sent before a disconnect
  or reload that the current save hasn't processed yet.
- Aura can queue up to 4,096 gifts. If a batch would exceed that limit, Aura rejects the batch with `busy`.

### Delivery

Aura delivers gifts in order while Kite is in a town, field, or dungeon. Delivery pauses during menus, cutscenes,
trades, and autosaves.

- If the Health Drink won't fit, Aura notifies the player and sends
  `{"type": "waiting", "gift": 12, "why": "storage_full"}` once. For items sent to the bag, the reason is
  `bag_full`. Delivery pauses for this gift and all later gifts until the entire quantity fits. The bag and
  storage can each hold up to 99 copies of an item.
- Aura sends `given` as `applied` increases. For example, `{"type": "given", "applied": 14}` confirms that the
  save has processed gifts through index 13. If the save has already processed the entire batch, Aura replies
  immediately with the current count.
- If an individual gift is invalid, Aura sends an `error` with its index in `gift`. The game grants nothing but
  still displays any `text` and advances `applied` so later gifts can arrive.

## Rules

Send `rules` to control the player's choices and automate tasks such as reading mail. Each message replaces the
entire set of rules, so include every rule you want to keep.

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
| `open.servers` | The player can select only these servers at the Chaos Gate. |
| `open.members` | Only these members can be invited. The player can invite them before receiving their addresses in the story. |
| `open.areas` | Filters the Word List to the listed area IDs (up to 400). Adding an ID here doesn't grant the area. Players can still reach hidden areas by entering known keywords. |
| `open.ryu_books` | Only the listed Ryu Books (1 to 8) appear in Key Items and can be read. The `key_items` field still reports the books the save actually contains. |
| `counters_paused` | Freezes the listed counters. When you resume a counter, it continues from its previous value. |
| `class` | Changes Kite's class once he can move freely in town and has room in his bag for his current weapon and any armor the new class can't wear. |
| `read_mail` | When `true`, the game automatically marks mail as read after a few seconds in The World. |
| `keep` | Restores a key item to the specified minimum `count` within a few seconds. Set `count` to 1 through 99 (default 1). Limit of 32 key items. |

Omit a list from `open` to let the game decide what's available. An empty list disables every choice in that
category. For example, `"open": {"members": []}` prevents all invitations and leaves the other categories under
the game's control. Omit `class` to let the game manage Kite's class.

Changing the rules won't move Kite off his current server or remove anyone from his party. Story events can
still move Kite or add a member, and the game evaluates story conditions independently of these restrictions.

Aura sends no reply when it accepts `rules`. If validation fails, Aura returns an `error` and keeps the previous
rules. Rules remain in the save after your client disconnects. While your client is connected, Aura reapplies
its latest rules whenever the player loads another save with the same binding.

## Shops and trades

Use `stock` to add custom entries to shops and trade lists. Give each entry a stable `id` so your client can
tell which purchases and trades the player has completed.

```json
{"type": "stock", "id": 9,
 "shops": [{"shop": "delta_weapon", "id": "MAWS1", "name": "AP Item", "text": "I wonder what's inside?", "price": 1450}],
 "trades": [{"trader": {"member": "mia"}, "id": "Mia1", "name": "AP Item", "value": 1450},
            {"trader": {"npc": 0}, "id": "Wing", "name": "AP Item", "value": 1450}]}
```

Each `stock` message replaces both lists. If you omit `shops` or `trades`, Aura clears that list. The new stock
appears once all menus are closed and stays in the save after your client disconnects. If validation fails, Aura
returns an `error` and keeps both previous lists.

- For `shop`, join a [server name](#names-and-numbers) and a shop type (`weapon`, `item`, or `magic`) with an
  underscore. For example, `delta_weapon` is the weapon shop on Delta. Custom entries follow the shop's regular stock.
- For `trader`, specify either a party member by name or a town NPC's trade list number (0 to 44 or 48 to 53).
  NPCs that require specific items in exchange have no trade list. Custom entries go after the trader's regular
  offers or into gaps between them.

### Purchases and trades

The player pays `price` in GP at a shop or offers items worth at least `value` GP at the game's usual trade rates.
Aura records the entry's `id` in `bought` or `traded`, respectively. For example, buying the weapon shop entry above
costs 1,450 GP and adds `MAWS1` to `bought`.

**The transaction itself gives Kite no item.** The player can buy or trade for one entry at a time, even with a
full bag. Use [`give`](#sending-gifts) to deliver a reward.

Once the player completes a transaction, the entry disappears, even if later `stock` messages include the same ID
in that list. Loading an older save restores `bought` and `traded` to their earlier values, so purchases and trades
made since that save become available again.

### Stock limits

| Field or scope | Limit |
|---|---|
| Both lists combined | 256 entries and 8,000 bytes in the save, including IDs, names, and descriptions. Identical strings count only once. |
| Per shop | 20 entries |
| Per trader | 6 entries |
| `id` | 1 to 32 bytes. IDs must be unique within each list. The same ID may appear once in `shops` and once in `trades`. |
| `name` | 16 characters |
| `text` | 120 characters, displayed on up to three lines of 40 characters each |
| `price`, `value` | 1 to 9,999,999 GP |

Aura truncates `name` and `text` to these limits. In both fields, it replaces non-ASCII characters with `?` and
replaces `#` and control characters with spaces.

## Messages

Send `message` to display a line in the game's chat window. This requires a matching bound save.

```json
{"type": "message", "text": "Sent Bursting Passed Over Aqua Field to Alice", "color": "#D8A0D8"}
```

Aura truncates `text` to 200 characters. Use the optional `color` field to set the text color in `#RRGGBB` format.
Aura displays up to two messages per second and queues up to 20. When the queue is full, Aura drops new messages
and returns `busy`.

For a gift notification, set `text` on the gift itself. Aura displays it on delivery, so you can skip the separate
`message` request.

## Errors

Use `code` to decide how to handle an error. The `message` field explains what went wrong. In this example,
request 10 skipped a gift. The `re` field identifies the request, and `want` tells the client where to resume.

```json
{"type": "error", "re": 10, "code": "gap", "want": 12, "message": "gift 12 comes next"}
```

| Code | Meaning |
|---|---|
| `bad_message` | The request is malformed or contains an invalid value. Check `message` for details. |
| `api` | Aura doesn't support the requested API version and closes the connection. |
| `no_save` | No save is active. Wait for a `save` message. |
| `not_bound` | The active save is unbound. Request a binding with `bind`. |
| `other_save` | The active save is bound to a different world, seed, or slot. |
| `declined` | The player declined the binding request. |
| `gap` | A gift is missing before `first`. Resume at the index in `want`. |
| `unknown` | Aura doesn't recognize a name or ID in the request. |
| `busy` | A queue is full, the batch is too large, or a binding request is pending. Retry later or send a smaller batch. |
| `unsupported` | This build doesn't support a requested option. Check `features` in `welcome`. |

## Names and numbers

Use the exact spelling and capitalization shown here.

| Type | Accepted names |
|---|---|
| Servers | `delta`, `theta`, `lambda`, `sigma`, `omega` |
| Party members | `mia`, `orca`, `marlo`, `sanjuro`, `nuke_usagimaru`, `balmung`, `moonstone`, `piros`, `wiseman`, `elk`, `natsume`, `rachel`, `gardenia`, `terajima_ryoko`, `black_rose`, `mistral`, `helba` |
| Classes | `Twin Blade`, `Blademaster`, `Heavy Blade`, `Heavy Axeman`, `Long Arm`, `Wavemaster` |
| Counters | `areas`, `portals`, `fields_cleared`, `dungeons_cleared`, `chests`, `breakables`, `symbols`, `statues`, `data_drains` |

The API uses the game's numeric IDs for items, key items, areas, monsters, and event groups. A UI mod can read
[`game.items`](ui-mods.md#the-game-reference-milestone-3) to look up the category and ID of each item Kite carries.

### Item categories

| Category | Item type | Category | Item type |
|---|---|---|---|
| 0 | Twin Blade weapons | 8 | Armor (`arms`) |
| 1 | Blademaster weapons | 9 | Armor (`legs`) |
| 2 | Heavy Blade weapons | 10 | Recovery items |
| 3 | Heavy Axeman weapons | 11 | Scrolls |
| 4 | Long Arm weapons | 12 | Books |
| 5 | Wavemaster weapons | 13 | Special items |
| 6 | Armor (`head`) | 14 | Dolls and cards |
| 7 | Armor (`body`) | 15 | Key items |

### Story events

Each story step has a group number and a step number within that group. The table maps Archipelago-Infection's
event names to those numbers. For example, to check `SkeithDefeated`, look for `0` in `events["31"]`.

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

## Porting a PlayStation 2 client

If your client reads PlayStation 2 memory, you can convert many of its existing addresses and item values to Aura
IDs. These formulas use the addresses from [Archipelago-Infection](https://github.com/isaiahfuller/Archipelago-Infection).

| Aura identifier | Conversion |
|---|---|
| Event group and step | Set `n = address - 0xA44EC8`. The group is `n // 8` and the step is `(n % 8) * 8 + bit`. |
| Monster ID in `kills` | `address - 0xA46287` |
| Key item ID | `address - 0xA406CC` |
| Item category and ID | Use `value >> 16` for `category` and `value & 0xFFFF` for `id`. |
| NPC trade list number (`trader.npc`) | `(address - 0xA40C64) // 64` |

### Client functions and fields

| Archipelago-Infection | Aura API |
|---|---|
| `get_ingame_status` | `save.status`, `place` |
| `check_locations`, events, and goals | `events` |
| `stat_check` | Read `counters` and `kite.level`. Use `counters_paused` while the player lacks the corresponding Ryu Book. |
| Monster hunt | `kills` |
| `scan_word_list` | Read `areas_received` and set `open.areas`. The client's `address` is the area ID. |
| `scan_server`, `scan_party_member`, `scan_ryu_books` | `open.servers`, `open.members`, `open.ryu_books` |
| `scan_kite_class`, `scan_emails` | `class`, `read_mail` |
| `add_consumable`, `add_weapon`, `add_armor`, `add_key` | `item`, `key_item` |
| `add_reset_rate` | `{"infection": -100}` |
| `LastItemIdx` | `applied` |
| `infection_initial_state` | `start.skip`, `start.abilities`, `keep` |
| `setup_equal_start` | `start.members` |
| `infection_show_message` | Set `text` on a gift or send a separate `message`. |
| `setup_sanity`, `monitor_decrease`, `inject_ap_items` | `stock`, `bought`, `traded` |

### Counter names

| Archipelago-Infection | Aura `counters` |
|---|---|
| `AreasVisited` | `areas` |
| `PortalsOpened` | `portals` |
| `AllFieldPortalsOpened` | `fields_cleared` |
| `AllDungeonPortalsOpened` | `dungeons_cleared` |
| `ChestsOpened` | `chests` |
| `BreakablesBroken` | `breakables` |
| `SymbolsActivated` | `symbols` |
| `GottOpened` | `statues` |
| `TotalDataDrains` | `data_drains` |
