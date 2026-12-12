# Lua API: menu and dialog

`menu` reads the game's open menu and does what its pages do on confirm; `dialog` goes on through the message window. With `menu.replace`, a mod draws a menu its own way while the game's runs underneath. What a menu shows (the shop's goods, the gate's words, the storage) is in [[Lua_game]].

## `menu`: the game's menus

| Function | |
|---|---|
| `menu.current()` → `{ id, page }` or nil | The game's open menu, by name. `id` is the menu (`"personal"`, `"shop"`, `"gate"`, `"save"`, `"storage"`, `"options"`, `"chat"`, `"party"`, `"trade"`, `"box"`, `"target"`, `"data_drain"`, `"tutorial"`, ...), `page` the part of it open (`"main"`, `"items"`, `"skills"`, `"status"`, `"equipment"`, `"buy"`, `"sell"`, `"talk"`, `"words"`, ...). A page reached from another menu (a merchant's Talk) takes that menu's id. One without a name is `"other"`, page `"type_N"`. Two questions a menu asks have pages of their own: `"invite"` (online: another player's party invitation, which opens the Personal menu's party page by itself in a town), `"trade_offer"` (online: another player's offer to trade, asked the same way), `"loot_roll"` (online with `--loot-native`: a loot roll, Need, Greed or Pass) and `"reset"` (Options' Reset, back to the title: its question, then its "are you sure"); `menu.options()` then has the question's words and its choices. A menu that has handed the screen to its own scene isn't open: at the Springs of Myst, once a piece is thrown in, Monsieur's scene is nil (and `game.cutscene`), his question a menu again. |
| `menu.list()` | The menu ids, in the game's order. |
| `menu.replace(id)` | While this mod draws: the game doesn't draw menu `id` (its menu layer is hidden, the party panels with it; the menu still opens, closes and keeps its state). Meanwhile the pad and keys move through ImGui windows (gamepad and keyboard navigation), the mouse goes to them, and the hidden menu gets neither; the player's Cancel button still closes it (not the tutorial's: they have no exit in the game). A replaced tutorial waiting for OK or Action (`game.tutorial` step `"press"`) gets that button's press too (pad, or the key it's on), so the step goes on as in the game's own menu, and on a `"choose"` step OK does the step as `menu.act("tutorial")` does (the row it wants, then OK); the press also reaches ImGui, so a focused button of the mod's that does the step (`menu.act("tutorial")`) shouldn't take the same button. If the mod stops (an error, turned off), the game's menu draws again at once. |
| `menu.release(id)` | Gives it back. |
| `menu.close()` → `bool` | Closes the game's open menu with Cancel, pressed into it until it's closed: each page backs out as Cancel takes it, and the menu leaves through its own exit (a keeper's or merchant's camera put back, the NPC let go). Cancel while a mod draws the menu (`menu.replace`) does the same. The tutorial's menus don't close (Orca's lessons have no exit in the game: closing one skipped it). Only on the player's click, as `input.press`. |
| `menu.act(action, ...)` → `ok [, reason]` | Does what the game's open menu does when the player confirms (below). |
| `menu.can(action, ...)` → `ok [, reason]` | Whether `menu.act` with the same arguments would be taken now: the same checks and reasons, without the click and without acting. `menu.can(action)` alone: whether the action is available in the open menu at all (`menu.can("gate")` at the gate). For `gate_out` and `log_out`, alone: whether the game's menu would offer them here and now (show the button only then). The game checks again when one runs. |
| `menu.options()` → `{ title, items, selected [, page, pages, tabs, current, question, from] }` or nil | The choices the open menu shows now, as the game draws them: its pages (the Personal menu's Skills, Items, ..., Party), a page's own (Party's Add, Remove, Disband), a character's or a merchant's menu (Talk, Buy, Sell), the gate's first page, a yes/no question. For the questions with pages of their own (`menu.current()`'s `"invite"` and `"reset"`), `question` is its words (lines split by `\n`) and, for an invitation, `from` the player who asks; `menu.choose(1)` answers the first choice (Yes, or for a party further in the story, its first way to join). `items` is `{ { label, enabled }, ... }` in the game's order and words, `enabled` false where the game greys it; `selected` the game's cursor (1-based). nil when the open menu isn't a list of choices (an item list, a status page, a keyword column). A tabbed list (the party chat's menu: Skill Usage, Strategy, Members; a town's Strategy and Members) also has `page` (its tab, from 1), `pages`, `tabs` (their names; `title` is the open one's) and `current` (the row in force now: the Strategy in use). Lists of several pages are given as one: Kite's skill lists (the Personal menu's Skills, the tutorial's skills lesson: `type` `"Attack"`, `"Magic"`, `"Recovery"`, `"Strengthen"`, `"Weaken"`) and the tutorial's chat lesson (its orders, tactics and members, `type` the tab's name), each item with `page` (1-5) and `type` (its page's heading); `selected` is 0 while the game's cursor is on an empty page. The Springs of Myst's list of the equipment to throw in is given whole (every piece, though the game's window shows 8), each item with `category`, `id` (for `game.item_info`) and `count`; `menu.choose(i)` throws that piece in (the game asks first), `menu.back()` leaves. |
| `menu.choose(i)` → `ok [, reason]` | Picks choice `i` of `menu.options()` as moving the cursor there and pressing OK would: the menu goes on through its own steps (a page opens, a question comes), and `menu.current()` and `menu.options()` show where it went. Only on the player's click, one a click; the game's result comes as `on("menu_act")` with action `"choose"`. Reasons: `"menu not open"`, `"can't choose that"` (no such row, or greyed), `"no click"`. On a skill list, a skill of another page is turned to first, as L1/R1 would. |
| `menu.back()` → `ok [, reason]` | As Cancel: back one level, or closes the menu at the top. As `menu.choose` for the click and the result (`"back"`). |
| `menu.page(n)` → `ok [, reason]` | A tabbed list's tab `n` (as `menu.options` lists them), as L1/R1 turn it; its rows follow. The player's click only, one a click (`"no pages"`, `"no such page"`). |

### `menu.act`

`menu.act` runs the same code the game's menu runs on confirm, with the same checks and effects
(sounds, the menu closing after a use, the equipment change on the model). It acts only:

- **on the player's click** of one of the mod's widgets, as `input.press`: one action a click;
- **while the menu that does it is open**: `buy` and `sell` in a shop (`menu.current().id ==
  "shop"`), `gate` and `gate_town` on the Chaos Gate's first page (`"gate"`, page `"main"`),
  `option` in the Options menu (`"options"`, any screen), `use_key_item` on the Key Items page
  (`"personal"`, page `"key_items"`), the rest in the Personal menu (`"personal"`, any page), **or
  with no menu open when `game.personal_ready` is true**: the game runs them as its menu would,
  without opening it, so a mod can have a Personal menu of its own (otherwise `"not now"`).

| Call | The game's menu |
|---|---|
| `menu.act("use_item", item [, target])` | Items: use. An item used on someone (a heal, a scroll) goes to `target` (a character's `key`: a party member or an enemy the target menu would list); without one, Kite. Tools: the Fortune Wire goes on the nearest treasure in reach (a Risky Treasure's trap; `target` picks another of the ones the target menu would list), the Sprite Ocarina is used without the menu's question (ask your own). A notice the use brings up (the Wire's "trap removed") is confirmed for the player after a moment, since a replaced menu leaves no way to press OK on it; `game.dialog` shows it meanwhile. The menu closes, as it does. |
| `menu.act("use_skill", skill_id [, target])` | Skills: Kite's skill on `target` (default Kite), as the skill menu and its target list allow; the menu closes. Only Kite's skills: the game's menu uses no one else's. Data Drain has its own scene and isn't available. |
| `menu.act("equip", character, item)` | Equipment: `character` (a party member's `key`) wears `item` from their own items; the old piece goes back to their items. The class and level rules are the menu's. |
| `menu.act("discard", item [, count])` | Discard: `count` (default 1) of a Kite's item. |
| `menu.act("buy", item [, count])` | The shop's Buy: `count` (default 1) of an item it sells (`game.shop.items`), for the shop's price. |
| `menu.act("sell", item [, count])` | The shop's Sell: `count` of Kite's item, for half its price. |
| `menu.act("gate", word1, word2, word3)` | The Chaos Gate's warp, as New Keyword's: the words are texts as `game.gate` lists them, either one of each of `game.gate.words`' three columns, or a triple of `game.gate.recent` or `game.gate.events`. The click is the confirm: the gate's own warp follows (its check of the words: a story refusal closes the menu; a protected area opens the gate's hack questions, page `"hack"`; the party's transfer out; the warp history). Online, the party follows as it does from the menu. |
| `menu.act("gate_town", server)` | The gate's Other Servers: a warp to that server's root town (a `server` of `game.gate.towns`), as its confirm, with the transfer out. |
| `menu.act("party_add", member)` | Party > Add, confirmed: calls `member` (an entry of `game.members`, or its id) as the menu's call does, and they join. Town only, as the menu (`"only in town"`); `"party full"`, `"already in the party"`, `"can't come now"` (not answering calls), `"can't invite"`. The menu's question and their greeting are the mod's to show. |
| `menu.act("party_remove", member)` | Party > Remove, confirmed: the party member (their `key`, or `game.party`'s entry) leaves. Town only. |
| `menu.act("party_disband")` | Party > Disband, confirmed: everyone but Kite leaves. Town only. |
| `menu.act("gate_out")` | Gate Out, confirmed: the screen fades and Kite goes back to the root town (members not in the party leave), as the menu does. Only where the game's menu has it and doesn't grey it: a field's menu (not the story fields', not a dungeon's but the special ones), out of battle, when the story allows it (`"not here"`, `"not in battle"`). Online, the party follows as from the menu. The scene ends with it: `on("menu_act")` comes first. |
| `menu.act("log_out")` | Log Out, confirmed: the screen fades and the game goes back to the log-in screen. In a town (`"only in a town"`). |
| `menu.act("use_key_item", key_item)` | Key Items: its Use. `key_item` is an entry of `game.key_items` (or its id). The Key Items page must be open (`"open the Key Items page"` otherwise): the page moves to the item and presses OK, and goes on with its own checks, notices and questions, as the player's press would. |
| `menu.act("deposit", item [, count])` | Storage: puts `count` (1 by default) of Kite's `item` into it, as its Deposit page does once the count is confirmed. While the storage keeper's menu is open (`"storage"`, any page). Up to 99 of an item there, a free slot for a new one (`"storage full"`, `"too many"`); key items stay Kite's (`"can't store that"`). |
| `menu.act("withdraw", item [, count])` | Storage: takes `count` of a kept `item` (`game.storage.items`' entries) into Kite's items, as its Withdraw page does (`"none there"`, `"Kite's items full"`, `"too many"`). |
| `menu.act("save_card", slot)` | The save screen's card choice: slot 1 or 2 (or a `game.save_cards` entry), as the cursor there and OK; the screen goes on to read it (`game.saves` once it lists the files). `"no card"`, `"not now"` (not at the card choice). |
| `menu.act("save", slot)` | Saves to file `slot` (1-12, or a `game.saves` entry) as the save screen does: the card already chosen, the file chosen, its overwrite question answered Yes (ask your own first), its notices confirmed after a moment. From the save screen's file list, or its card choice before it (`"not now"` elsewhere in it). `on("menu_act")` comes when it's written, or with `"couldn't save"`, `"cancelled"`, `"menu closed"`. |
| `menu.act("box_take", item)` | A full bag at a box: throws all of Kite's `item` away for the find, as the game's list does once confirmed (ask your own question). While `game.box` is there (`"not now"`); key items can't go (`"can't throw that away"`). The box's menu closes as the game's does. |
| `menu.act("box_leave")` | ... leaves the find where it is. |
| `menu.act("trade", offer, give)` | A trade: the partner's `offer` (one of `game.trade.offers`) for `give`: one of Kite's items (one of it), or a list of up to three `{ item, count }`. As the trade's screens do once chosen and confirmed (ask your own question): from either of its lists (`"not now"` elsewhere), `"they don't offer that"`, `"nothing offered"`, `"Kite hasn't that many"`, `"not enough"` (worth less than the offer, or a fixed trade's items missing), `"too many"`, `"Kite's items full"`. The game's notices after it, and a party member's thanks, are dialogs as ever. Online, another player gets the offer to accept (`on("menu_act")` comes as it's sent). |
| `menu.act("present", item [, count])` | A present to a party member: `count` (1 by default) of Kite's `item`, as the present screen does once chosen and confirmed. On its item list (`"not now"`). Their reply and the notice are dialogs. |
| `menu.act("tutorial")` | Does the tutorial's step (`game.tutorial`): the button it waits for, or its row (and page) then OK, as the player's press would. `"not now"` while it talks or waits. |
| `menu.act("grunty_feed", food [, count])` | Feeds the Grunty `count` (1 by default) of `food` (a `game.grunty.foods` entry, or the key item's id), as the feeding screen does once chosen and confirmed (ask your own question). On its list (`"not now"`); `"not a food"`, `"Kite has none"`, `"Kite hasn't that many"`. How it takes it comes after, as dialogs. |
| `menu.act("name_next")` | The registration screen: OK on its message (`stage` `"info"`). |
| `menu.act("name_set", field, text)` | ... puts `text` in as the `"user"` or `"character"` name, as typing it would: only the grid's characters (letters, digits, `.,&<>()+-*/:;$|=?!{}'"~^`; `"not allowed"`), up to its `max` (`"too long"`). While typing (`"entry"`). |
| `menu.act("name_enter" [, text])` | ... the grid's Enter: the name being typed done, on to the character name or the question. With `text`, that name is set first (one click for both). |
| `menu.act("name_default")` / `menu.act("name_back")` | ... the grid's Default (the name back to the game's own), One Back (from the character name back to the user name). |
| `menu.act("name_confirm", yes)` | ... YES (`true`) or NO on Proceed? (`"confirm"`). |
| `menu.act("option", id, value)` | Options: sets one (`game.options`' `id`) as its screen would, at once (the sound's volumes heard, the camera type taken): a choice's index from 0, `true`/`false` or a number in range (`"out of range"`). While the Options menu is open (any of its screens, `"options"`), or with no menu open at all (`menu.can("option")` says when). It's kept in the save, as the menu's changes are. |

`item` is any table with `category` and `id`: an entry of `game.items`, `game.shop.items` or an
equipment slot's `item`, or `game.item_info(...)`'s result. Key items aren't sold or discarded, and
are used with `use_key_item`.

`"unequip"` (the game has none) and `"party_leave"` always return `false, "not available"`.
Everything else a menu offers that `menu.act` doesn't name is `menu.choose` through its own pages. An unknown action is an error.

A mod that replaces the gate's menu (`menu.replace("gate")`) draws all of it itself: Random (three
words of `game.gate.words` the mod picks), New Keyword, Word List (`events`), Warp History
(`recent`) and Other Servers (`towns`), warping with `menu.act("gate", ...)` and
`menu.act("gate_town", ...)`; Cancel closes it. During a warp the gate's page changes (`"new_word"`,
`"servers"`) until Kite leaves. The other pages are the game's questions: release the menu when
`menu.current().page` isn't `"main"` (the hack questions of a protected area, say), or the
player can only cancel them.

The call returns at once. `ok` is `true` when the action was queued: the runtime's own checks,
from what the mod could see, passed. Otherwise `false` and a reason: `"no click"`, `"menu not
open"`, `"none left"`, `"not that many"`, `"can't use"`, `"no such skill"`, `"not in the party"`,
`"not sold here"`, `"full"`, `"not enough gold"`, `"not on the first page"`, `"unknown words"`, `"can't go there"`,
`"open the Key Items page"`, `"Kite has none"`, `"out of range"`, `"not now"`, `"only in town"`, `"party full"`,
`"already in the party"`, `"can't come now"`, `"can't invite"`, `"not in the party"`, `"no one to leave"`, `"not here"`,
`"not in battle"`, `"only in a town"`, `"busy"`. The game runs a queued action at the
start of its next menu pass and checks everything again. Its result comes to the mod that asked as
`on("menu_act", function(ev) ... end)`, `ev = { action, ok, reason }`, with the game's reasons too
(`"can't equip"`, `"already equipped"`, `"no target"`, `"not in town"`, `"not enough SP"`, `"no treasure
near"` and `"only in a dungeon"`, `"not in battle"`, `"not now"` for the tools, `"menu not open"` when it closed
since). Tools are always passed to the game, so their reason is the game's. The snapshot after it shows the change.

Online, these are the player's own menu actions, as with the menus by hand: items and gold are
Kite's own game's, and an equipment change is sent the way the equipment menu's is. Another
player in the party can't be equipped (`"another player's"`), as in the menu.

## `dialog`: the message window

What the game's message window says is `game.dialog` (above). A mod that shows it its own way goes
on with these, on the player's click or hotkey only, one a click (as `menu.choose`). Each returns
`ok [, reason]` (`"no dialog"` with none up, `"no such choice"`, `"no click"`); the game takes it
on its next check of the window.

| Function | What it does |
|---|---|
| `dialog.next()` | As OK on it: finishes the typing, or goes to the next page, or closes it. |
| `dialog.choose(i)` | A question's choice `i` (1 or 2), as moving the cursor there and OK; shown at once if it was still typing. |

`hud.hide("message_window")` hides the game's window while the mod draws its own: the text goes on
as ever, and the game's own OK still works.
