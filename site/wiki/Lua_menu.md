# Lua API: menu and dialog

`menu` reads the game's open menu and does what its pages do on confirm; `dialog` goes on through the message window. With `menu.replace`, a mod draws a menu its own way while the game's runs underneath. What a menu shows (the shop's goods, the gate's words, the storage) is in [[Lua_game]].

## `menu`: the game's menus

| Function | |
|---|---|
| `menu.current()` → `{ id, page, closing }` or nil | `closing` stays true while `menu.close()` unwinds nested pages. The game's open menu, by name. `id` is the menu (`"personal"`, `"shop"`, `"gate"`, `"save"`, `"storage"`, `"options"`, `"chat"`, `"party"`, `"trade"`, `"box"`, `"target"`, `"data_drain"`, `"tutorial"`, ...) and `page` is the part of it that's open (`"main"`, `"items"`, `"skills"`, `"status"`, `"equipment"`, `"buy"`, `"sell"`, `"talk"`, `"words"`, ...). A page reached from another menu (a merchant's Talk) takes that menu's id. A menu without a name is `"other"`, with page `"type_N"`. Some questions have pages of their own, and a menu that has handed the screen to a scene isn't open ([[#question-pages-and-scenes|below]]). |
| `menu.list()` | The menu ids, in the game's order. |
| `menu.replace(id)` | While this mod draws, the game doesn't draw menu `id`, so the mod can draw it its own way ([[#replacing-a-menu-menureplace|below]]). |
| `menu.release(id)` | Gives the menu back to the game. |
| `menu.claim(id)` / `menu.unclaim(id)` | While this mod draws, on a field a server runs: the button that opens menu `id` doesn't open it, and this mod gets `on("menu_claimed", id)` instead (the game's menu would pause the player's game while the world goes on). Elsewhere the game's menu opens as usual. Only `"personal"` can be claimed for now; the mod's own window then acts through `menu.act` while `game.personal_ready` is true. |
| `menu.open("personal")` → `ok [, reason]` | Opens the game's own Personal menu as its button would, even while it's claimed: for what the mod's window doesn't do, such as reading key items. Only on the player's click (`"no click"`), with no menu open (`"menu open"`) and while `game.personal_ready` is true (`"not now"`). Only `"personal"`. |
| `menu.close()` → `bool` | Closes the game's open menu by pressing Cancel until it closes: each page backs out in turn, and the menu leaves through its own exit (a keeper's or merchant's camera is put back, the NPC is let go). Cancel while a mod draws the menu (`menu.replace`) does the same. The tutorial's menus don't close, because Orca's lessons have no exit in the game (closing one would skip it). Only on the player's click, as with `input.press`. |
| `menu.act(action, ...)` → `ok [, reason]` | Does what the game's open menu does when the player confirms ([[#menuact|below]]). |
| `menu.can(action, ...)` → `ok [, reason]` | Whether `menu.act` with the same arguments would be taken now: the same checks and reasons, without the click and without acting. With the action alone, `menu.can(action)` says whether the action is available in the open menu at all (`menu.can("gate")` at the gate). For `gate_out` and `log_out` alone, it says whether the game's menu would offer them here and now, so show the button only then. The game checks again when the action runs. |
| `menu.options()` → table or nil | The choices the open menu shows now, as the game draws them ([[#choices-on-screen-menuoptions|below]]). |
| `menu.choose(i)` → `ok [, reason]` | Picks choice `i` of `menu.options()`, as moving the cursor there and pressing OK would. The menu goes on through its own steps (a page opens, a question comes), and `menu.current()` and `menu.options()` show where it went. Only on the player's click, one action per click; the game's result comes as `on("menu_act")` with action `"choose"`. Reasons: `"menu not open"`, `"can't choose that"` (no such row, or greyed out), `"no click"`. On a skill list, the game first turns to the skill's page, as L1/R1 would. |
| `menu.back()` → `ok [, reason]` | As Cancel: back one level, or closes the menu at the top. The click rule and the result are as for `menu.choose` (action `"back"`). |
| `menu.page(n)` → `ok [, reason]` | Turns a tabbed list to tab `n` (as `menu.options` lists them), as L1/R1 would; its rows follow. Only on the player's click, one action per click. Reasons: `"no pages"`, `"no such page"`. |
| `menu.protect(item [, on])` | Locks one of Kite's kinds of item (an entry of `game.items`, or any `{ category, id }`), or unlocks it when `on` is false ([[#locked-items-menuprotect|Locked items]]). |
| `menu.unprotect(item)` | Unlocks it, as `menu.protect(item, false)` does. |
| `menu.protected(item)` → `bool` | Whether any loaded mod locks it. |
| `menu.protected_items()` → `{ item, ... }` | This mod's locks, each `{ category, id }`. |

### Question pages and scenes

Some questions a menu asks have pages of their own in `menu.current()`:

- `"invite"`: online builds, another player's party invitation. In a town it opens by itself.
- `"trade_offer"`: online builds, another player's offer to trade, asked the same way.
- `"loot_roll"`: online builds started with `--loot-native`, a loot roll (Need, Greed or Pass).
- `"dialogue"`: online builds, what a server's own character says or asks.
- `"reset"`: Options' Reset, which goes back to the title. It asks its question first, then "are you sure".

`menu.options()` then has the question's words and its choices.

The online pages open by themselves, so a mod that replaces the Personal menu doesn't get them. Their
`id` is `"party"`, or `"npc"` for `"dialogue"`. While one opens, closes or says how it went, its page is
`"party_end"` or `"dialogue_end"`, with no question.

While a menu has handed the screen to a scene of its own, `menu.current()` is nil. At the Springs of
Myst, for example, it's nil during Monsieur's scene after a piece is thrown in (`game.cutscene`
shows the scene), and his question is a menu again afterwards.

### Replacing a menu (`menu.replace`)

`menu.replace(id)` takes menu `id` over while the mod draws:

- The game doesn't draw the menu: its menu layer is hidden, and the party panels with it. The menu
  still opens, closes and keeps its state.
- The pad and keys move through ImGui windows instead (gamepad and keyboard navigation), and the
  mouse goes to them. The hidden menu gets neither.
- The player's Cancel button still closes the menu. A tutorial's menu is the exception: the
  tutorial has no exit in the game.
- A replaced tutorial waiting for OK or Action (`game.tutorial` step `"press"`) still gets that
  button's press (on the pad, or the key it's bound to), so the step goes on as in the game's own
  menu. On a `"choose"` step, OK does the step as `menu.act("tutorial")` does: it picks the row the
  step wants, then presses OK. The press also reaches ImGui, so don't leave focus on a mod button
  that does the step too (`menu.act("tutorial")`): the same press would click it.
- If the mod stops (an error, or the player turns it off), the game draws its menu again at once.

`menu.release(id)` gives the menu back.

### Choices on screen (`menu.options`)

`menu.options()` returns `{ title, items, selected [, page, pages, tabs, current, question, from] }`:
the choices the open menu shows now, as the game draws them. That covers a menu's pages (the
Personal menu's Skills, Items, ..., Party), a page's own choices (Party's Add, Remove, Disband), a
character's or merchant's menu (Talk, Buy, Sell), the gate's first page and yes/no questions. It's
nil when the open menu isn't a list of choices (an item list, a status page, a keyword column).

- `items` is `{ { label, enabled }, ... }`, in the game's order and words. `enabled` is false
  where the game greys the choice out. `selected` is the game's cursor, counted from 1.
- **Questions.** On the [[#question-pages-and-scenes|question pages]], `question` holds the
  question's words (lines split by `\n`), and `from` is who asks: the player for a party invitation, or the server's
  character for a `"dialogue"`.
  `menu.choose(1)` answers with the first choice: Yes, or, for a party later in the story, its
  first way to join.
- **Tabbed lists** (the party chat's menu: Skill Usage, Strategy, Members; a town's Strategy and
  Members) also have `page` (the open tab, from 1), `pages`, `tabs` (the tabs' names; `title` is
  the open tab's) and `current` (the row in force now, such as the Strategy in use). `menu.page(n)`
  turns the tab.
- **Lists of several pages are given as one.** These are Kite's skill lists (the Personal menu's
  Skills and the tutorial's skills lesson, with types `"Attack"`, `"Magic"`, `"Recovery"`,
  `"Strengthen"`, `"Weaken"`) and the tutorial's chat lesson (its orders, tactics and members, each
  type being the tab's name). Each item has `page` (1-5) and `type` (its page's heading).
  `selected` is 0 while the game's cursor is on an empty page.
- **The Springs of Myst.** The list of equipment to throw in is given whole: every piece, though
  the game's window shows 8. Each item has `category`, `id` (for `game.item_info`) and `count`.
  `menu.choose(i)` throws that piece in (the game asks first), and `menu.back()` leaves.

### Aura Settings

Level 6 adds `menu.act("aura_settings")` to Personal and live panels. Check `menu.can("aura_settings")` first. Use `menu.current().page` for the page ID. Call `menu.replace("aura_settings")` before reading `menu.options()`. Other mods receive nil so generic list renderers leave the native controls visible. This works on the title screen and desktop too.

`menu.options()` gives the page title, visible `items`, selected row, one-based `first` row, `total` rows and `busy`. Each item has a `label`, `value`, `hint`, `enabled` flag and `kind` (`choice`, `action`, `binding`, `confirm`, `disabled` or `info`). Submenu links include `opens`, the destination page ID.

Use the visible row number with `menu.choose(i)` to select it. An optional second argument accepts `"left"` or `"right"` to change a value or binding slot, `"clear"` for bindings and `"up"` or `"down"` for mod order. Use `menu.page(n)` for long lists and `menu.back()` to go up one level. Each action needs a player gesture. Draw the `confirm` page when it appears and wait for the player's next choice.

### Locked items (`menu.protect`)

A mod can lock items so they aren't lost by accident. While an item is locked, the game's own
menus refuse to part with it, whichever menu the player uses: the shop's Sell, Discard, a full
bag's "throw away" for a find, a Spring of Myst, a trade and a present. The game plays its
"not allowed" sound and stays on the list, and the item's help line says it's locked. `menu.act`
refuses the same actions (`sell`, `discard`, `box_take`, `present`, and `trade` when it gives a
locked item) with the reason `"locked"`, whichever mod asks, and `menu.can` says so too. Using,
equipping and storing an item are not affected.

- Locks are by kind of item (category and id), not by a single piece.
- They last while the mod is loaded; an error that stops the mod keeps them. A reload or an unload
  lets them go, so keep the list in [[Lua_settings#savedata-kept-with-the-save|`savedata`]] (the
  character's) and lock again at load and on `on("save_loaded")`. A mod can lock at most 512 items.
- Several mods may lock items: an item stays locked while any of them locks it.

```lua
local function relock()
  for _, it in ipairs(menu.protected_items()) do menu.unprotect(it) end
  for k in pairs(savedata.locks or {}) do
    local cat, id = k:match("^(%d+):(%d+)$")
    menu.protect({ category = tonumber(cat), id = tonumber(id) })
  end
end
on("save_loaded", relock)
relock()
```

### `menu.act`

`menu.act` runs the same code the game's menu runs on confirm, with the same checks and effects
(sounds, the menu closing after a use, the equipment change on the model). It acts only:

- **on the player's click** of one of the mod's widgets, as with `input.press`: one action per click;
- **while the menu that does it is open**: `buy` and `sell` in a shop (`menu.current().id ==
  "shop"`), `gate` and `gate_town` on the Chaos Gate's first page (`"gate"`, page `"main"`),
  `option` in the Options menu (`"options"`, any screen), `use_key_item` on the Key Items page
  (`"personal"`, page `"key_items"`), and the other item, skill, equipment, party, Gate Out and Log
  Out actions in the Personal menu (`"personal"`, any page). The rest need the menu their row below
  names (the storage, the save screen, a box, a trade, the tutorial, the Grunty's feeding screen).
- The Personal menu's actions also run **with no menu open, while `game.personal_ready` is true**:
  the game runs them as its menu would, without opening it, so a mod can have a Personal menu of
  its own (otherwise `"not now"`).

| Call | The game's menu |
|---|---|
| `menu.act("use_item", item [, target])` | Items: use. An item used on someone (a heal, a scroll) goes to `target` (a character's `key`: a party member, or an enemy the target menu would list). Without a target it goes to Kite, or, for a revival such as Resurrect, to the first knocked-out party member. Tools: the Fortune Wire goes on the nearest treasure in reach (a Risky Treasure's trap; `target` picks another of the ones the target menu would list), and the Sprite Ocarina is used without the menu's question (ask your own). A notice the use brings up (the Wire's "trap removed") is confirmed for the player after a moment, since a replaced menu leaves no way to press OK on it; `game.dialog` shows it meanwhile. The menu closes, as it does in the game. |
| `menu.act("use_skill", skill_id [, target])` | Skills: Kite's skill on `target` (Kite by default; for a revival, the first knocked-out party member), as the skill menu and its target list allow; the menu closes. Only Kite's skills, since the game's menu uses no one else's. Data Drain has its own scene and isn't available. |
| `menu.act("equip", character, item)` | Equipment: `character` (a party member's `key`) wears `item` from their own items, and the old piece goes back to their items. The class and level rules are the menu's. |
| `menu.act("discard", item [, count])` | Discard: `count` (1 by default) of one of Kite's items. |
| `menu.act("buy", item [, count])` | The shop's Buy: `count` (1 by default) of an item it sells (`game.shop.items`), at the shop's price. |
| `menu.act("sell", item [, count])` | The shop's Sell: `count` of one of Kite's items, for half its price. |
| `menu.act("gate", word1, word2, word3)` | The Chaos Gate's warp, as New Keyword does it. The words are texts as `game.gate` lists them: either one from each of `game.gate.words`' three columns, or a triple from `game.gate.recent` or `game.gate.events`. The click is the confirm, and the gate's own warp follows: its check of the words (a story refusal closes the menu; a protected area opens the gate's hack questions, page `"hack"`), the party's transfer out and the warp history. Online, the party follows as it does from the menu. |
| `menu.act("gate_town", server)` | The gate's Other Servers: a warp to that server's root town (a `server` from `game.gate.towns`), confirmed, with the transfer out. |
| `menu.act("party_add", member)` | Party > Add, confirmed: calls `member` (an entry of `game.members`, or its id) as the menu's call does, and they join. Town only, as in the menu (`"only in town"`). Other reasons: `"party full"`, `"already in the party"`, `"can't come now"` (not answering calls), `"can't invite"`. Showing the menu's question and their greeting is up to the mod. |
| `menu.act("party_remove", member)` | Party > Remove, confirmed: the party member (their `key`, or an entry of `game.party`) leaves. Town only. |
| `menu.act("party_disband")` | Party > Disband, confirmed: everyone but Kite leaves. Town only. |
| `menu.act("gate_out")` | Gate Out, confirmed: the screen fades and Kite goes back to the root town (members not in the party leave), as from the menu. Only where the game's menu has it and doesn't grey it out: in a field that isn't a story field, or in one of the special dungeons (not an ordinary one); out of battle; and when the story allows it (`"not here"`, `"not in battle"`). Online, the party follows as from the menu. The scene ends with it, so `on("menu_act")` comes first. |
| `menu.act("log_out")` | Log Out, confirmed: the screen fades and the game goes back to the log-in screen. Only in a town (`"only in a town"`). |
| `menu.act("use_key_item", key_item)` | Key Items: its Use. `key_item` is an entry of `game.key_items`, or its id. The Key Items page must be open (`"open the Key Items page"` otherwise): the page moves to the item and presses OK, then goes on with its own checks, notices and questions, as the player's press would. |
| `menu.act("deposit", item [, count])` | Storage: puts `count` (1 by default) of Kite's `item` into it, as its Deposit page does once the count is confirmed. While the storage keeper's menu is open (`"storage"`, any page). The storage holds up to 99 of an item, and a new item needs a free slot (`"storage full"`, `"too many"`). Key items stay with Kite (`"can't store that"`). |
| `menu.act("withdraw", item [, count])` | Storage: moves `count` of a stored `item` (an entry of `game.storage.items`) into Kite's items, as its Withdraw page does (`"none there"`, `"Kite's items full"`, `"too many"`). |
| `menu.act("save_card", slot)` | The save screen's card choice: slot 1 or 2 (or an entry of `game.save_cards`), as moving the cursor there and pressing OK would. The screen goes on to read the card (`game.saves` once it lists the files). Reasons: `"no card"`, `"not now"` (not at the card choice). |
| `menu.act("save", slot)` | Saves to file `slot` (1-12, or an entry of `game.saves`) as the save screen does: with the card already chosen, the file chosen, its overwrite question answered Yes (ask your own first) and its notices confirmed after a moment. From the save screen's file list, or from its card choice before that (`"not now"` elsewhere on the screen). `on("menu_act")` comes when the file is written, or with `"couldn't save"`, `"cancelled"` or `"menu closed"`. |
| `menu.act("box_take", item)` | A box found with a full bag: throws away all of Kite's `item` to take the find, as the game's list does once confirmed (ask your own question). While `game.box` is there (`"not now"`). Key items can't be thrown away (`"can't throw that away"`). The box's menu closes as the game's does. |
| `menu.act("box_leave")` | A box found with a full bag: leaves the find where it is. |
| `menu.act("trade", offer, give)` | A trade: the partner's `offer` (one of `game.trade.offers`) for `give`, which is either one of Kite's items (one of it) or a list of up to three `{ item, count }`. Works as the trade's screens do once the trade is chosen and confirmed (ask your own question), from either of its lists (`"not now"` elsewhere). Reasons: `"they don't offer that"`, `"nothing offered"`, `"Kite hasn't that many"`, `"not enough"` (worth less than the offer, or a fixed trade's items missing), `"too many"`, `"Kite's items full"`. The game's notices after it, and a party member's thanks, are dialogs as usual. Online, the other player gets the offer to accept, and `on("menu_act")` comes when it's sent. |
| `menu.act("present", item [, count])` | A present to a party member: `count` (1 by default) of Kite's `item`, as the present screen does once chosen and confirmed. Only on its item list (`"not now"`). Their reply and the notice are dialogs. |
| `menu.act("tutorial")` | Does the tutorial's current step (`game.tutorial`): presses the button it waits for, or picks its row (and page) and presses OK, as the player would. `"not now"` while it talks or waits. |
| `menu.act("grunty_feed", food [, count])` | Feeds the Grunty `count` (1 by default) of `food` (an entry of `game.grunty.foods`, or the key item's id), as the feeding screen does once chosen and confirmed (ask your own question). Only on its list (`"not now"`). Reasons: `"not a food"`, `"Kite has none"`, `"Kite hasn't that many"`. How the Grunty takes it comes afterwards, as dialogs. |
| `menu.act("name_next")` | Registration screen: OK on its message (`stage` `"info"`). |
| `menu.act("name_set", field, text)` | Registration screen: puts `text` in as the `"user"` or `"character"` name, as typing it would. Only the grid's characters are allowed (letters, digits, `.,&<>()+-*/:;$|=?!{}'"~^`; `"not allowed"`), up to its `max` (`"too long"`). While typing (`"entry"`). |
| `menu.act("name_enter" [, text])` | Registration screen: the grid's Enter, which finishes the name being typed and moves on to the character name or the question. With `text`, that name is set first (one click for both). |
| `menu.act("name_default")` / `menu.act("name_back")` | Registration screen: the grid's Default (puts the game's own name back) and One Back (from the character name back to the user name). |
| `menu.act("name_confirm", yes)` | Registration screen: YES (`true`) or NO on "Proceed?" (`"confirm"`). |
| `menu.act("option", id, value)` | Options: sets one option (an `id` from `game.options`) as its screen would, at once (volumes are heard, the camera type is taken). `value` is a choice's index from 0, `true`/`false`, or a number in range (`"out of range"`). While the Options menu is open (any of its screens, `"options"`), or with no menu open at all (`menu.can("option")` says when). The change is kept in the save, as the menu's changes are. |

`item` is any table with `category` and `id`: an entry of `game.items`, `game.shop.items` or an
equipment slot's `item`, or the result of `game.item_info(...)`. Key items aren't sold or
discarded, and are used with `use_key_item`.

`"unequip"` (the game has none) always returns `false, "not available"`.
Anything else a menu offers that `menu.act` doesn't name is reached with `menu.choose` through the
menu's own pages. An unknown action is an error.

A mod that replaces the gate's menu (`menu.replace("gate")`) draws all of it itself: Random (three
words of `game.gate.words` the mod picks), New Keyword, Word List (`events`), Warp History
(`recent`) and Other Servers (`towns`), warping with `menu.act("gate", ...)` and
`menu.act("gate_town", ...)`; Cancel closes it. During a warp the gate's page changes (`"new_word"`,
`"servers"`) until Kite leaves. The gate's other pages are the game's questions: release the menu
when `menu.current().page` isn't `"main"` (the hack questions of a protected area, for example), or
the player can only cancel them.

The call returns at once. `ok` is `true` when the action was queued, meaning the runtime's own
checks, based on what the mod can see, passed. Otherwise `menu.act` returns `false` and a reason,
for example `"no click"`, `"menu not open"`, `"locked"`, `"none left"`, `"not that many"`,
`"can't use"`, `"no such skill"`, `"no such item"`, `"not in the party"`, `"not sold here"`,
`"full"`, `"not enough gold"`, `"not on the first page"`, `"unknown words"`, `"can't go there"`,
`"open the Key Items page"`, `"Kite has none"`, `"out of range"`, `"not now"`, `"only in town"`,
`"party full"`, `"already in the party"`, `"can't come now"`, `"can't invite"`,
`"no one to leave"`, `"not here"`, `"not in battle"`, `"only in a town"` or `"busy"`, plus the
reasons given in the table above.

The game runs a queued action at the start of its next menu pass and checks everything again. Its
result comes to the mod that asked as `on("menu_act", function(ev) ... end)`, with
`ev = { action, ok, reason }`. The game adds reasons of its own: `"can't equip"`,
`"already equipped"`, `"no target"`, `"only on Kite"`, `"not in town"`, `"not enough SP"`, and
`"menu not open"` when the menu closed in the meantime. Tools are always passed to the game, so
their reasons are the game's: `"no treasure near"`, `"only in a dungeon"`, `"not in battle"`,
`"not now"`. The next snapshot shows the change.

Online, these are the player's own menu actions, just as when using the menus by hand: the items
and gold come from the player's own game, and an equipment change is sent the way the equipment
menu sends it. Another player in the party can't be equipped (`"another player's"`), as in the menu.

### The party of players (online builds)

These actions are the Online (F4) window's buttons. They need no menu open, only the player's
click, and they act at once (no `on("menu_act")` follows). `player` is an entry of `game.players`,
or its `peer`. `menu.can` takes them too, so a mod can show a button only where it would work.

| Call | |
|---|---|
| `menu.act("party_invite", player)` | Asks the player to join Kite's party. Reasons: `"offline"`, `"not here"` (no such player in the session), `"already in a party"` (Kite's party; nobody can see whether they're in someone else's, so they decline then), `"party full"`, `"not the party's leader"` (only the leader invites). |
| `menu.act("party_leave")` | Leaves the party of players; if Kite is its leader, the party breaks up. Reasons: `"offline"`, `"not in a party"`. |
| `menu.act("party_remove_player", player)` | The leader puts a player out of the party. Reasons: `"offline"`, `"not in a party"`, `"not the party's leader"`, `"not in the party"`. |
| `menu.act("trade_request", player)` | Asks a player to trade, as the game's Party menu's Trade does; the game only trades with players in Kite's party whose characters are in the same place. When they say yes, the game's Trade menus open on their items and the trade goes on as with the game's (`game.trade`, `menu.act("trade")`). Reasons: `"offline"`, `"not in the party"`, `"not here"` (in the party, but elsewhere), `"busy"` (Kite is in a menu or a fight, or a trade is under way), `"no click"`. |

The answer to an invitation comes to every mod as `on("party_invite", function(ev) ... end)`, with
`ev = { peer, name, accepted [, reason] }`, whether a mod, the F4 window or the party menu sent it.
When `accepted` is false, `reason` is `"declined"` (also when they were already in a party),
`"party full"` (it filled up meanwhile) or `"left"` (they left the session first).

The answer to a trade Kite asked for comes the same way, as
`on("trade_request", function(ev) ... end)` with `ev = { peer, name, accepted [, reason] }`,
whether a mod or the game's Party menu asked. When `accepted` is true, their items have arrived and
the Trade menus open. Otherwise `reason` is `"declined"` (they turned it down), `"busy"` (they're in
another trade, or have nothing they can trade) or `"left"` (they left the party first). See
[[Lua_API#events|Events]] for every event.

```lua
for _, p in ipairs(game.players or {}) do
  if menu.can("party_invite", p) and ui.small_button("Invite " .. p.name) then menu.act("party_invite", p) end
end
```

## `dialog`: the message window

The message window's text is in `game.dialog` ([[Lua_game]]). A mod that draws the window itself
moves it on with these functions, only on the player's click or hotkey, one action per click (as
with `menu.choose`). Each returns `ok [, reason]` (`"no dialog"` when none is up, `"no such choice"`,
`"no click"`); the game takes the action the next time it checks the window.

| Function | What it does |
|---|---|
| `dialog.next()` | As OK on it: finishes the typing, goes to the next page, or closes it. |
| `dialog.choose(i)` | Picks choice `i` (1 or 2) of a question, as moving the cursor there and pressing OK would; the question is shown at once if it was still typing. |

`hud.hide("message_window")` hides the game's window while the mod draws its own: the text goes on
as usual, and the game's own OK still works.
