# Running imoq_mmo: the admin's guide

`imoq_mmo` is the from-scratch dedicated server for IMOQ online (.hack//INFECTION's PC port). One
process runs every town, field, dungeon and story boss, and judges every hit, item, SP cost and
condition from the game's own rules: there's no game running behind it. Players join it with
the normal game, as they would join a host. How it works inside is in
[mmo-server.md](mmo-server.md); its Lua scripting API is the engine server's,
[server-admins.md](server-admins.md#scripting-basics) (what differs is [below](#scripts)).

Contents:

- [Starting it](#starting-it)
- [Options](#options)
- [Folders](#folders)
- [Players joining](#players-joining)
- [A lobby listing](#a-lobby-listing)
- [Browser players (WebSocket)](#browser-players-websocket)
- [The console](#the-console)
- [Staff: moderators, game masters, admins](#staff-moderators-game-masters-admins)
- [Characters, saves and backups](#characters-saves-and-backups)
- [Metrics and logs](#metrics-and-logs)
- [Scripts](#scripts)
- [Updating](#updating)
- [Limits](#limits)
- [Troubleshooting](#troubleshooting)

---

## Starting it

The server's archive (`imoq_mmo-COMMIT-windows-x64.zip` or `-linux-x64.tar.gz`) has `imoq_mmo`
(`imoq_mmo.exe` on Windows), its lobby `imoq_mmo_lobby`, the load-test bot `imoq_mmo_bot`, this
guide and `imoq_mmo.ini.example`. The game data comes from your own disc.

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

   This isn't the game's own `base.zip` (gigabytes, made by the game): neither works in the
   other's place. Keep it to yourself: it's made from your disc.
2. **Options.** Copy `imoq_mmo.ini.example` to `imoq_mmo.ini` and set at least `name` (and
   `lobby` to be listed). `base = base.zip` is already there.
3. **Start it** from that folder:

   ```
   imoq_mmo
   ```

   It logs where it listens, the game data's fingerprint and the mods players must have, then
   `console: help lists its commands`. Ctrl-C (or `stop`) stops it cleanly.
4. **Open UDP port 47267** (the game) on your router or firewall, and TCP 47267 too if browser
   players should reach it (see [below](#browser-players-websocket)).

## Options

Every option works on the command line (`--port 47300`) and in the options file (`port = 47300`,
the same names without `--`). The command line wins over the file. The file is `imoq_mmo.ini` in
the folder the server starts in, or the one `--config FILE` names (then it must exist). In the
file, `#` and `;` start comment lines, switches take `true` or `false`, and `mods` may repeat. An
unknown option stops the server with the file's line number.

| Option | Default | What |
|---|---|---|
| `base FILE` | `base.zip` | the game data `--build-base` made (or a folder `imoq --unpack DIR` wrote) |
| `mods DIR` | none | a mod everyone plays with; repeat in load order. Players need the same ones |
| `name NAME` | `IMOQ MMO` | the session's name, as the lobby and players' games show it |
| `port N` | 47267 | UDP port players join on |
| `lobby ADDR[:PORT]` | none | list the session on a lobby server (UDP 47268 unless given) |
| `ws-port N` | the game's port | TCP port for browser players |
| `no-websocket` | false | take no browser players |
| `data DIR` | `mmo-data` | what the server writes: the database, backups, its identity |
| `content DIR` | `server-content` | the Lua scripts' folder |
| `enemies N` | 6 | field enemies per field |
| `respawn SECONDS` | 300 | how long after a field's group is beaten it comes back, once nobody is near |
| `no-keep` | false | players keep their own characters instead of the server keeping them |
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

## Folders

```
imoq_mmo(.exe)
imoq_mmo.ini                 your options (an update keeps it)
base.zip                     the game data (base), from --build-base
server-content/              your scripts (content), *.lua in name order
mmo-data/                    written by the server (data): back it up
    mmo.db                   the database: accounts and kept characters, stories, the board,
                             the scripts' player data (SQLite)
    server_id                this server's identity: keep it, or every player starts over
    metrics.json             the numbers now (metrics)
    backups/<time>/          backups (backup-hours, backups)
```

`mmo-data/` is everything the server knows. Deleting `server_id` makes it a new server to every
player's game: their keys for it stop matching and they start again from their own saves.

## Players joining

Players run the same package build as the server (the online build has to match) with the same
game data and mods. They join from the game's The World menu: by address (`ADDR` or
`ADDR:PORT`), or from a lobby's list; or with `imoq --join ADDR[:PORT]`. A player whose game
data differs is turned away with what differs ("different game data: mods the server plays
with: ...; yours: ...").

## A lobby listing

`lobby = ADDR` lists the session on a lobby server (UDP 47268 unless `ADDR:PORT`). The server
registers every 2 seconds from its game socket, so the lobby learns the address the internet
sees, and opens its router toward each player the lobby introduces (UDP hole punching). The log
says `lobby: listed (session N)` once the lobby has answered.

The lobby is `imoq_mmo_lobby [--port N] [--ws-port N] [--no-websocket]` (in this archive; UDP
47268 by default). Browsers list over a WebSocket at `/lobby` on the same port number (TCP;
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

Browsers can't send UDP, so the server also takes WebSocket clients on the game's port number
over TCP, path `/imoq` (`ws://HOST:47267/imoq`). They are players like any other. A page served
over https may only open `wss://`, so a hosted server puts a reverse proxy in front that does TLS
and passes the upgrade through. With Caddy (it gets a certificate by itself):

```
play.example.org {
    reverse_proxy /imoq* 127.0.0.1:47267
}
```

With nginx, inside the `server { listen 443 ssl; ... }` that has the certificate:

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
| `restart [SECONDS]` | stop and start again, the options, base and mods read anew: players are warned a minute before (nobody on: at once), or the time given. It first sees that the server can start with them; if not, it says why and goes on. `cancel` takes it back |
| `update [SECONDS]` | install the newest version and start again with it ([Updating](#updating)): players are warned a minute before, or the time given; `cancel` takes it back |
| `update check` | only look for a newer version |
| `reload` | load every script again, from a fresh state |
| `lua CODE` | run a line of Lua in the scripts' state; an expression's value is logged |
| `characters [NAME]` | the characters kept here (the 50 last saved, or those whose name or account starts so): `ACCOUNT/SLOT`, name, level, class, volume, last saved, the account's devices |
| `delete WHO` | delete a character; it can be put back for 30 days. WHO is a character's name or its `ACCOUNT/SLOT` |
| `deleted`, `restore NUMBER` | the deleted ones, and putting one back (in its slot, or the account's first free one) |
| `rollback WHO [BACKUP]` | the character as a backup has it (the newest, or the one named); as it was goes to the deleted ones |
| `code WHO` | a code that opens the character's account on one more device, for a day: for a player who lost their key |
| `forget WHO` | no device opens that account any more (a stolen key): give its player a `code` after |
| `help` | list these |

Ctrl-C, closing the terminal, or a service manager's stop (SIGTERM) stops it cleanly too: it
saves, says goodbye to the players, and exits. A third signal exits at once, without saving.

## Staff: moderators, game masters, admins

An account can have a role. Its player then types server commands in the game's chat, with a `/`
in front: `/kick Elk spamming`. Only the server sees the line, and the answer comes to them alone.
The role is the account's: all its characters and linked devices have it, and it lasts until you
take it away. Everyone sees it as a tag before their name, over their head and in the chat: `[MOD]`,
`[GM]` or `[ADMIN]`. Only the server gives the tag: a character named with one (`[GM] Elk`) goes by
the rest of its name here. Older games don't show it.

Make the first ones at the console, by a character's name:

```
role Elk admin
role Orca moderator
role Orca player        (takes it away)
```

| Role | Its commands (each also has those above it here) |
|---|---|
| `moderator` | `players`, `warn WHO TEXT`, `kick WHO [WHY]`, `mute WHO [TIME] [WHY]`, `unmute WHO`, `mutes` |
| `gm` (game master) | `say TEXT`, `ban WHO [TIME] [WHY]`, `unban WHO`, `bans`, `item TEXT` (finds items), `give WHO ITEM [COUNT]`, `teleport WHO` (go to them), `summon WHO` (bring them) |
| `admin` | `role WHO ROLE`, `staff` (who has a role), `stafflog [COUNT]`, `characters`, `status`, `save`, `backup`, `stop [SECONDS]`, `restart [SECONDS]`, `update check`, `update [SECONDS]`, `cancel` |

- `/help` lists a player's own commands; `/help mute` says how one is used. A player without a
  role is told there's no such command.
- WHO is a character's whole name (spaces are fine), on or not; or a number from `players`.
- TIME is `30m`, `2h`, `7d` or `forever`. Left out, a mute lasts 30 minutes and a ban until it's
  lifted.
- ITEM is an item's name or its code: `/give Elk Wrist Band 2`.
- Nobody can act on someone of their own rank or above, or give a role as high as their own: only
  the console makes admins.
- **`teleport` and `summon`** take a player to another's town and channel, field or dungeon room, to
  the spot. Their game makes the trip (a few loads for a dungeon), after any scene they're in, and
  you're told when it's done, or after 100 seconds that it isn't. Who is moved leaves their party,
  unless it's to someone in it. In a dungeon they're in that party's copy of it until they're back
  in a town. Nobody can be taken into a story area (the areas of the story's events: each party has
  its own); `summon` brings a player out of one, but not out of a story boss fight. Both games must
  be new enough: an older one stays where it is.
- A **mute** stops chat, private and party lines, mail and the board. A **ban** keeps the whole
  account out, all its characters and devices; a player new to the server from the same internet
  address is turned away too while it lasts (accounts the server already knew there aren't).
  Addresses that many could share (a home network's, a proxy's, browser players') don't count, and
  someone set on it can still come back from another address.
- What staff did is kept: `stafflog` at the console (the last 20,000 commands), and the log.

`code`, `forget`, `delete`, `restore`, `rollback`, `reload` and `lua` are the console's
alone: they open accounts, lose characters or run code. `update` is an admin's too: it only installs
the release at `update-url`. To keep it, or `restart`, to the console, leave it out of
`admin-commands`.

To move commands between roles, name a role's whole list in the options file; it takes the place of
that role's usual one, and a command in no list is the console's:

```
moderator-commands = players, warn, kick, mute, unmute, mutes, ban, unban, bans
gm-commands = say, item, give, teleport, summon
```

Roles need the server to keep characters (not `no-keep`). The role goes with the account's key:
a GM should keep their `server-keys.txt` and link codes to themselves. If one gets out, take the role
away, then `forget` the account.

## Characters, saves and backups

By default the server keeps players' characters (`characters kept here` at start): the first
time a player joins, their character comes from their save and is kept in `mmo.db`; from then on
they play the server's copy and save there, not on their card. Their game also sends their character
by itself, within seconds of items, GP or equipment changing, and the server makes both halves of a
trade itself, so leaving without saving brings nothing back. Their story is the server's too:
it runs each player's (and a party's leader's) story itself. `no-keep` lets players bring their
own characters each time instead. A save is checked as the engine server checks it: items the
game has, 1 to 99 of each, levels, GP and equipment in the game's ranges, and, after the first, the
same character; a refused save tells the player why and the kept one stays.

**Slots.** Each account has 8 characters, completely separate: items, story, mail, name and the
scripts' data are each character's own. After joining, the player chooses one, starts one in an
empty slot (from the save they have loaded: New Game at the title for a fresh one) or deletes one
(by typing its name). A deleted character stays 30 days for `restore`. Choosing a character that is
playing on another device ends that session and goes on here. A server from before slots keeps its
characters: each is its player's slot 1.

**Accounts and devices.** There are no passwords. Each device (the game's folder, a browser) makes
a key of its own for your server (`server-keys.txt`), and the server keeps which account it opens.
To play the same characters on another device, the player chooses *Link another device* on the first
(a code, good once and for 10 minutes) and *Enter a link code* on the second; characters already
started on the second move along into free slots, or nothing changes if they don't all fit. A
player whose only device is lost can't get back by themselves: check that they are who they say,
then give them `code WHO`. Whoever has a code or a key plays those characters.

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

`server-content/*.lua` runs as on the engine server, with the same sandbox, budgets, reload and
API ([server-admins.md](server-admins.md#scripting-basics)): events (`load`, `join`, `enter`,
`leave`, `talk`), `every`, NPCs in towns, dialogue, items and shops, `player.data` (kept in
`mmo.db`), enemies spawned in fields, and NPC looks (below).
Neither server has gold, towns' shops and storage, `warp`, board posts or mail from scripts, or
`on("chat")`. Script lines go to the log as `scripts: ...`.

**NPC looks.** `spawn_npc{ ..., look = "redcoat" }` works as on the engine server, but the file is
`server-content/looks/redcoat.look`, not `.ccs`: this server can't read the game's data to work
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
updates: 5dbccfe is out (this server is 0382f54, 8.1 MB): update installs it
```

`update` at the console installs it:

1. The package is downloaded and checked against its checksum, while the server goes on.
2. The new program is tried on your options and game data. If it couldn't start (it reads more from
   the disc than your `base.zip` has, say), the log tells you why and nothing changes: run
   `--build-base` again, then `update`.
3. Players are told, a minute before (`update 300`: five minutes; `update 0`: at once; nobody on:
   at once). `cancel` takes it back.
4. The new files go in place, the data folder is backed up, and the server stops cleanly and starts
   again with the options it had. Players join again; they need the same online build, so they may
   have to update their game first (its PC Settings, Updates).

`imoq_mmo.ini`, `mmo-data/`, `server-content/`, `mods/`, `base.zip` and the logs stay as they are. If
the files can't be put in place, the old ones are put back and the server goes on.

With `update-auto = true` it installs new versions by itself, as soon as nobody is on: for a server
without a console (a service). `no-update-check = true` stops the looking; `update` still works.
An older version is never installed. It needs `curl` and `tar` (Windows 10 and later have both), and
a folder the server may write to. `imoq_mmo_lobby` is updated with it, but one that's running stays
the old one until you restart it.

**Service managers.** On Linux the server becomes the new one in the same process. On Windows the
first process stays, waiting for the new one and passing on what's typed, so the terminal or the
service keeps it.

**By hand:** stop `imoq_mmo`, then unpack the new archive over its folder: it holds only the
programs, this guide, the example options and its version. A server from before this (one whose
archive has `VERSION.txt` and no `built.txt`) is updated by hand once.

## Limits

- `max-players` at once (default 15; 500 measured at 8 ms frames); 16 places at once (towns don't count: they're relayed).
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
- **`WebSocket clients: can't listen on TCP port ...`**: the TCP port is taken: set `ws-port`, or
  `no-websocket` if browser players don't matter.
- **Players are turned away with "different game data"**: they run other mods (or another game
  version's data) than the server. The message names both sides' mods.
- **Players can't reach it**: open UDP 47267 (and TCP for browsers) on the router and firewall,
  or list it on a lobby, which introduces players through most routers.
- **`lobby: can't find ...`**: the lobby's name doesn't resolve; check `lobby`.
- **`... failed (a server bug: ...)`** in the log: a bug in the server hit one place, player or
  script call; only that was dropped (a place starts again, a player is asked to rejoin; a place
  that fails 3 times is left to the players' games until a restart). The `panic` line before it
  says where: please report both.
- **The options file is refused**: the message names the line; options are the command line's
  names without `--`.
