# Running imoq_mmo: the admin's guide

`imoq_mmo` is Aura's dedicated server. It runs towns, fields, dungeons and story bosses
for all four volumes and handles combat and player data. Players join from Aura.
See the [server design](mmo-server.md) and [Lua scripting guide](#scripts).

Contents:

- [Starting it](#starting-it)
- [Options](#options)
- [Folders](#folders)
- [Players joining](#players-joining)
- [A lobby listing](#a-lobby-listing)
- [Browser players (WebSocket)](#browser-players-websocket)
- [The console](#the-console)
- [Staff: moderators, game masters, admins](#staff-moderators-game-masters-admins)
- [Blocked players and reports](#blocked-players-and-reports)
- [The admin panel](#the-admin-panel)
- [Characters, saves and backups](#characters-saves-and-backups)
- [Metrics and logs](#metrics-and-logs)
- [Scripts](#scripts)
- [Updating](#updating)
- [Limits](#limits)
- [Troubleshooting](#troubleshooting)

---

## Starting it

Download the `Aura-server-<version>-<platform>` archive for your server.

| OS | x64 | ARM64 |
| --- | --- | --- |
| Windows | `windows-x64.zip` | `windows-arm64.zip` |
| Linux | `linux-x64.tar.gz` | `linux-arm64.tar.gz` |

The archive includes `imoq_mmo` (`imoq_mmo.exe` on Windows), `imoq_mmo_lobby`,
`imoq_mmo_bot`, this guide, `imoq_mmo.ini.example` and the license notices.

1. **The game data, once.** In the server's folder, name your own disc image of .hack//Quarantine
   (Vol. 4, US, `SLUS-20564`), or the folder it's in:

   ```
   imoq_mmo --build-base quarantine.iso
   ```

   It writes `base.zip` (about 3 MB, in a few seconds), holding only what the server reads: the
   game's number tables, the event scripts, the maps' walls and places, and the enemies' timings,
   with no pictures, models, sounds or dialogue. Quarantine's disc has all four volumes' data, so the
   other discs aren't needed, nor is the disc image once it's made. Another name or place:
   `imoq_mmo --build-base quarantine.iso OTHER.zip`, with `base` set to it.

   It can be made from the game's own `base.zip` too (gigabytes, made by the game):
   `imoq_mmo --build-base GAME/base.zip base.zip`. Given that one as its `base`, the server makes
   its own from it, as `server-base.zip` in the data folder. The game can't use the server's.
   Keep both to yourself: they're made from your disc.
2. **Options.** Copy `imoq_mmo.ini.example` to `imoq_mmo.ini` and set at least `name` (and
   `lobby` to be listed). `base = base.zip` is already there.
3. **Start it** from that folder:

   ```
   imoq_mmo
   ```

   It logs where it listens, the game data's fingerprint and the mods players must have, then
   `console: help lists its commands`. Ctrl-C (or `stop`) stops it cleanly.
4. **Open UDP port 47267** for the game. Open TCP 47267 only for
   [browser players](#browser-players-websocket) connecting directly.

## Options

Every option works on the command line (`--port 47300`) and in the options file (`port = 47300`,
the same names without `--`). The command line wins over the file. The file is `imoq_mmo.ini` in
the folder the server starts in, or the one `--config FILE` names (then it must exist). In the
file, `#` and `;` start comment lines, switches take `true` or `false`, and `mods` may repeat. An
unknown option stops the server with the file's line number.

| Option | Default | What |
|---|---|---|
| `base FILE` | `base.zip` | the game data `--build-base` made (or a folder `imoq --unpack DIR` wrote) |
| `mods DIR` | none | a mod everyone plays with; repeat in load order. Players need the same ones. Weapons a mod adds (`weapons.json`) are listed in the log as the server starts |
| `name NAME` | `Aura` | the session's name in the lobby and players' games |
| `bind IPv4` | `0.0.0.0` | local address for the game's UDP listener |
| `port N` | 47267 | UDP port players join on |
| `max-players N` | 15 | the most players at once |
| `channel-size N` | 50 | players per copy of a town ([below](#a-lobby-listing)) |
| `lobby ADDR[:PORT]` | none | list the session on a lobby server (UDP 47268 unless given) |
| `public-ws URL` | none | the address browsers join at, as the lobby shows it ([below](#a-lobby-listing)) |
| `ws-bind IPv4` | `bind` | local address for the WebSocket listener |
| `ws-port N` | `port` | TCP port for browser players |
| `no-websocket` | false | take no browser players |
| `panel-port N` | off | the [admin panel](#the-admin-panel)'s TCP port (47270 is a good one; 0: off) |
| `panel-bind IPv4` | 127.0.0.1 | the address it listens on: this machine's alone |
| `webhook URL` | none | a Discord webhook for [messages to everyone](#messages-to-discord) |
| `webhook-joins` | false | who comes and goes is posted there too |
| `progress-webhook URL` | `webhook` | a Discord webhook for story bosses beaten and volumes finished |
| `staff-webhook URL` | none | a Discord webhook for the staff's channel |
| `discord-bot-token`, `discord-channel`, `discord-chat`, `discord-role` | none (`discord-chat`: `both`) | the game's chat joined with a Discord channel ([below](#chat-with-discord)) |
| `data DIR` | `mmo-data` | what the server writes: the database, backups, its identity |
| `content DIR` | `server-content` | the Lua scripts' folder |
| `enemies N` | 6 | field enemies per field |
| `respawn SECONDS` | 300 | how long after a field's wandering enemies are beaten they come back, once nobody is near. Magic portals stay cleared until everyone has left the field, as in the original |
| `no-keep` | false | players keep their own characters instead of the server keeping them. Their stories still run here, from the save their game shows when they enter The World |
| `fresh-characters` | false | a new character must be [a New Game's](#characters-saves-and-backups), not made from a save the player already has |
| `hosted` | false | run by a player's game while it hosts: stops when its standard input closes, and the lobby lists it as a player's game |
| `no-mod-sharing` | false | don't send this server's mods to players who haven't them ([below](#sending-mods-to-players)) |
| `mod-sharing-speed KB` | 2000 | how fast mods are sent, in KB a second for everyone together (50 to 100000) |
| `any-content` | false | let in players whose game data differs (testing only) |
| `log-rolls` | false | every player hit's roll in the log: the draw, the bonus and its parts (hit, the skill's, the enemy's evasion), hit or miss. For checking miss streaks; the console's `rolls on` and `rolls off` switch it while running |
| `backup-hours H` | 6 | back up the data folder every H hours (0: never) |
| `backups N` | 8 | backups kept |
| `metrics SECONDS` | 60 | write `metrics.json` that often (0: never) |
| `log FILE` | none | a log file besides the console |
| `log-mb N`, `logs N` | 10, 5 | rotate the log file at N MB, keeping N old ones |
| `no-update-check` | false | don't look for a newer version at start and every 6 hours |
| `update-auto` | false | install newer versions by itself, whenever nobody is on |
| `update-url URL` | the project's | where to look: a `server-update.json` (https) |
| `update-ca FILE` | none | a certificate to trust for it, when it isn't a public one's |
| `moderator-commands LIST`, `gm-commands LIST`, `admin-commands LIST` | [below](#staff-moderators-game-masters-admins) | the commands of each role, in place of its usual ones |
| `frames N` | 0 | stop after N frames, 60 a second (tests) |
| `config FILE` | `imoq_mmo.ini` | the options file (command line only) |

### Sending mods to players

A player who joins without the server's `mods` is asked whether to get them. The game then starts again
with them and joins; the player's own mods are back at the next start. Nothing needs setting up: it
goes over the server's own port, and takes no player's place.

- Sent: what must match (tables, weapons, the world, the story), and the looks and wording in the same
  mods. Never sent: UI mods, sounds, movies, texture packs and programs.
- A mod must hold unpacked files (`DATA/DATA.BIN/...`, `TEXT/*.json`, `weapons.json`, `bodies.json`).
  One that replaces a whole packed file or a program can't be sent, and then none are: the log says
  which file as the server starts.
- At most 256 MB, packed. Share only mods you may pass on.
- The log says `mods for players without them: ...` at the start, and when a player got them.

## Folders

```
imoq_mmo(.exe)
imoq_mmo.ini                 your options (an update keeps it)
base.zip                     the game data (base), from --build-base
server-content/              your scripts (content), *.lua in name order
mmo-data/                    written by the server (data): back it up
    mmo.db                   the database: accounts and kept characters, stories, the board,
                             the scripts' player data (SQLite)
    panel-key.txt            the admin panel's key, when it's on (not in backups)
    link-code.txt            the last link code the console made (not in backups)
    panel-invite.txt         the last invite the console made for it (not in backups)
    server_id                this server's identity: keep it, or every player starts over
    metrics.json             the numbers now (metrics)
    backups/<time>/          backups (backup-hours, backups)
```

`mmo-data/` is everything the server knows. Deleting `server_id` makes it a new server to every
player's game: their keys for it stop matching and they start again from their own saves.

## Players joining

Players run exactly the server's version (games and servers built from the same commit) with the same
game data and mods. They join from the game's The World menu: by address (`ADDR` or
`ADDR:PORT`), or from a lobby's list; or with `imoq --join ADDR[:PORT]`. A player with another
version is turned away with both versions named ("different game version: the server runs ..., yours
is ..."), and one whose game data differs with what differs ("different game data: mods the server
plays with: ...; yours: ...").

## A lobby listing

`lobby = ADDR` lists the session on a lobby server (UDP 47268 unless `ADDR:PORT`). Players' games
look at `dothack.online` unless they set another. The server
registers every 2 seconds from its game socket, so the lobby learns the address the internet
sees, and opens its router toward each player the lobby introduces (UDP hole punching). The log
says `lobby: listed (session N)` once the lobby has answered.

The lobby is `imoq_mmo_lobby [--bind IPv4] [--port N] [--ws-port N] [--no-websocket] [--official IP ...]` (in
this archive; UDP 47268 by default). Games list servers first and mark them as servers; a
server registering from an address `--official` names is listed first of all as the official
one (`127.0.0.1` when the server runs on the lobby's machine with `lobby = 127.0.0.1`). The
lobby logs `listed NAME at ADDR (session N, the official server)` for it. Browsers list over a WebSocket at `/lobby` on the same port number (TCP;
behind a TLS proxy as `wss://SITE/lobby`, the way the game's `/imoq` is), and hosting games'
listings work in it too. It shows player counts past 255 and each session's browser address.

`public-ws URL` (e.g. `public-ws = wss://example.org/imoq`) is the address browsers join at, as
the lobby's listing shows it. Leave it out when browsers can't reach the server: the listing then
says they can't join (nothing is guessed: behind a proxy the server can't know its public
address, and an https page can't open `ws://`).

Names are unique on a server: the first account to play with a character's name keeps it, and
later players with the same name are shown to everyone as `NAME#2`, `NAME#3`, ... (they're told
so once). The claims are in mmo.db (`names`); a player keeps theirs across visits.

`channel-size N` (default 50): a town takes this many players per copy (channel) before
newcomers are put in another; players choose a channel at the town's gate or in town, and a
party always shares one.

`max-players N` (default 15) is the most players at once. Each game sees its party and the
players nearest it ([wire-protocol.md section 7](wire-protocol.md)), so the number isn't bound
by what one game can show.

## Browser players (WebSocket)

Browser players connect to `ws://HOST:47267/imoq`. By default, WebSocket uses the game's
address and port over TCP. For HTTPS pages, use a reverse proxy to serve `wss://`.

For Caddy or nginx on the same machine, set `ws-bind = 127.0.0.1` in `imoq_mmo.ini`.
This keeps the proxy working even when `bind` names a specific LAN or public address.
If you change `ws-port`, update the proxy's destination port too.

**Caddy** can obtain the certificate automatically.

```
play.example.org {
    reverse_proxy /imoq* 127.0.0.1:47267
}
```

For **nginx**, put this inside the HTTPS `server` block.

```
location /imoq {
    proxy_pass http://127.0.0.1:47267;
    proxy_http_version 1.1;
    proxy_set_header Upgrade $http_upgrade;
    proxy_set_header Connection "upgrade";
    proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
    proxy_read_timeout 1h;
}
```

Browser players then use `wss://play.example.org/imoq`. Each connection is its own player, even
behind one proxy; the proxy's `X-Forwarded-For` only goes into the log
(`NAME joined as player N (WebSocket, from ADDR ...)`). `no-websocket` turns it off.

## The console

The server reads commands from its standard input (the terminal it runs in):

| Command | What |
|---|---|
| `status` | uptime, players, places, frame times |
| `rolls on` / `rolls off` | each player hit's roll in the log, or not (as `log-rolls`): a hit needs a draw of 95 or more, or a draw of 5 or more that reaches 50 with the bonus |
| `players` | who is on, and where |
| `say TEXT` | a line in every player's chat, from the server |
| `kick`, `warn`, `mute`, `ban`, `role`, `give` ... | the staff's commands, all of them ([below](#staff-moderators-game-masters-admins)) |
| `save` | write the stories and the scripts' player data now (the rest is written as it changes) |
| `backup` | back up the data folder now |
| `stop [SECONDS]` | stop, warning players first when given time; `cancel` takes it back |
| `restart [SECONDS]` | validate and reload options, base and mods on restart. Warns players 60 seconds ahead by default. Restarts immediately if empty and no delay was specified. `cancel` aborts a pending restart |
| `update [SECONDS]` | install the newest version and start again with it ([Updating](#updating)): players are warned a minute before, or the time given; `cancel` takes it back |
| `update check` | only look for a newer version |
| `update auto [SECONDS]` | look every 5 minutes and install new versions by itself, players warned that long before (60 seconds if not given; at once with nobody on). Kept in the data folder. `update auto off` stops it |
| `reload` | load every script again, from a fresh state |
| `lua CODE` | run a line of Lua in the scripts' state; an expression's value is logged |
| `characters [NAME]` | the characters kept here (the 50 last saved, or those whose name or account starts so): `ACCOUNT/SLOT`, name, level, class, volume, last saved, the account's devices |
| `delete WHO` | delete a character; it can be put back for 30 days. WHO is a character's name or its `ACCOUNT/SLOT` |
| `rename WHO NEW NAME` | give a character another name: up to 14 of the characters the game's own name entry has, and nobody else's. Its player must be off. For a name with spaces, WHO is its `ACCOUNT/SLOT` |
| `delete-account WHO` | delete the whole account of a character for good, at once: every character (those deleted before too), its devices, role and mute. Its player must be off. Only a backup has them after. A banned account keeps its ban and devices, so its player can't come back as someone new |
| `deleted`, `restore NUMBER` | the deleted ones, and putting one back (in its slot, or the account's first free one) |
| `rollback WHO [BACKUP]` | the character as a backup has it (the newest, or the one named); as it was goes to the deleted ones |
| `code WHO` | a code that opens the character's account on one more device, for a day or until the server stops: for a player who lost their key. It goes into `link-code.txt` in the data folder, not into the log |
| `forget WHO` | no device opens that account any more (a stolen key): give its player a `code` after |
| `panel-admins`, `panel-invite NAME`, `panel-remove NAME` | the [admin panel's logins](#admins-own-logins): list, add or start over, take away |
| `help` | list these |

Ctrl-C, closing the terminal, or a service manager's stop (SIGTERM) stops it cleanly too: it
saves, says goodbye to the players, and exits. A third signal exits at once, without saving.

## Staff: moderators, game masters, admins

An account can have a role. Its player then types server commands in the game's chat, with a `/`
in front: `/kick Elk spamming`. Only the server sees the line, and the answer comes to them alone.
The role is the account's: all its characters and linked devices have it, and it lasts until you
take it away. Current clients show `[MOD]`, `[GM]` or `[ADMIN]` on the player's nameplate and in
chat. The server strips these prefixes from character names and supplies the actual role.

Make the first ones at the console, by a character's name:

```
role Elk admin
role Orca moderator
role Orca player        (takes it away)
```

| Role | Its commands (each also has those above it here) |
|---|---|
| `moderator` | `players`, `warn WHO TEXT`, `kick WHO [WHY]`, `mute WHO [TIME] [WHY]`, `unmute WHO`, `mutes`, `reports [NUMBER [done]]` ([below](#blocked-players-and-reports)), `unlink WHO` (from their [Discord account](#linked-accounts)) |
| `gm` (game master) | `say TEXT`, `ban WHO [TIME] [WHY]`, `unban WHO`, `bans`, `item TEXT` (finds items), `give WHO ITEM [COUNT]`, `gifts [NUMBER cancel]` (what waits for players who weren't on), `chest WHO [explosion\|1\|2\|any\|treasure]` (a box in front of them), `teleport WHO` (go to them), `summon WHO` (bring them) |
| `admin` | `role WHO ROLE`, `staff` (who has a role), `stafflog [COUNT]`, `characters`, `status`, `save`, `backup`, `stop [SECONDS]`, `restart [SECONDS]`, `update check`, `update [SECONDS]`, `update auto`, `cancel` |

- `/help` lists a player's own commands; `/help mute` says how one is used. Every player has
  `/block`, `/unblock`, `/blocks` and `/report`. Without a role, the staff's are no command.
- WHO is a character's whole name (spaces are fine), on or not; or a number from `players`.
- TIME is `30m`, `2h`, `7d` or `forever`. Left out, a mute lasts 30 minutes and a ban until it's
  lifted.
- ITEM is an item's name or its code: `/give Elk Wrist Band 2`.
- **`give`** works whether or not the character is being played. If not, the server holds the item and
  hands it over a few seconds after they next enter The World. If their bag is full then, it waits
  until there's room. `gifts` lists what is waiting, up to 40 for each character, and
  `gifts NUMBER cancel` takes one back. To someone who is on, an item that doesn't fit is lost.
- Nobody can act on someone of their own rank or above, or give a role as high as their own: only
  the console and the [admin panel](#the-admin-panel) make admins.
- **`chest`** puts a box 300 in front of a player in a field or dungeon the server runs, as an
  enemy leaves one: a Risky Treasure whose trap is the explosion (the default), trap `1` or `2`
  (its spells), or `any` (rolled as usual), or `treasure` for a plain one. It holds what a box
  there would. For testing traps and loot: `/chest Elk explosion`.
- **`teleport` and `summon`** move one player to another's position, including their town channel,
  field or dungeon room. The move waits for scenes to finish. The server reports arrival or times
  out after 100 seconds. The moved player leaves their party unless joining a party member. In a
  dungeon they use the destination party's instance until they return to town. Story areas cannot
  be destinations. `summon` can bring a player out of a story area outside a boss fight. Use clients
  that support staff moves.
- A **mute** stops chat, private and party lines, mail and the board. A **ban** keeps the whole
  account out, all its characters and devices; a player new to the server from the same internet
  address is turned away too while it lasts (accounts the server already knew there aren't).
  Addresses that many could share (a home network's, a proxy's, browser players') don't count, and
  someone set on it can still come back from another address.
- What staff did is kept: `stafflog` at the console (the last 20,000 commands), and the log.

`code`, `forget`, `delete`, `delete-account`, `deleted`, `rename`, `restore`, `rollback`, `rolls`,
`reload`, `lua` and the `panel-...` commands are console-only (the admin panel does some of them).
`update` installs releases from the configured `update-url`. Omit `update` or `restart` from
`admin-commands` to reserve it for the console.

To move commands between roles, name a role's whole list in the options file; it takes the place of
that role's usual one, and a command in no list is the console's:

```
moderator-commands = players, warn, kick, mute, unmute, mutes, reports, unlink, ban, unban, bans
gm-commands = say, item, give, gifts, chest, teleport, summon
```

Roles need the server to keep characters (not `no-keep`). The role goes with the account's key:
a GM should keep their `server-keys.txt` and link codes to themselves. If one gets out, take the role
away, then `forget` the account.

## Blocked players and reports

Any player can block or report another: by their name in the chat, in the Online window (F4), or by
typing it. Before their first chat line, mail or post, a player's game shows terms of use to accept.

| A player types | |
|---|---|
| `/block NAME` | they get no more chat, private or party lines, mail, board posts or party invitations from that player, who isn't told |
| `/unblock NAME`, `/blocks` | takes it back; lists whom they blocked |
| `/report NAME WHY` | sends the staff a report |

A block is the account's, for all of its characters and devices, and covers all of the other's. It
hides words, not the character: they can still meet, fight and trade in a party. `[Discord] NAME`
blocks and reports someone who writes from Discord.

A report has the reason and what the player wrote in the last hour that the one reporting could read:
lines to everyone, and those to them. It is the server's own copy, kept in memory only until someone
reports. Staff with `reports` are told in the game when one comes in:

- `/reports` lists those waiting, `/reports 12` shows one, `/reports 12 done` closes it.
- The panel's **Reports** page shows them in full, with links to both accounts.
- `staff-webhook` gets the two names and the number. The log gets the number only, as does the
  console's `reports`: what was written stays out of both.
- Nobody can read a report about themselves or someone of their rank or above. The panel shows all.

A player can make five reports in ten minutes. Closed reports are deleted after 90 days. If you set
`moderator-commands` yourself, add `reports` to it: otherwise only the panel shows them.

## The admin panel

A web page for managing the server's accounts and characters and seeing its open fields and
dungeons. It is off by default; add this to `imoq_mmo.ini` and restart the server:

```ini
panel-port = 47270
```

Then open `http://127.0.0.1:47270/` on the server's machine and sign in with the key in
`panel-key.txt`, in the data folder. The server makes the key the first time. For a key of your own,
put it in that file (16 characters or more) and restart; delete the file for a new one. The key works
on the server's machine only, or through an SSH tunnel to it. Everyone else signs in with
[a login of their own](#admins-own-logins). A sign-in lasts 12 hours, or until the server restarts.

| Page | Shows | Can |
| --- | --- | --- |
| Players | who is online, where, in whose party, ping | kick |
| Fields and dungeons | every open place: players, enemies, boxes, boss; a map of each; towns and channels | |
| Accounts | accounts by character name or account, staff, banned, muted | change role, warn, kick, mute, ban, unlink from Discord, make a link code, forget devices, delete for good (offline) |
| A character | level, class, GP, equipment, bag, key items, story | give an item; rename, roll back to a backup, delete (offline) |
| Deleted characters | the last 30 days' | restore |
| Reports | what players [reported](#blocked-players-and-reports) | close |
| Staff record | what staff did, in chat and here | |
| Admins (with the key only) | who has a login | invite, start over, remove |

It can also message everyone and start a backup. What it does is the same as the
[console's commands](#the-console) and goes in the staff record as "the panel", or as "NAME on the
panel" for an admin's login. A character's page
shows it as last saved, which can be a little behind while it's played. Lua, stopping, restarting and
updating stay with the console.

### Admins' own logins

An admin signs in with a name, a password they choose and a 6-digit code from an authenticator app
(Google Authenticator, Aegis, 1Password, any that does time-based codes). To add one:

1. Sign in with the key and choose *Admins*, *Invite an admin*. Or type `panel-invite NAME` at the
   console: the code goes into `panel-invite.txt` in the data folder, not into the log.
2. Send them the code privately. It works once, for a day.
3. They open the panel, choose *I have an invite code*, scan the QR code with their app (or
   type the key under it), and set a password of 12 characters or more.

A login can do everything on the panel except manage logins. It has nothing to do with a player's
role in the game. *Remove* (`panel-remove NAME`) signs them out at once. For a forgotten password or
a lost phone, *Start over* (`panel-invite NAME` again) ends the old login and makes a new code.

Each code of the app works once. After 10 wrong tries from one address, or 20 at one name, sign-ins
from there or to that name are refused for 15 minutes; the key still works on the server's machine.
Passwords are kept only as a salted hash (PBKDF2). Sign-ins and the addresses they came from are in the
staff record, not in the log.

### Opening it to the internet

Leave `panel-bind` as it is and put a web server with HTTPS in front, on the same machine. In nginx,
inside a `server` block that has a certificate:

```nginx
location /aura-admin/ {
    proxy_pass http://127.0.0.1:47270/;
    proxy_set_header Host $host;
    proxy_set_header X-Forwarded-For $proxy_add_x_forwarded_for;
    proxy_set_header X-Forwarded-Proto $scheme;
}
```

The panel is then at `https://your-site/aura-admin/`. `X-Forwarded-For` matters: without it the panel
takes every visitor for one, and one person's wrong tries lock all out. Over plain `http` the page
refuses sign-ins. Don't forward port 47270 itself in your router or firewall.

To reach it without a web server, use an SSH tunnel and open `http://127.0.0.1:47270/` on your own
machine; the key works there:

```
ssh -L 47270:127.0.0.1:47270 you@your-server
```

`panel-bind = 0.0.0.0` opens it to your own network over plain HTTP, for logins only; use it only on a
network you trust.

## Messages to Discord

The server can post to Discord channels through webhooks. No bot is needed. In Discord, open the
channel's settings, then **Integrations > Webhooks > New Webhook > Copy Webhook URL**, and put it
in `imoq_mmo.ini`:

```
webhook = https://discord.com/api/webhooks/...
webhook-joins = true
progress-webhook = https://discord.com/api/webhooks/...
staff-webhook = https://discord.com/api/webhooks/...
```

| Option | What it posts |
|---|---|
| `webhook` | the server opening, stopping and restarting (with the warning before it), story bosses beaten and volumes finished, with the players' character names. A boss's name is hidden until clicked |
| `webhook-joins` | in the same channel, who enters The World and who leaves, and how many are on |
| `progress-webhook` | story bosses beaten and volumes finished, in a channel of their own. Then they no longer go to `webhook`. Left out, they do |
| `staff-webhook` | what staff did in the game's chat, on the console and on the panel, sign-ins to the panel, banned players turned away, places and scripts that failed, failed backups, new server versions |

Use any of them, each alone or together. Give `staff-webhook` a channel only your staff can see: it names players and
says why they were banned or muted.

Keep the addresses to yourself: whoever has one can post to its channel. The server's log never
shows them, nor do the messages ever hold a player's or admin's IP address, a link code or what
players say in chat (joining the chat with a channel is separate: below). Put them in the options file, not on the command line, where other programs on
the machine can read them. If one gets out, delete that webhook in Discord and make another.

Messages sent close together are joined in one. When Discord can't be reached, the server goes on
and tries again later, keeping the latest 100 lines. When a webhook has been deleted, the log says
so and the server stops using it. The server needs `curl`, as its updates do.

## Chat with Discord

The server can join the game's chat with a Discord channel. What players say to everyone shows in
the channel under their character's name, and what's said in the channel shows in every player's
chat as `[Discord] NAME`. This needs a bot of your own; webhooks can't read a channel.

1. At [discord.com/developers](https://discord.com/developers/applications), choose **New
   Application** and name it (the bot's name in the channel).
2. Under **Bot**, turn on **Message Content Intent**. Without it the bot can't read what's said.
   Then **Reset Token** and copy the token.
3. Under **OAuth2**, in the URL generator, tick **bot**, then **View Channels**, **Send Messages**
   and **Read Message History**. Open the address it makes and add the bot to your Discord server.
4. In Discord's own settings, under **Advanced**, turn on **Developer Mode**. Right-click the
   channel and choose **Copy Channel ID**.
5. Put both in `imoq_mmo.ini` and restart the server:

```
discord-bot-token = ...
discord-channel = 123456789012345678
```

| Option | |
|---|---|
| `discord-bot-token` | the bot's token. Nothing is joined without it |
| `discord-channel` | the channel's ID |
| `discord-chat` | `both`, or one way only: `to-discord` or `to-game` |
| `discord-role` | a role's ID, given to players who [link their account](#linked-accounts). Optional |

- **What never goes to Discord:** party chat, private messages, mail, commands, and what a muted
  player types. Players are told on entering The World that the chat is shown on Discord.
- **What Discord can do in the game:** show text, nothing else. A command typed there is only text.
  Pictures, files and links are left out, long messages are cut to two lines, letters the game can't
  show are dropped, and of a burst only the newest few show.
- **Game to Discord:** nobody can be pinged from the game, `@everyone` included, and links don't work.
- **Moderation:** `mute` and `ban` work on players, and on what they write on Discord if they linked
  their account. Everyone else there is moderated on Discord, with the channel's own permissions and
  slow mode.

Messages from Discord take a few seconds. Whoever has the token controls the bot: keep it to
yourself, in the options file and not on the command line. The log never shows it. If it gets out,
use **Reset Token** again. When Discord refuses the bot, the log says why and the server goes on
without it until it starts again.

### Linked accounts

A player can link their Discord account to their account on the server:

1. They type `/discord` in the game and get a code such as `LINK-ABCD-EFGH`, good once and for 10
   minutes.
2. They post it in the joined channel. The code isn't shown in the game, and the bot answers that
   they're linked (with `to-game`, only the game says so).

What they then write on Discord shows in the game as `[Discord]` and the name of the character they
last played. Someone not linked whose name is also a character's has a `?` after it. While an account
is muted or banned, what its player writes on Discord doesn't show in the game, and they can't unlink.

- `/discord off` removes the link. So does `unlink WHO` (moderators and up), and the account's page on
  the admin panel, which also shows which Discord account it is.
- The link opens nothing: nobody can sign in with it. The code can't be used to open an account, and a
  device's link code isn't one of these.
- The server keeps the Discord account's ID and name in its database and nowhere else, never in the
  log. They are deleted with the link, or with the account (a banned account keeps its link).
- One Discord account goes with one account here. A new link takes the old one's place.

To give linked players a role on Discord, make one there, right-click it under the server's settings,
**Roles**, choose **Copy Role ID** and set `discord-role`. The bot needs the **Manage Roles**
permission, and its own role must stand above that one in the list. The role is taken away when the
link ends. Players linked before you set it get it when they link again.

Linking needs a server that reads Discord (not `to-discord`) and keeps characters (not `no-keep`).

## Characters, saves and backups

By default the server keeps players' characters (`characters kept here` at start): the first
time a player joins, their character comes from their save and is kept in `mmo.db`; from then on
they play the server's copy and save there. The save screen also puts a copy on their own memory card;
it never goes back over the server's, but a new slot can be started from it, like from any other save, with its items and level
(`fresh-characters` stops that: see Slots). Their game also sends their character
by itself, within seconds of items, GP or equipment changing, and the server makes both halves of a
trade itself, so leaving without saving brings nothing back. Their story is the server's too:
it runs each player's (and a party's leader's) story itself. `no-keep` lets players bring their
own characters each time instead. A save is checked: items the
game has, 1 to 99 of each, levels, GP and equipment in the game's ranges, and, after the first, the
same character; a refused save tells the player why and the kept one stays.

**Slots.** Each account has 8 characters, completely separate: items, story, mail, name and the
scripts' data are each character's own. After joining, the player chooses one, starts one in an
empty slot (from the save they have loaded: New Game at the title for a fresh one) or deletes one
(by typing its name). With `fresh-characters` on, a new one must be a New Game's that hasn't gone
anywhere yet: level 1, no EXP, the starting gear, GP and items, nothing stored, the story not begun.
The character screen says so when the player's save isn't one, and the server refuses it. Nobody can
then bring items or levels in, or copy a character they play here. Characters already kept go on as
they are. A deleted character stays 30 days for `restore`. Choosing a character that is
playing on another device ends that session and goes on here. A server from before slots keeps its
characters: each is its player's slot 1.

**Accounts and devices.** There are no passwords. Each device (the game's folder, a browser) makes
a key of its own for your server (`server-keys.txt`), and the server keeps which account it opens.
To play the same characters on another device, the player chooses *Link another device* on the first
(a code, good once and for 10 minutes) and *Enter a link code* on the second; characters already
started on the second move along into free slots, or nothing changes if they don't all fit. A
player whose only device is lost can't get back by themselves: check that they are who they say,
then give them a code from `code WHO` or the admin panel. Whoever has a code or a key plays those characters.

Backups copy the data folder (the database by SQLite's own copy, safe while it runs) into
`mmo-data/backups/<UTC time>/` every `backup-hours`, keeping `backups`. To restore one, stop the
server and copy that folder's files over `mmo-data/`.

## Metrics and logs

Everything goes to the console; `log FILE` writes the same lines to a file, rotated at `log-mb`
to `FILE.1` ... `FILE.N`. Every `metrics` seconds the server writes `mmo-data/metrics.json`:
`time`, `name`, `uptime_s`, `frame`, `players`, `places` (and `places_shared`), `parties`,
`stories`, `enemies`, `bosses`, `minute` (frames, average and longest frame in ms, frames
behind), `bytes_in`, `bytes_out`, `scripts_bytes`, `accounts`, and `stopping_in_s` while a stop
is counting down. A frame is 1/60 s; frames over 16 ms mean the machine is too slow for the load.

## Scripts

`server-content/*.lua` runs in one sandboxed state, with budgets and reload. The API is in
[server-admins.md](server-admins.md#scripting-basics): events (`load`, `join`, `enter`,
`leave`, `talk`, `place`, `kill`), `every`, NPCs in towns, dialogue, items and shops, `player.data`
(kept in `mmo.db`), players' class, level and story, enemies spawned in fields, and NPC looks (below).
There's no gold, towns' shops and storage, `warp`, board posts or mail from scripts, nor
`on("chat")`. Script lines go to the log as `scripts: ...`.

**NPC looks.** `spawn_npc{ ..., look = "redcoat" }` wears
`server-content/looks/redcoat.look`: this server can't read the game's data to work
out a look, so you make the look once with the game, from your modded copy of the NPC's body
file, or from a mod's unpacked folder of it:

```
imoq --npc-look CBU4BODY.CCS server-content/looks/redcoat.look
```

It prints which body the look is for (`body 2, ...`); spawn the NPC with that body. Players'
games fetch the look from the server when they join and draw it on their own game data. At most
24 looks, 4 MB each.

## Updating

The server updates itself, as the game does. At start, and every 6 hours, it looks for a newer
version and says so in the log:

```
updates: 5dbccfe available, running 0382f54. Run update to install Aura-server-5dbccfe-linux-x64.tar.gz, 8.1 MB
```

`update` at the console installs it:

1. The package is downloaded and checked against its checksum, while the server goes on.
2. The new program is tried on your options and game data. If it couldn't start (it reads more from
   the disc than your `base.zip` has, say), the log tells you why and nothing changes: run
   `--build-base` again, then `update`.
3. Players are told, a minute before (`update 300`: five minutes; `update 0`: at once; nobody on:
   at once). `cancel` takes it back.
4. The new files go in place, the data folder is backed up, and the server stops cleanly and starts
   again with the options it had. Players join again; they need the same version, so they may
   have to update their game first (its Aura Settings, Updates).

`imoq_mmo.ini`, `mmo-data/`, `server-content/`, `mods/`, `base.zip` and the logs stay as they are. If
the files can't be put in place, the old ones are put back and the server goes on.

`update auto` (an admin can type `/update auto` in the game) has it look every 5 minutes and install a
new version without waiting for the server to empty: players are warned 60 seconds before, or the
time given. A version that doesn't install is tried 3 times, 5 minutes apart. `cancel` stops one
that's on its way until the next look.

With `update-auto = true` it installs new versions by itself, as soon as nobody is on: for a server
without a console (a service). `no-update-check = true` stops the looking; `update` still works.
An older version is never installed. It needs `curl` and `tar` (Windows 10 and later have both), and
a folder the server may write to. `imoq_mmo_lobby` is updated with it, but one that's running stays
the old one until you restart it.

**Service managers.** On Linux the server becomes the new one in the same process. On Windows the
first process stays, waiting for the new one and passing on what's typed, so the terminal or the
service keeps it.

To update manually, stop `imoq_mmo` and unpack the new archive over its folder. Install the
first update manually if the current package predates `built.txt`.

## Limits

- `max-players` at once (default 15; 500 measured at 8 ms frames); 256 places at once (fields and dungeon floors; a shared field is one place however many are in it; towns don't count: they're relayed).
- 64 browser connections at once.
- Every story boss and event area runs on the server. A party's story is its leader's: a boss
  waits up to 30 seconds for the party to reach its stage.

## Troubleshooting

- **`can't use the base ...`**: there's no `base.zip` where the server starts, it's the game's own,
  or another version of the server made it: run `imoq_mmo --build-base` (see
  [Starting it](#starting-it)).
- **`... is another disc`**: `--build-base` needs the US Quarantine image, a plain `.iso`.
- **`can't listen on 0.0.0.0:47267`**: another server (or a hosting game) has the port: stop it
  or set `port`.
- **`WebSocket clients: can't listen on TCP port ...`** Check that `ws-bind` is a local address
  and `ws-port` is free. Set `no-websocket = true` to disable browser connections.
- **`panel: none: can't listen on ...`**: something else has `panel-port`: choose another.
- **Players are turned away with "different game version"**: their game and the server aren't the same
  version. Update whichever is older (`update` here; their Aura Settings, Updates).
- **Players are turned away with "different game data"** (not offered the mods): sharing is off, a mod
  can't be sent (the log says why as the server starts), or they play in a browser, which can't take
  mods. They run other mods (or another game
  version's data) than the server. The message names both sides' mods.
- **Players can't reach it.** Open UDP 47267 or list the game on a lobby. For browser
  players, check the [WebSocket listener or proxy](#browser-players-websocket).
- **`lobby: can't find ...`**: the lobby's name doesn't resolve; check `lobby`.
- **`... failed (a server bug: ...)`** in the log: a bug in the server hit one place, player or
  script call; only that was dropped (a place starts again, a player is asked to rejoin; a place
  that fails 3 times is left to the players' games until a restart). The `panic` line before it
  says where: please report both.
- **The options file is refused**: the message names the line; options are the command line's
  names without `--`.
