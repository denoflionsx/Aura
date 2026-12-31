# Online play

On the desktop, choose **The World** to host a session, join by address or browse a lobby.
You can join a dedicated server the same way. Use the same client build and content as the
host. Each player can select a different language. Hosting from the game requires a US base
because the server reads the US executable's gameplay tables. See the [server guide](mmo-admins.md) to run a dedicated server.

The sections below record the design and development of Aura's multiplayer.

## What the game fakes, and where

| Fake | Code | Becomes |
| --- | --- | --- |
| Wandering players in towns: 49 adventurer models walking landmark routes, chatting, shopping | `ccRtownPC` (`rtownnpc.cpp`), spawned by `ccSetRtownPC` | Other real players' avatars, moved by the network |
| Party members | `ccFellow` bodies (`fellow*.cpp`) driven by `ccAI::Brains` (`personal.cpp`) | Real players in your party (local co-op already replaces `Brains` per frame) |
| Party invites (member address, mail reachability) | `PartyInMenu`, `partyMemberFlag`/`partyMemberCall` (`menu.cpp`, `evmng.cpp`) | Invites to real players |
| Chat | `ccChat`, `spcchat.cpp`, chat lines in `rtownnpc.cpp` | Real text chat |
| Fields from three gate keywords | `WORLD_MAN::SimGenerateCode` (`world_man.cpp`): seeded by the keyword ids | Shared fields: the same keywords give every machine the same map |
| Servers Δ / Θ | event-area server numbers, town ids | Shards: you see the players on your server and in your town |
| Mail, BBS, news | desktop overlay (`mailer.cpp`, `bbs.cpp`, `webnews.cpp`) | Mail and board posts from real players (news: later) |
| Trades | `tradelst.cpp`, trade menus | Trades between real players |

## Model: a shared world with your own save

Every player keeps their own save and story and plays their own Kite. Other players appear
in your game as characters in the world. Nothing in your save changes because of someone
else, except what you accept (an item you trade for, the experience you gain fighting
together).

- **Towns:** each player owns their own avatar. Everyone on the same server and in the same
  town sees everyone else: positions, facing, animation and chat. There's no combat in towns,
  so there's nothing to referee.
- **Fields and dungeons:** a party goes together. The party leader's game owns the field: its
  enemies, drops, treasure and magic circles. Members send intents (attack this enemy, use this
  skill or item on that target) and the leader's results come back. Each member's own
  character, HP, SP and inventory stay in their own save.
- **Story:** in a field or dungeon the party's story is the leader's. The leader's game plays
  each event, and members' games play the same events from their own copy of the scripts, so
  every save takes the same story (`port/game/net_story.cpp`). A member's scene loads in step
  with the leader's, so an area's cutscenes and scenes play on both at the same point. Members
  follow the leader through special areas' doors (the Holy Ground's cathedral). Questions take
  the leader's answer. In towns everyone keeps their own story. Another player whose body is a cast
  member's stands in for that member when the story needs them (gates, scenes); Kite never does.
  What a member misses (not in the party then, or there too late for an event) it catches up on,
  flags only, without the scenes; a player behind the leader's main story is warned when invited
  and may catch up to it first. Areas the story closes to a party (come alone, or Kite and
  one member only) say so at the gate.

### How other players look

The game can hold five full characters (`ccSpcManager.registry[5]`): Kite, two party members
and two spare. Town avatars (`ccRtownPC`) are lighter and have no such limit, and their 49
models include most of the cast's bodies (`chb1body` BlackRose, `cwm4body` Mistral, `cha1body`
Piros, ...).

Each player picks a **persona** from the cast. In towns they appear as a town avatar with that
model and their name. In a party they appear as that character's full combat body (the party
member code, `ccFellowNNStart`), steered by the network instead of the AI. To keep things
simple, a persona can't also be invited as an AI party member in the same game.

## Authority and timing

- **Transport:** UDP, with a small reliability layer for events (joins, chat, invites,
  results). State is sent unreliably as the latest snapshot.
- **Snapshots:** 20 per second, by the clock (`imoq_net_pace`), whatever the frame rate. Other players are drawn about 100 ms in the past and
  interpolated, so movement looks smooth despite jitter.
- **Pauses:** the world keeps running when a player opens a menu, which differs from single-player,
  where menus freeze it. Kite stands still meanwhile. Shops, trades, save points and scenes still
  stop the player's own game
  ([Menus over the running world](mmo-server.md#menus-over-the-running-world-2026-12-27)).
- **Lost connections:** a host sends at least every 100 ms, so a joined game that hears nothing
  for 2 s shows a banner at the top of the picture counting down to the session's timeout (10 s).
  When a joined session ends, a panel gives the reason until OK, Enter, Esc or 30 s, then an
  `Offline: disconnected` badge stays in the top right until a session starts again
  (`overlay_online.cpp` `connection_notice_update`, native and browser overlays; the log says
  `[online] connection notice: ...`). Test: join a local `imoq_mmo`, then stop it.
- **Discovery:** direct connection (`--host`, `--join address`), or a lobby server
  (`imoq_mmo_lobby`, in `mmo/net`; UDP 47268; protocol in `port/net/lobby.h`). The game
  uses the official lobby, `dothack.online`, unless `--lobby ADDRESS` (or `lobby =` in
  `imoq.ini`) names another, or `none`; a game started with `--host` gets no lobby by default, so
  scripts and tests stay off the public list. A session hosted with a lobby is listed there, and
  The World's sign-in (Online now) and the Online window (F4) list the lobby's sessions to join. The lobby only introduces
  players: a host registers from its session's own socket, so the lobby learns its public
  address, and a joining guest is told that address while the host is told the guest's, and
  sends it a packet that opens the host's router (UDP hole punching). Players behind the same
  public address get the host's LAN address. Game traffic never goes through the lobby; a
  router that hole punching can't pass still needs the host's port forwarded.

### Hosting through a server

A host is always a server: hosting (The World's sign-in, F4, `--host`) runs `imoq_mmo`, which must be
beside the game, in the background, and this game joins it as its first guest
(`port/host/own_server.cpp`). Windows and Linux. The game has no host of its own: its network code
only joins. When the server can't start, the log says `[host] couldn't host: WHY`. Hosting from F4
starts from a town, not from a field or dungeon.

- **Data.** The server gets the game's own `base.zip` (or disc, with `--from-iso`), mods and `--assets`
  folder, and makes its data from them once (`hosting/server-base.zip`, a few seconds). The game
  passes it the fingerprint guests must have (`--content-id`). Its log is `hosting/server.log`.
- **Saves stay the players'** (`--no-keep`). Each game shows the server its save as Kite logs in, and
  again as what he owns changes. Their stories run on the server from that copy, in memory.
- **It ends with the game** (`--hosted`): its standard input is a pipe the game holds, so it saves and
  stops when the hosting ends, the game quits or the game is killed.
- **The lobby** lists it as a player's game, and introduces guests to it as it does to a game.

## Mods

Players in a session must agree on everything the game shares or replays from its own data, and
may differ in what each only sees or hears. Messages carry indices into the game's tables (an
enemy's kind, an item's category and id, a body, a class), members replay the leader's story from
their own event scripts, and gates take keywords: a mod that changes any of that on one side only
would have the games disagree, and a trade or a loot roll could put an item into a save that means
something else there.

- **Shared** (port/assets/content.cpp): the world (`field`, `dungeon`, `town`, `gimmick`, `npc`,
  `cmn`, the keywords' table `world_man`), the story (`event`, `STREAM` cutscenes), the gameplay
  tables (enemies, bosses, skills, items, equipment, levels, shops, drops, trade rates, characters'
  data), the program and anything not known to be personal. A *content fingerprint* covers the base
  archive's disc and layout and every shared file of the mods, in load order (a zip's entries by
  their CRC, a folder's files hashed).
- **Visual**: characters (`pc`, `spc`), equipment's models (`equip`), effects (`effect`). Each player
  sees their own; your character's body and voice reach the others as a shared look (below).
- **Personal**: the interface (`desktop`, `menu`, `toppage`), voices, sound banks, movies, and the
  wording (dialogue, menus, mail and board text), and translations of the port's own text (`LANG/`,
  docs/translations.md).
- **Ignored**: files the game doesn't read (a mod's readme).

A guest's CONNECT carries its fingerprint and the host refuses another, naming both sides' shared
mods ("different game data: mods the host plays with: …; yours: …"). The lobby lists each
session's fingerprint (its first 32 bits) and shared mods; the Online window (F4) marks sessions
whose game data differs, and The World's sign-in shows their mods. A game run with `--assets` (a whole
unpacked tree, a developer's) matches only itself. Mods load at start-up, so a session's never
change. The host also refuses a game with another online build (8 now) or built from another commit.

**Mods sent by a server** (mmo/server/src/share.rs, mmo/net/src/share.rs; port/host/server_mods.cpp). A
game refused for its game data asks the host for its mods (wire-protocol.md, MODS_ASK) and, if there are
any, offers them to the player. What comes is checked (its SHA-256, each file's path and kind, and that
its files give the fingerprint the server takes), unpacked in `mods/.servers/<sha>/`, and named in
`mods/.servers/next.txt` with where to join; the game restarts. That start reads the note once and
removes it: it mounts the server's mods first, then the player's own except those with shared files. The
six sets used last are kept, and offered again without a download. A server never sends a UI mod's
scripts, a program or a packed disc file, and the game takes none. The files are read by the same code as
any mod's, so the question says to take them only from servers one trusts. A hosted game sends its
host's mods the same way, unless it runs on `--assets`. Not in a browser.

Whatever comes in is also kept within this game's tables (port/game/net_valid.cpp): items and
equipment (trades, loot), entities the leader made (drops), enemy kinds, bodies, classes, weapons,
armour and the mail's photo. An index out of range is refused or replaced, never used (a key item's
count is an array in the save).

**Shared looks** (`port/assets/looks.cpp`, `port/net/looks.cpp`): the players in a session see
each other's custom looks. Each game offers what its mods make of its own player's character: the
body's model, textures and palettes (`DATA/spc/<body>.CCS`), and that body's voice banks
(`VOICE/SPCnn.BIN`, `VOICE_E/SPCnn_E.BIN`; Kite's own body has no party voice). The others fetch the
look for the body that player has now, and the voice in the language they play, and use it for that
player alone: their town avatar, their party member and its skill lines. `--looks on` (the default),
`send`, `receive` or `off`; the Online window (F4) shows each player's look and its state, and
under *Shared looks* what yours gives the others, or why it can't.

Sandboxed, and nothing that runs:

- **Rebuilt, not taken.** A body look is a recipe on the receiver's own game data: which of the
  game's 18 bodies it starts from (the player's own, or another's when their mod is a swap, renamed
  as the swap tools rename) and replacements for some of that file's chunks. Only models, textures
  and palettes may be replaced, each held to the chunk it replaces: a texture or palette the same
  size with the same headers (its pixels or colours free), a model the same size with the same
  parts, counts, materials, parents, bones, weights and strips (its positions, normals, colours and
  texture coordinates free: `ccs_model_same_layout`). Every other chunk, the name table, the
  skeleton, the materials and the animations are the receiver's own, so the game's loader (which
  trusts its files: unchecked indices, fixed scratch buffers) reads the structure it always reads.
- **Whole models.** A body whose models don't keep the game's layout (a new mesh, materials and
  textures of its own: Blender's new materials) goes as a second kind of recipe (`ILB2`; games
  before it refuse it, so it's only sent when the first kind can't hold the look): each of the
  reference file's chunks kept or replaced in place, new materials, textures and palettes added
  among the file's own, new names (`MAT_`, `TEX_`, `CLT_`) after the game's in the name table, and
  motions replaced in place (an import with the model's proportions, or a motion kit). The
  skeleton and every other chunk stay the receiver's. What changes is checked
  against everything the loader trusts (`full_check`): every name a chunk or a model part uses
  defined, and by the right kind of chunk; a model only the game's own, its kind kept, each part
  on a bone of the one skeleton (64 bones at most) with weights for exactly its vertices, at most
  four a vertex, and small enough for the decoder's transfers and the packet size it estimates
  (run as `Decode_Mmat02` runs it); textures 8- or 4-bit with a palette or 32-bit with none, 8 to
  512 pixels a side, one level, the data its size says; palettes 16 or 256 colours; textures and
  palettes in the body textures' part of the texture area (x 896 on, or where the game's own
  was), clear of the file's others. A motion is held to what the loader reads (`motion_ok`:
  `ConvLCNum2ALCNum` parses entries by kind alone, trusts a track's key count, and walks until an
  end marker): only frame markers, bone controllers and notes; each controller on a bone the
  reference's own motions move, its tracks fixed or keyed, every size exact, at most 4096 keys a
  track and 4096 frames, every number finite; notes only ones the reference's motions have; the end
  marker last. A mod that changes more than that (its own skeleton, motions of other kinds, added
  motions) isn't shared, and its player's log and Online window say so.
- **New bodies** (`bodies.json`, below) go as a look of the body they stand in for: the sender
  renames the new body's file back to its base's (the first four letters, as a swap), so the others,
  who need not have the mod, rebuild it on their own data like any look and show it for that player.
  It's marked to keep its colours (`kOwnColours` in the donor byte; games before it refuse it): the
  sender's game doesn't recolour a new body, so the others don't either.
- **Voices** are stretches of a voice bank replaced, the bank the same size as the game's: 16-bit
  PCM the sound driver reads where the game's own tables say. Nothing in it is a count or a pointer.
- **Portraits.** A new body's own portrait (`bodies.json`: `portrait`) goes beside its look, for that
  player's face in the party panel, the menus and UI mods. The picture is sent as plain pixels, always
  328 x 328 (at most 512 KB packed), never as the mod's PNG, and the receiver cuts it to the game's round
  frame again. It changes as it comes, without waiting for a town. A blocked player's isn't shown.
  A portrait changed any other way (`menu/XWIN_F00.CCS`, a texture pack) isn't shared.
- **Kept apart.** A built look is a session file (`ps2::cdvd_session_put`) in memory, under a name
  of its own (a body's stream `n7cwm4body`, a voice `NET/N8/SPC16.BIN`), loaded only where the game
  asks for that player's: never over the receiver's files or mods, never written to disk. Names
  are never reused in a run (a scene may still hold an older one); everything goes when the game
  closes.
- **Limits.** An offer of one body look, its portrait and the voice's two banks (Japanese, English) at most, plus a
  server's NPC looks (24); a body look 2 MB, a voice look 24 MB (compressed; 4 MB
  and 40 MB inflated), a body's skinned part 65,536 vertices (as triangle strips; a part is a
  material's faces); 64 MB per player, 128 MB on the way at once, 256 MB kept. A transfer asks
  for 32 chunks of 1000 bytes at a time (channel 2), so the session's other messages never wait
  long behind it.

`--looks-selftest` checks the rules over the game data: renames and swaps of every body,
allowed edits rebuilt byte for byte, and refused ones (a vertex count, a material, a strip, a
texture's header, the name table, a chunk of another kind or past the end, cut-short and oversized
looks, voice stretches past a bank's end, the other language's bank), and a whole model on each
body (a new material, texture and palette and a part using them, rebuilt byte for byte) with 21
kinds of refused ones (a part naming a texture as its material, a weight on no bone, six weights
on a vertex, counts that disagree, an oversized or misplaced texture or one over the body's own,
a 300-colour palette, a material naming no texture, new names that aren't new or aren't a
material's, texture's or palette's, a change to the game's names, a new model, new chunks among
the motions).

**New bodies** (`port/assets/mod_bodies.cpp`, `port/game/body.cpp`): a mod adds bodies to the
18 with a `bodies.json` at its root, beside the body files it brings
(`DATA/DATA.BIN/spc/<file>/`, a name the disc doesn't use, up to 23 letters):

    { "bodies": [ { "file": "cmalbody", "name": "Malon", "base": "Kite", "class": "Twin Blade" } ] }

`base` is the cast member the body stands in for (a number 0-17 or a name): its voice, its face
and portrait, its height for names above it, its place in the story's checks, and what other
players see when they can't take the body's shared look (it goes as a look of the base: *Shared
looks* above). `portrait` (a PNG in the mod, best in the
body's own folder: `DATA/DATA.BIN/spc/<FILE>.CCS/portrait.png`) takes the place of the base's face on
the menus and in UI mods, for the player in that body: its middle square is fitted to the game's round
frame (`port/assets/body_portrait.cpp`), 328 pixels across with the Vulkan renderer. Other players see
it too, with the body's shared look. `class` (0-5 or a name; the base's by default)
is the class character creation starts it in. The bodies come after the 18, in load order, in
character creation and the F7 list; a save keeps a new body by its file (after the character's
data in the save's spare bytes), and loads as its base when the mod is gone. The body's moves are
named after its file's first four letters (`ANM_cmalnut2`, as a swap renames them); any it lacks
come from its base's file (stand, walk, run, hit...) or its class's stand-in (attacks, spells,
skills), retargeted to its bones by part name as class moves are, and those files are loaded
with it. A body Studio made from Kite's keeps his attacks and skills
(a shared look needs all of them), so when all five are as long as his the class's stand-in's
play instead (`has_kites_moves`). So a body needs only the shared skeleton's part names (`OBJ_t0 head` ...) and no motions
at all. The game's skin and hair recolouring is left out on new bodies (their textures aren't the
cast's). `bodies.json` is ignored by the content fingerprint: like `spc`, a body is only seen.

**New weapons** (`weapons.json`, port/assets/mod_weapons.cpp and port/game/weapons.cpp; the site's
wiki, New weapons). The file is part of the content fingerprint, so a game with one joins only servers
with the same. The server reads it from its `--mods` folders by the same rules
(mmo/data/src/mod_weapons.rs: change both readers together) and logs the weapons and whatever it
left out. They then count as the game's: damage, saves, trades, `give`, shops and scripts. A number
(1000 and up) no loaded mod adds is refused, but a server whose mod is gone still takes one its kept
copy of the save already holds, so nobody is locked out (mmo/server/src/saves.rs `held`).

A weapon a mod gave its own colours (a new material, or a repainted picture) keeps them; the game's
weapons take the character's clothes colour (`imoq_mods_weapon`).

Not shared yet: weapons' looks (`equip`), effects, battle cries (sound banks), and mods'
changes to the game's own portraits (menus). A look that comes in while a player is a party member shows
once they're back in a town (they join again), as a change of body does.

## Milestones

1. **Network core.** Sessions over UDP: `--host` / `--join`, a handshake with version and save
   checks, ping, timeouts and reliable messages. It can be tested with a small loopback test
   program, without running two games.
2. **Town presence.** Players on the same server in the same town see each other as town
   avatars (persona model and name), walking and idling smoothly.
   *Built, awaiting a two-player test.* The persona is the player's body (character creation).
   Each game sends its look (reliably, and to newcomers) and Kite's area, town, position,
   facing and walk/run state 20 times a second on channel 1 (`port/net/online.cpp`,
   `net/presence.h` for the game's C++98 code). Others are drawn 100 ms behind and
   interpolated. `port/game/net_presence.cpp` keeps one town avatar per player in your town:
   the cast member's event NPC entry (`EVSPC..`; Kite, Mia and Orca borrow Aura's) built from
   the player's body file, loaded mid-scene if needed, with its own copy of the name.
   `rtownnpc.cpp` hooks give it the body's walk, run and idle animations and skip its AI.
   F4 shows each player's body and area. Avatars wear their player's colours and hold their
   weapon, coloured as theirs; names sit just above each body's model top. *Tested with two players.*
3. **Chat.** Typed text appears as a chat line above the avatar and in the chat window, using
   the game's own chat display.
   *Built and tested with two players.* T opens a chat box (overlay); Enter sends the line
   reliably on channel 1. It shows as the game's chat bubble over the speaker and in a short
   log under the box. `/p text` goes to the party only and `/tell name text` (or `/t`) to one player;
   on a server with town channels, `/ch` says which you're in, `/ch N` moves and `/ch new` opens one.
   Orders from the game's chat menu ("First Aid!") go to the players in Kite's
   party, as party chat, and to nobody else (`PC_ChatOpened`, `imoq_chat_order`). Lines are
   printable ASCII, at most 70 characters (the bubble's size).
4. **Parties.** Invite a nearby real player and gate out together. The leader sends the
   keywords, members load the same field, and each player appears to the others as a party
   member body steered by the network.
   *Built and tested with two players.* Invitations are native: other players in Kite's town
   are offered in the game's Member Address list (ids 100 + their peer, `ccGetCharParam` gives
   them a record), and the invited player gets the game's own yes/no question; Remove (a
   member: leave) and Disband work for players too (`port/game/net_party.cpp`, `menu.cpp`
   hooks). Players show by their save names, with green nameplates in a party. Members follow
   the leader's Chaos Gate, its returns to town (Chaos Gate, Gate Out), dungeon entrances,
   stairs and exits, and warp out with the game's own effect; a member who gates out alone
   leaves the party. In a party each other player joins the game's party as the cast member
   whose body they use (`port/game/net_members.cpp`): a copy of that member's record with the
   player's name, level, HP, SP, class, weapon, base stats and armour (the save's own record is
   untouched), the AI skipped and the body steered to the player, on the party panel with
   their colours, out of the game's party menus, chat orders, party time and friendship. A
   player with Kite's own body (cast id 0, which is each game's own player) joins on another Twin
   Blade's record (Moonstone's) with Kite's file, size, moves, face and voice, and stands in for no
   cast member in the story. The F4 controls stay as a debugging aid.
5. **Field combat.** Enemies are owned by the leader. Members' attacks, skills and items go
   through the leader, and HP, deaths, drops, experience and Data Drain come back.
   In `port/game/net_enemies.cpp`: the leader sends its 29 enemies nearest any player 20 times a second; a member in the
   same place shows them as puppets (same enemy table entry, AI skipped, the leader's position,
   facing, animation and HP), makes none of its own, and opens its magic circles when the
   leader's do without spawning. The leader's world wakes, draws and opens circles by the
   nearest party player (`ccEntryObj::routine`). Hits go through `ccChar::EntryAffect`: a
   member's on a puppet are sent to the leader and land on its enemy as that member's; the
   leader's enemies' hits on a member's party member are sent to that member, whose Kite takes
   them; everyone sees everyone's damage numbers. Field positions wrap at the field's edges, so
   positions between games are compared the short way round.
   When the leader's enemy dies each member here gives out its experience in their own game
   (`ccExpDistributor`) and counts the kill; an item the leader's game leaves (an enemy's drop,
   a circle's item) is made in each member's game too. Whoever opens one, the players there roll
   for its item (a player alone there, or with AI members only, just gets it): the overlay's loot window offers need, greed or pass (by mouse, or from the pad or the keys: R3 gives the window the
   D-pad, OK and Cancel, the sticks staying the game's; 30 seconds, then pass;
   `--loot-native` asks in the game's own window instead, the party menu with three rows),
   and the leader decides (need beats greed, then the higher d100, ties roll again); every copy
   of the box opens, a bubble over the winner names the item and roll, and only the winner's
   game gives it (its own item menu). The field's own boxes take part too: they are laid out
   alike in every game (`fieldrand`, seeded by the keywords: spot, contents and trap), so every
   box is rolled for, a Risky one's trap hitting only its opener. A Fortune Wire disarms every
   copy of the box and a Fairy's Orb shows the map to everyone there.
   A player knocked out in their own game (HP 0) is knocked out as a party member in the
   others' (the game's own: falling to a ghost enemies leave be) and gets up when they do; a
   heal or revival on another player's party member goes to that player's Kite, with the HP a
   revival gives. Online, the whole party down is no game over but a forced gate out: the first
   game to see it tells everyone there, and each gets its characters up and warps to the last
   town, still a party. Not in a story boss's fight (a Phase): losing it is the story's game
   over, as the game has it. Data Drain: a member's hits wear the leader's enemy's protection too
   (sent with the hit: worked out where it starts, `CalcBattleDamage`), the break window comes
   back in the enemy updates, and a member's drain goes to the leader, whose enemy becomes its
   drained form; the member's game plays the scene and gives its rewards.
   *Milestone 5 built and tested with two players.*
6. **Later:** dungeons and magic circles, trades, mail, BBS posts, and a lobby server.
   *Trades built and tested with two players* (`port/game/net_trade.cpp`): the Party menu's
   Trade row (in towns, as the Party menu is; with two other players, a choice between them)
   opens the game's own Trade menus on another player's party member, their list being the
   first 16 tradable items in their bag (key items aren't). They are held in a waiting window
   (the party menu) from the start, their list sent then, so it can't change; "Trade?" yes sends
   the offer, which reaches them as the game's own yes or no (three lines) in that window. Yes:
   their game checks it still has the item and room, makes its half, then the offering game its
   own; no, no room or a minute without an answer: declined. One item offered approves a trade
   with a player (the marks still show the game's rating). Closing the trade without an offer
   closes their window; cancel in their window turns it down, closing the trader's menus (an
   offer already on its way is declined). Kite's action on another player does nothing: as a
   trade, it set off by accident in fights. Dungeons and magic circles came with milestones 4 and 5.
   *Mail built and tested with two players* (`port/game/net_mail.cpp`): written in the
   mailbox or the overlay (F6), kept by the receiving game in imoq_mail.txt, and listed in the
   desktop's own mailbox, as the mail table's entries are: the sender's photo (their body's),
   new-mail count, the game's viewer (lines wrapped at 32 characters), and its own read marks.
   *The mailbox's tabs* (`game/src/source/mailer.cpp`): Story lists the game's mail, Players the
   players', under a New mail row while connected. They change as the board's do. Offline, with no
   mail from players, there are none and the mailbox is the game's.
   *BBS posts built and tested with two players* (`port/game/net_bbs.cpp`): written in the
   overlay (F8: a thread, new or existing, a title and text), sent to everyone in the session (a
   newcomer gets the latest 100), kept by each game in imoq_bbs.txt, and listed in the desktop's
   own board on its Players tab, grouped by thread title (lines wrapped at 38 characters,
   new marks lighting the board). Neither mail nor posts touch the save: their read marks are in
   their files, and their numbers in the mailbox and board start at 0x40000000, past anything the
   save's lists hold, so later games of the series can share the save.
   *The board's tabs* (`game/src/source/bbs.cpp`): Story lists the game's threads, Players the
   players' ones and the changelog. Left/Right, L1/R1 or a click change tabs, each keeps its
   place, and NEW on a tab says it has an unread post. A post the story writes opens on Story.
   *Writing on the board and in the mailbox* (`port/game/write_page.cpp`, `port/include/pc_write.h`): New thread, the
   Players tab's first row, and Reply, a thread's last, open a page with a title and the text,
   wrapped as the board shows it (`PC_TextLines`, which lays the posts and mail out too). A new thread
   is named by its first post's title. New mail and Reply in the mailbox open the same page with a
   To field, whose names (`imoq_mail_people`: everyone this game has seen or heard of) are listed
   under it and narrowed by typing. Tab, the arrows, the pad and the mouse move between the fields;
   Ctrl+Enter posts; what's left unposted stays until the game closes, a draft a thread. The post
   is typed out as the story's are, faster. The terms of use come first (`board_request_update`),
   and then the game's page opens. A controller types there with Aura's screen keyboard
   (`software_keyboard.cpp`, whose keys go to `ps2/text_input.h`'s queue), a phone with its own; the
   page moves its fields above either. In a browser a controller gets the F8 or F6 window instead.
   *The changelog on the board* (`port/ps2/changelog.cpp`): `docs/changelog.md` is built in and
   shown first among the players' threads, online or not, as "Aura changelog": a post per
   `##` section (a long one continues in the next). Its read marks are in imoq_changelog.txt with
   a stamp of the changelog and the package's version.txt, so after an update the newest section's
   posts (and any whose text changed) are new again and the desktop marks the board.
   *Lobby server built* (`mmo/net/src/bin/imoq_mmo_lobby.rs`, see Discovery): sessions listed by host name and
   player count, for the same build only; a listing expires 8 seconds after its host's last
   heartbeat, and a quitting host unlists at once. Tested by `net_test` (`tools/net_test/run.py`) over loopback.
   *Launcher built*, then retired (docs/desktop.md): the game's desktop does its work now (The
   World's sign-in, Aura Settings, Updates), and `launcher/` was removed on 2026-12-10.
7. **NPC party members** (the leader's): a cast member the leader invites the game's own way
   is its game's alone; the leader sends who they are (level, stats, class, weapon) and where
   they are, and members' games keep a copy in their party, steered like a player's member
   (`port/game/net_members.cpp`). Their attacks and skills replay as Kite's do (the actor's
   cast id), and a member's heal, buff or revival on a copy goes to the leader's NPC.
   *Built and tested with two players and Black Rose.* Their conditions and stat, element and
   tolerance changes show on the copies too, and their chat lines as bubbles. In a party only the
   leader invites the cast, and players are only invited while the leader's game has room (its
   NPCs count).
   *A body in the party twice:* players' members join under alias ids (21 on, PC_CastOf gives
   the cast member back), so a player can look like a cast member who is also in the party (the
   leader's NPC, or another player). Each cast member's fellow code keeps its body per thread,
   not in one static (fellowNN.cpp), loads its own record (PC_FellowRecordId) and clears only
   its own registry and party places; aliases skip the game's stored conditions (theirs come from
   their player).
8. **Skills and items without a menu** (`port/game/actions.cpp`): online nothing may pause, so a
   UI mod's hotbar uses skills and items as the menus finish them (a skill with ccSkillRequest, an
   item as the item menu does) without opening one: `game.actions` lists what Kite can use now,
   `input.use_skill`/`use_item` use one (docs/ui-mods-api.md); attacks at Kite's target or the
   nearest in reach, heals at a targeted ally or Kite. What it says when one can't be used goes to
   the chat as a system line. *Retired (2026-12-02):* the port's own hotbar (keys 1-0, a bar over
   the party's panels, the F10 window, imoq_hotbar.txt): a hotbar is a mod's own now, its slots in
   the mod's `savedata` (kept with the save), its keys from `input.bind` (Aero and Obsidian have
   one). L2 and R2, which had moved from 1 and 3 to Page Up and Page Down, stay there.
   *Targeting* (`port/game/targeting.cpp`), as the game picks Kite's target itself (the nearest
   ahead, each frame): Tab locks the nearest enemy and each press the next one out (Shift+Tab back),
   from the game's own list of what is near; while it holds, it is the game's pick (its marker,
   Cross), and skills used without a menu go to it alone ("Out of reach." rather than another
   enemy). It lets go when the enemy dies or leaves the list, or on Esc. Ctrl+F1-F3 choose who heals
   go to: Kite, the first or the second member.
   *Auto-attack* (`port/game/auto_attack.cpp`, 2026-12-15, held since 2026-12-20): with Aura Settings'
   Game page Auto-attack row on Hold attack (off by default), holding the attack button down keeps
   Kite attacking until it's let go, walking or not. R, or the touch screen's AUTO, turns the same on
   and off as a toggle in a field (a UI mod: `input.auto_attack`, whatever the row says). While it's on, each frame it
   presses Action as the player would, at a steady rhythm (about 5 a second), when Kite is in a
   fight, free (no menu or scene, no skill or item but his normal attack, the stick and D-pad left
   alone) and his target is a live enemy within a normal attack's reach; it never walks him there.
   When the enemy it swung at goes down it locks the nearest other enemy within reach (as Tab),
   or waits for one; it turns off when the fight ends, or out of the field.
   Online these are ordinary attacks (net_actions id 1): nothing new for the server. A label shows
   in the bottom right corner while it's on (`hud.hide("auto_attack")`; `game.auto_attack`).
   *Data Drain without a menu*: Data Drain, Drain Arc, 2128 Drain and Drain Heart work this way too.
   They take the locked enemy (or the nearest) whose protection is broken, in reach and on screen,
   and open the game's own Data Drain menu as the skill menu does (gamectrl.cpp:
   PC_DrainMenuRequest), which plays the scene and gives the item; usable only while such an enemy
   is there.
   *Actions and conditions built and tested with two players* (`port/game/net_actions.cpp`):
   each Kite's skill requests (attacks, skills, items) are replayed on that player's party member
   in the others' games, so the game plays the animation, voice, sounds and effects; the replay's
   hits and conditions are dropped, as the player's own game sends what lands. Kite's conditions
   and stat changes go out when they change and are put on the party member, cleared while the
   player is elsewhere. A condition skill cast on another player now gives the condition there
   (before, only its effect showed). The leader's enemy snapshots carry which conditions and
   stat changes each enemy has (29 enemies a snapshot to fit), and members' puppets show them;
   `--debug-items` gives Kite the condition cards, Banes, Speed Charms and the tools (Fortune Wire, Sprite Ocarina, Fairy's Orb) to test with.
9. **The story together** (`port/game/net_story.cpp`). In a field or dungeon members play the
   leader's events in step with it (above, Model). Players stand in for the cast members the
   story needs: another player whose body is that cast member's counts as them for its party
   checks, for what Kite examines and in its scenes, which own the party's bodies while they play
   (no actions replayed on them, a member away from Kite put beside him, nobody taken out of the
   party). Kite never stands in: many steps wait for him to talk to that member. Changing body
   (F7) changes only the look. *Tested with two players* from BlackRose's first request through
   Hidden Forbidden Holy Ground and its cathedral back to Mac Anu. `--story-to G` (debugging)
   marks the main story before script group G done, flags only, once in a town. The Warp window
   (the `` ` `` menu's Debug, or `--warp-to A[:F[:R]]`) goes straight to event area A's field, floor F of its dungeon
   and room R, listing the story's event points, and can give Kite an item a story step wants; a
   leader takes the party (`port/game/debug_tools.cpp`). *Also tested*: MB0030 to its Data Bug
   (`--debug-strong` breaks a Data Bug's protection so it can be drained), MG0510 with the leader's
   NPC Elk and a player standing in for Mia, and Natsume's Give / Keep question (the member's box
   takes the leader's answer).

   **Scenes in a dungeon's room.** The leader's events play where the leader is: the same floor and
   room. A member on that floor but in another room is brought there when one of the steps waiting
   for it shows a scene (`evmng.cpp`, `PC_StoryStepScene`: it takes the menus or plays a stream), out
   of a fight too, through a door into the room (`net_presence.cpp`, `follow_room`; `dungeon.cpp`,
   `PC_DungeonDoorInto`). Steps that only set flags or place characters move nobody. A member on
   another floor or outside still has 15 s to get there, then takes the flags. *Tested*: G14's
   scenes with a member standing at the floor's entrance.

   **Following into a dungeon.** Three special areas' entrances lead into their dungeon as an ordinary
   one does (fields 16, 66 and 91: side quests 62, 163 and 263), so a member follows there too. A leader
   whom a story scene takes from a town to a field (G313.14) is followed the same way (`kStoryField`).

   **Virus Cores.** A step that opens a protected gate (0x7c), caught up on, leaves the member's cores and
   the gate in their own save as they are, as playing the step does. The game's own whole-group
   completion (`ccEventFlagSet`) still takes them. The server: `Level::CatchUp` (mmo/world, story.rs).

   **A reload of the same place** (after a boss: G108.23): the member's may start before the
   leader's, whose last phase told is still its old load's. The member then waits for the leader's
   new load, 15 s at most (`PC_StoryHold`). *Tested*: G108's stream after the fight.

   **Catching up.** A member takes what it missed of the leader's story flags only (an event at
   level 1, as the game takes a finished volume's: `evmng.cpp`, `eventCatchUp`), once it is free:
   the events it got to too late (their moment of the scene's load had passed, the leader had moved
   on, or it left the party with some still to play), and those the leader played while it wasn't
   in the party. The leader keeps the events it played to their end in a field this session (by
   where they began, so a chapter's last event, which ends in town, counts) and sends them to a
   player joining its party, which takes the ones its save lacks. Flags, member addresses,
   keywords and items come with them; the scenes don't. *Tested*: a member joining after the
   leader finished MB0030 alone took its six events, the chapter's end included. The leader's list
   lasts its session only.

   **Joining further on.** What the leader played in earlier sessions isn't in that list, so a
   player whose save is behind the leader's main story would take later chapters' flags with the
   earlier ones missing. The invitation carries the leader's progress (the first main script group,
   1 to 49, not done, and which of its events are), and a save behind it is warned in the question:
   *Catch up, join* marks the groups before the leader's done as `--story-to` does and takes the
   leader's events of its current group, flags only, without their scenes; *Borrow, join* joins and
   plays the leader's story while in the party (below, A borrowed story); *Decline*. On a server that
   runs the story there's no catching up, only borrowing. An older build's invitation, without the
   progress, asks the plain question.

   **Solo areas.** The story closes some areas to a party: Mia's "come alone" (ML0110), the Gob
   brothers' areas, Elk's "only with you" (MG0520). Players count as party members, so a party of
   players is turned away there. An area blocked by an event whose conditions are the party's
   size is recorded as solo, or Kite and one member only (`evmng.cpp`); when the Chaos Gate
   refuses its keywords to a party, the leader's and members' chat windows say why: leave the
   party and go in alone, or with that member (a player in their body may stay). Kite's own line
   from the game plays as before. *Tested*: Boundless Corrupted Fort Walls and Plenteous Smiling
   Hypha (with NPC Elk, with a player in Elk's body, and refused with another player along).

## A borrowed story (saves at different points)

Proposed by a contributor (2026-12-02). Built (`port/game/net_story.cpp`: A borrowed story),
across volumes too. With all four volumes in one game, players in
a party can be far apart in the story: one in Vol. 1, another in Vol. 3. The party's story is the
leader's, and a member's save took every event the leader played: playing with someone behind you
would have marked your later story undone, or with someone ahead, given you chapters you never saw.

- **The rule:** a member's story syncs for good only when it agrees with the leader's: the same
  volume and the same main story progress. Otherwise the member *borrows* the leader's story for
  as long as they are in the party: their own is put aside (stashed), the leader's is copied in,
  and they follow it, ahead or behind their own. When the party ends, their own comes back.
- **On an mmo server** (docs/mmo-server.md, 7d3) the same chapter is enough: the server puts what the
  leader has played of it into the member's story, and it syncs for good from there.
- **What the story is:** what the events read and write: the event flags and status counters
  (with the save extension's), the keywords, the key items, the BBS posts' and mails' states,
  the volume (the save's clear flag), who has joined the party and their addresses, and the towns
  open. Everything else is the player's own and stays: Kite's level, items, money, equipment, the
  party members' growth, play time.
- **A scene that goes on in town.** Some scenes end in a field or dungeon with Kite held and go on in a
  town, where a later step lets him go (11.25 to 11.27). The server sends a borrower those town steps
  too, until that one (`Owner::carried`); a game still held in town with none coming lets him go itself
  (`lead_scene_over`).
- **Saves never hold a borrowed story.** Saving while borrowing (by hand or the autosave) writes the
  stashed story with everything else as it is now. Quitting, or a crash, loses nothing.
- **Giving it back** happens in a town (the next one after the party ends, or at once if there),
  never in the middle of a field's events.
- **Catching up for good** stays a choice for a member behind the leader in the same volume: the
  invitation still offers it, and then the stories agree.
- **Another volume:** the volume comes with the story (the clear flag; the game reads the volume
  as it goes: which main story groups run, the events' volume checks, the cast's tables). Taking a
  story in, or giving it back, in another volume or where the story hasn't opened Kite's town loads
  a town again (that one, else the first one the story has open). A member far behind joining a
  leader in a later volume plays the leader's volume with their own characters: party members a
  later volume brings in have the game's defaults in a save that never got there.
- **How:** the member asks the leader for its story once in the party; the leader sends it in party
  notes (about 18 KB in 240-byte pieces); the member takes it in, in a town between events. The
  save write (`sdmng.cpp`, WriteSlot) swaps the stashed story in and back out around writing.
  Progress is the volume times 1000 plus the group after the last main group done (Vol. 1's main
  story is groups 1-4 and 10-31; a later volume's from 100, 200, 300).

## Open problems

- **Menus:** the game freezes the world for menus (`ccSleepAllThread`). In a party, a member's
  menu must not freeze the leader's field, and the member's own game must keep showing remote
  players while their menu is open.
- **Determinism is not assumed.** Only the field layout (seeded by keywords) is shared. Enemy
  spawns, AI and drops come from the leader.
- **Story progress differs per save.** Which towns, keywords and items you have depends on
  your save. A party can only go where the leader can go. Members may see a field they couldn't
  reach alone; that's allowed.
- **Five character slots** cap a party at the leader plus two, as in the game.
