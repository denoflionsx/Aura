# Lua API: chat

`chat` lets a mod draw its own window for the online chat. Online builds only (`chat` is nil
elsewhere).

The runtime keeps the keyboard side: T opens the chat, the game's keyboard is blocked while it's
open, and Esc closes it, whichever window shows it.
A mod that replaces the overlay's chat window draws it and sends what the player typed.

| Function | |
|---|---|
| `chat.active()` | True while an online session is running. |
| `chat.is_open()` | True while the chat is open (the player opened it and hasn't closed it). |
| `chat.just_opened()` | It opened this frame: focus the text box (`input_text`'s `focus`). The key that opened it is dropped. |
| `chat.open()` → `bool` | Opens it as T does: the game's keyboard is blocked, `just_opened()` is true next frame, Esc closes it. Only for the player's click, once (a chat window's "click to chat" box). False when it can't open now (no session, or the mail or the board is open) or no click asked. |
| `chat.close()` | Closes it, as Esc. |
| `chat.log()` | The last lines, oldest first: `{ seq, name, text, self, time }`. `seq` counts up across the session; `time` is when it came in, `{ hour, minute, second }` of the computer's clock (lines from before the mod loaded carry theirs too). Each has `channel`: `"all"` (everyone), `"party"` (Kite's party only) or `"tell"`. A private line (a tell) also has `tell = true`: a tell sent to you has the sender in `name`; one you sent has `self = true` and the recipient in `to`. `staff` is `"moderator"`, `"gm"` or `"admin"` for a dedicated server's staff, and nil for everyone else. Lines from `"*"` are the game's own notes (about the party, or a tell that couldn't be sent). |
| `chat.say(text [, channel [, opts]])` → `ok [, reason]` | Sends a line as the overlay's Enter does (with the bubble over Kite) and closes the chat. With `opts.keep_open = true` the chat stays open instead: the game's keyboard stays blocked and `just_opened()` is true next frame, so your box takes the keyboard back for the next line (close it yourself on an empty Enter with `chat.close()`; Esc closes it as always). A table in `channel`'s place is `opts`. `channel`: `"all"` (everyone in the session, the default) or `"party"` (only the players in Kite's party: they get the line and the bubble, no one else does; when Kite isn't in one it returns false, `"not in a party"`). The overlay's box sends to the party with `/p text`, to everyone with `/s text` or plain text. Only for the player's action: Enter in one of the mod's boxes (`entered`) or a click; one line each. Printable ASCII, at most 70 characters: other text is refused, not changed. |
| `chat.tell(name, text [, opts])` → `ok [, reason]` | A private line to one player in the session, by name (any case), as `chat.say` (the player's action, printable ASCII, 70 characters, the chat closed after it unless `opts.keep_open`) but with no bubble: it comes to them, and to your own log, as a line with `tell = true`. `"no such player"`, `"that's you"`, `"offline"`, `"not a chat line"`, `"no click"`. The overlay's own chat box sends one with `/tell name text` (or `/t`). |
| `chat.channels()` | The channels a line can go to now: `{ "all" }`, with `"party"` while Kite is in a party with other players (empty with no session). |
| `chat.replace()` | This frame, the overlay doesn't draw its chat window. Call it every frame: if the mod stops, the overlay's window is back. |

`on("chat", function(line) ... end)` runs for each new line, with the same fields as `chat.log()`'s
lines.
