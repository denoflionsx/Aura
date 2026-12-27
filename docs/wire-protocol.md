# The online wire protocol

This guide describes the packets Aura and the [dedicated server](mmo-server.md) exchange.
Source references follow the original implementation. Line numbers may have changed.

Sources: `port/net/net.h`, `port/net/net.cpp` (transport), `port/net/lobby.h` (lobby),
`port/net/online.h`, `port/net/online.cpp` (application messages), `port/net/presence.h`,
`port/game/net_presence.cpp`, `port/game/net_enemies.cpp`, `port/game/net_actions.cpp`,
`port/game/server_world.cpp`, `port/net/looks.h`, `port/net/online_build.h`, `port/main.cpp`,
`game/src/source/enemy.cpp`, `game/include/source/common.h`.

Conventions in this document:

- Integers and IEEE 754 `f32` values are **little-endian**. The transport writes individual bytes.
  The application layer copies packed structs directly on x64 and ARM64.
- `str8` = `u8` length + that many bytes, no terminator (`net.cpp:89-94`, `net.cpp:120-130`).
  Longer strings are cut to 255 bytes on writing.
- "Host" = peer 0, the process every guest connects to. The Rust server is the host.
- The game and the lobby both use protocol 4 (the lobby still answers 3). Online build 8 also checks
  the game commit.

---

## 1. Transport (UDP)

### 1.1 Constants

| Constant | Value | Where |
| --- | --- | --- |
| Default game port | UDP **47267** | `net.h:22` |
| Lobby port | UDP 47268 | `lobby.h:32` |
| Peers per session | 32 (`kMaxPeers`): host 0, guests 1..31 | `net.h:23` |
| Player guests at most | 15 (`kMaxPlayerGuests`) | `net.h:25` |
| Host id | 0 (`kHost`) | `net.h:27` |
| Broadcast address | 0xFF (`kBroadcast`) | `net.h:28` |
| Largest message payload | **1024** bytes (`kMaxMessage`; larger sends are refused) | `net.h:29`, `net.cpp:1063` |
| System channel | 0xFF (`kSystemChannel`, reserved; users can't send on it) | `net.h:30`, `net.cpp:1063` |
| Magic | `0x4E514D49` = bytes `49 4D 51 4E` ("IMQN") | `net.cpp:60` |
| Protocol version | **4** (`kProtocol`; anything else is refused) | `net.cpp:61` |
| Largest packet sent | 1200 bytes (`kMaxPacket`) | `net.cpp:62` |
| Receive buffer | 2048 bytes (a longer datagram is truncated by `recvfrom`) | `net.cpp:916` |
| Keepalive | a packet at least every **100 ms** per link (`kKeepaliveMs`) | `net.cpp:63`, `net.cpp:775` |
| Flush | the session thread ticks every **16 ms** (`kFlushMs`): queued messages wait at most this | `net.cpp:64`, `net.cpp:941-944` |
| CONNECT retry | every **250 ms** until accepted (`kConnectRetryMs`) | `net.cpp:65`, `net.cpp:877` |
| Reliable window | **256** reliable messages past the oldest unacknowledged (`kWindow`) | `net.cpp:66`, `net.cpp:764` |
| Timeout | **10000 ms** (`Config::timeout_ms` default; nothing in the game overrides it) | `net.h:46` |
| Online build | **8** (`IMOQ_ONLINE_BUILD`), sent in CONNECT as the `build`; the commit goes with it as `version` | `online_build.h:6`, `main.cpp:1487` |

The build number is a single `#define` in `port/net/online_build.h:6`; it is bumped whenever the
game's messages change (comment `online_build.h:1-4`). A compatible server must use exactly the
client's number.

### 1.2 Packets

Every datagram starts with `magic u32` and `type u8` (`net.cpp:329-335`). Datagrams with another
magic are ignored, except the lobby's (`net.cpp:631-639`).

| Type | Value | Body (after magic and type) | Sent by |
| --- | --- | --- | --- |
| CONNECT | 1 | `protocol u16`, `build u32`, `name str8`, `content str8`, `content_mods str8`, `version str8`, `ids u8` | guest, every 250 ms until ACCEPT or REJECT (`net.cpp:877-887`) |
| ACCEPT | 2 | `your_id u8`, `protocol u16` = 4, `flags u8` | host (`net.cpp:656-660`, `net.cpp:702-704`) |
| REJECT | 3 | `reason str8` | host (`net.cpp:688-692`) |
| DATA | 4 | `seq u16`, `ack u16`, `ack_bits u32`, then messages to the end of the datagram | both (`net.cpp:784-829`) |
| DISCONNECT | 5 | (none) | both, 3 times on leaving (`net.cpp:946-959`) |
| PUNCH | 6 | (none) | host to a guest the lobby introduced; ignored by everyone (`net.cpp:597-600`) |
| MODS_ASK | 7 | `cookie 8 bytes`, `count u8`, `block u32` each; padded to 400 bytes | a guest refused for its game data (`mmo/net/src/share.rs`): zeros as the cookie ask what there is |
| MODS_INFO | 8 | `cookie 8 bytes`, `size u32` (0: none), `sha256 32 bytes`, `fingerprint str8`, `mods str8` | host, to an ASK whose cookie isn't the one it gives that address; never longer than the ASK |
| MODS_PART | 9 | `block u32`, up to 1024 bytes | host, for each block asked for, as the speed limit allows; a lost one is asked for again |

(`enum PacketType`, `net.cpp:68`.)

**CONNECT fields** as the client writes them (`net.cpp:879-886`):

1. `protocol u16` = 4.
2. `build u32` = 8 (`IMOQ_ONLINE_BUILD`, `port/net/online_build.h`).
3. `name str8`: the session name (`--name`; default `"Player"`, a dedicated server's `"Server"`,
   `main.cpp:1484-1486`; from the Online window, the save's character name, `online.cpp:3061-3072`).
   The host shows it until the player's `kInfo` gives the character's name (`online.cpp:1778-1780`).
4. `content str8`: the content fingerprint, the SHA-1 of the shared game data as **40 lowercase hex
   digits** (`main.cpp:1492-1493`, `port/assets/content.cpp:259`). Empty in a build without assets.
5. `content_mods str8`: the shared mods' names joined with `", "`, cut to 200 bytes
   (`main.cpp:1494-1496`, `net.cpp:884`).
6. `version str8`: the commit the game was built from, 40 lowercase hex digits (`IMOQ_VERSION`,
   generated by `cmake/version.cmake`; the mmo server's `imoq_net::VERSION` from `mmo/net/build.rs`).
   Empty in a build made without git. Until online build 8 this was the retired C++ server's
   instance key (empty for players).
7. `ids u8`: how many peer ids the client can hold (its `kMaxPeers`, 32). A server-run session
   numbers peers per client within this (section 7); a host refuses fewer than 3.

**ACCEPT fields:** `your_id u8`: the guest's own peer id (1: the server numbers peers per client); `protocol u16`
= 4; `flags u8`, bit 0 **server-run session**: the host numbers peers per client, keeps the board,
sends kSaid/kTellTo and takes kMailTo (the mmo server sets it). The client switches the board, tell and mail behaviour on this bit.

**What the host checks** (`on_packet`, `mmo/net/src/lib.rs`), in this order:

1. It reads the fields; a truncated datagram (reader failed) is dropped silently.
2. A CONNECT from an address that already has a link: the host re-sends ACCEPT with that link's id
   and does nothing else (the ACCEPT was lost).
3. `protocol != 4 || build != host's build` → REJECT `"different game version: update the game (in
   a browser, reload the page)"`. Then, when both the host's and the guest's `version` are known and
   differ → REJECT `"different game version: the server runs <host's 7 digits>, yours is <guest's>.
   Update the game (in a browser, reload the page)"`. Older
   and newer builds are both refused; the host composes the text, so even a game from before
   this shows why.
4. `content != host's content` (exact string compare) → REJECT
   `"different game data: mods the host plays with: <host mods or none>; yours: <guest mods or none>"`
   (`net.cpp:667-672`).
5. The new id is the lowest free id 1..31; if there is none, or already 15 players →
   REJECT `"the session is full"`
   (`net.cpp:676-687`).
6. Otherwise a fresh link: ACCEPT `id`, then (reliably, on the system channel) the newcomer is told
   about the host and every other peer, and every other peer about the newcomer
   (`net.cpp:694-712`). See [1.6](#16-system-messages).

The guest shows `"the host refused: " + reason` and ends the session on REJECT
(`net.cpp:745-748`).

**What makes a guest connected:** only ACCEPT (`net.cpp:737-744`). The guest ignores DATA (and
DISCONNECT) until then (`net.cpp:749-754`), and ignores every datagram not from the host's address
(`net.cpp:734-736`). Before ACCEPT the guest fails after `timeout_ms` (10 s) with `"no answer from
the host"` (`net.cpp:862-866`).

### 1.3 DATA and messages

```
DATA:   magic u32 | type u8 = 4 | seq u16 | ack u16 | ack_bits u32 | message*      (13-byte header)
message: flags u8 | from u8 | to u8 | channel u8 | [id u16 if flags&1] | len u16 | payload[len]
```

(`net.cpp:7-11`, writer `net.cpp:784-804`, reader `net.cpp:510-579`.)

- `flags`: bit 0 = reliable; the other bits are written 0 and ignored (`net.cpp:547-548`,
  `net.cpp:795`).
- `from`: the original sender's peer id. The host **overwrites** it with the guest's own id for
  everything a guest sends (`net.cpp:467`); a guest **trusts** it from the host (`net.cpp:457`). So
  the host can make any message appear to come from any peer id. (Used below for virtual
  instance peers.)
- `to`: a peer id or 0xFF. Guests ignore it on receipt (`net.cpp:455-460`); the host uses it to
  route ([1.7](#17-how-the-host-relays)).
- `channel`: any 0..254; 0xFF is the system channel. The game uses channel 1 (presence, every game
  message, `online.h:73`) and channel 2 (shared looks, `looks.h:21`).
- A message's wire size is `6 + (reliable ? 2 : 0) + len` (`net.cpp:141`).

**Packet numbering and acks.** Each link numbers its own packets from 0 (`Link::next_seq`,
`net.cpp:153`, `net.cpp:785`). Every DATA carries `ack` = the newest packet `seq` received from
the other side and `ack_bits`, where bit *i* set means packet `ack - 1 - i` was received too
(`net.cpp:155`, `net.cpp:787-788`). On receipt (`net.cpp:510-543`):

- `ack` and each set bit acknowledge those packets of ours (`on_ack`, `net.cpp:493-508`): the
  reliable message ids each one carried are removed from the resend queue, and the RTT estimate is
  updated (`rtt = rtt<0 ? sample : (7*rtt + sample)/8`, `net.cpp:500-501`). An ack for a sequence
  number whose slot (`seq % 256`) holds another number is ignored (`net.cpp:495-498`).
- Then their `seq`: the first packet sets `remote_seq`; a newer one (`(u16)(a-b) < 0x8000`,
  `net.cpp:79-82`) shifts `recv_bits`; an older one within 32 sets its bit; **a duplicate or one
  older than 32 is dropped whole, messages included** (`net.cpp:527-543`).
- `last_recv_ms` is refreshed by any well-formed DATA, even a duplicate (`net.cpp:518`).

**Reliable messages.** Each link numbers the reliable messages it sends from 0
(`Link::next_reliable`, `net.cpp:166`, `net.cpp:360`), wrapping at 65536. The receiver delivers them
strictly in id order (`net.cpp:566-578`): `id == next_expected` is delivered followed by any
buffered successors; an id newer than `next_expected` (half-range compare) is buffered; an older
one (a duplicate) is dropped. Ids are per link, so a message relayed by the host gets a new id on
each outgoing link (`net.cpp:476-483`, `net.cpp:357-366`). Delivery order is therefore per link:
everything a guest receives reliably (from the host or relayed through it) is in the order the host
queued it.

**Unreliable messages** are delivered as they come (`net.cpp:562-565`): they may be lost or
duplicated (only whole-packet duplicates are filtered) or reordered; payloads carry their own
sequence or time.

**Sending** (`flush`, `net.cpp:759-838`, called each 16-ms tick per link):

- `resend_ms = max(50, rtt < 0 ? 200 : rtt*3/2 + 20)` (`net.cpp:761`).
- A reliable message is due if never sent or last sent `>= resend_ms` ago, and only if it is in
  the window: `(u16)(id - oldest_unacked_id) < 256` (`net.cpp:764-774`).
- A packet goes out when something reliable is due, any unreliable message is queued, or 100 ms
  passed since the last packet (keepalive, carrying the acks) (`net.cpp:775-777`).
- Several packets may go out in one flush until everything due is out; each is filled with due
  reliable messages first (in id order), then unreliable ones, up to 1200 bytes (`net.cpp:779-836`).
  Unreliable messages that didn't fit are **discarded**, not kept for the next tick
  (`net.cpp:837`) (**unclear** whether intended: with `kMaxMessage < kMaxPacket` the loop normally
  emits more packets instead, `net.cpp:782`, so this only bites in the guard at `net.cpp:833-835`).
- Each packet records which reliable ids it carried (`net.cpp:789-793`, `net.cpp:821`), so an
  acknowledgement of the packet acknowledges them.

### 1.4 Timeouts and disconnects

Checked every tick for each active link (`net.cpp:890-911`):

- No packet from the link for more than `timeout_ms` (10 s): the host drops the guest with reason
  `"timed out"`; a guest fails with `"lost the connection to the host"` (`net.cpp:894-901`).
- The oldest unacknowledged reliable message was **first** sent more than 10 s ago: host drops the
  guest (`"stopped answering"`); a guest fails (`"the host stopped answering"`) (`net.cpp:902-909`).
- DISCONNECT from a guest: dropped with reason `"left"` (`net.cpp:728-730`). DISCONNECT from the
  host while connected: the guest fails with `"the host left"` (`net.cpp:752-754`).
- On stop, DISCONNECT goes 3 times to every link (`net.cpp:946-959`).

So a host must, for each guest: send some packet at least every 10 s (the C++ host does every
100 ms), and acknowledge the guest's packets so its oldest reliable message is acked within 10 s.

### 1.5 Delivery to the application

Events (`net.h:66-79`): `Joined(peer, name)`, `Left(peer, reason)`, `Message(peer, channel, data)`,
`Failed(reason)`. A guest gets one `Joined` per peer already in the session, from SYS_JOIN
(`net.h:68`, `net.cpp:444-447`). When the guest fails, it emits `Left` for every known peer first
(`net.cpp:408-424`).

### 1.6 System messages

Channel 0xFF, always reliable, always from the host (`net.cpp:374-387`):

```
SYS_JOIN   what=1 | peer_id u8 | name str8 | player u32 | flags u8
SYS_LEAVE  what=2 | peer_id u8 | reason str8
```

`player` is the lasting player id (0 for a server peer); `flags` bit 0
**in view**: already in the session (no arrival notice). See [7.4](#74-system-messages).

(`enum SystemMessage`, `net.cpp:69`.) SYS_JOIN's text is the peer's session name (from its
CONNECT, or the host's own `Config::name`); SYS_LEAVE's is the reason (`"left"`, `"timed out"`,
`"stopped answering"`, `net.cpp:397`).

- A guest ignores system messages about itself (`id == self`) and malformed ones
  (`net.cpp:438-440`). SYS_JOIN records the name and emits `Joined`; anything else erases it and
  emits `Left` (`net.cpp:444-451`).
- The host ignores system messages from guests.
- On a join the host queues, in this order: to the newcomer SYS_JOIN(0,
  host name); then for every other active link `o`: SYS_JOIN(o.id,
  o.name) to the newcomer and SYS_JOIN(newcomer.id, newcomer.name) to `o`.
- On a guest leaving or timing out: SYS_LEAVE(id, reason) to every remaining link
  (`forget`, `mmo/net/src/lib.rs`).

This is the only way a guest learns who is in the session. The game then reacts to `Joined`
itself ([2.3](#23-what-every-peer-does-on-joined-and-left)).

### 1.7 How the host relays

Every host is a server (`mmo/net`'s `Host`; the game's own host code was removed on 2026-12-21, and
`port/net/net.cpp` only joins). For a message arriving from guest `g`:

1. `from := g`, as each receiver numbers them ([7](#7-dedicated-sessions-with-more-than-15-players)).
2. `to == 0xFF`: queued to every other guest that has `g` in view, with the same reliability and
   channel, and given to the server.
3. `to` = another guest's id: queued to that guest only; the server sees it pass.
4. `to == 0`: given to the server only.

The server drops what no guest may send (`relay_filter`, `mmo/server/src/main.rs`: `kServer` and the
other server-only messages) and rewrites peer ids inside payloads (7.6).

## 1.8 The lobby (optional)

Separate magic `0x4C514D49` ("IMQL"), lobby protocol **4** (the lobby still takes **3**, the
same without the flags bytes, and answers a protocol 3 LIST in its own form; anything else is
ignored), UDP 47268 (`lobby.h:30-32`). Served by the Rust
`imoq_mmo_lobby` (`mmo/net/src/lobby.rs`); it also takes browsers over a WebSocket: TCP
on the lobby's port, path `/lobby`, one binary WebSocket message per lobby datagram (as the game
server's `/imoq`, [mmo-server.md 8c](mmo-server.md)). Browsers only LIST.

A host lists itself by sending REGISTER from its **game socket** every 2 s (`lobby.h:33`,
`net.cpp:842-861`); a listing expires after 8 s without one (`lobby.h:34`). Packet bodies (after
magic and type u8; `enum LobbyPacket`, `lobby.h:38`: REGISTER=1, REGISTERED, UNREGISTER, LIST,
LISTING, JOIN, JOININFO, NOSESSION, PUNCH=9):

| Packet | Body |
| --- | --- |
| REGISTER (host → lobby) | `protocol u16 = 4`, `build u32`, `name str8`, `players u16`, `max u16`, `lan_ip u32`, `lan_port u16`, `content u32` (first 8 hex digits of the fingerprint as a number, `net.cpp:1160-1163`), `mods str8` (≤ 32), `ws str8`, `flags u8` (bit 0 SERVER: a dedicated server, `imoq_mmo`; a game hosting sends 0) |
| REGISTERED (lobby → host) | `session_id u32` |
| UNREGISTER (host → lobby) | — (sent 3 times on stop, `net.cpp:956-958`) |
| LIST | `protocol u16 = 4`, `build u32`, `from u16` |
| LISTING | `total u16`, `from u16`, `count u8`, then per session `id u32, name str8, players u16, max u16, content u32, mods str8, ws str8, flags u8` (bit 0 SERVER, bit 1 OFFICIAL; no `flags` in answer to a protocol 3 LIST) |
| JOIN (guest → lobby, from its game socket) | `protocol u16 = 4` (or 3), `session_id u32` |
| JOININFO (lobby → guest) | `session_id u32`, `ip u32` (host byte order; 0 = "the lobby's own address"), `port u16` |
| NOSESSION | `session_id u32` |
| PUNCH (lobby → host) | `ip u32`, `port u16`: the host then sends two PUNCH game packets there (`net.cpp:593-601`) |

- `ws`: the address browsers join with, e.g. `wss://example.org/imoq`; empty when the host takes no
  browser players (a game host, an mmo server with `no-websocket`, or one with no `public-ws`
  set: behind a proxy a server can't know its public address, and an https page can't open
  `ws://` anyway, so nothing is guessed). At most 120 bytes.
- `from`: the first listing wanted (0 for the start). The lobby answers with as many as fit in
  1100 bytes from there; `total` is how many it has, so a client asks again from `from + count`
  until it has them all (an empty page also ends it).
- LIST answers only listings of the same `build`: official servers first, then other servers,
  then players' games; in each, sessions with room first, then by name.
- OFFICIAL: a SERVER registering from an address the lobby was started with
  (`imoq_mmo_lobby --official IP`, repeatable), the operator's own server. Nothing a host sends
  makes it official, so a game can't pass itself off as the official server.
- A browser shows every session, greys out those with an empty `ws` ("can't be joined from a
  browser"), and joins the others at `ws` directly, with no JOIN/PUNCH.

The mmo server registers `players` = the connected players and `max` = its `--max-players`, and
lists under its own name from the start. The server of a game that
hosts registers with `max` 16, under the host's character's name, without the server flag (`hosted`).

---

## 2. Application layer

### 2.1 Framing

Every game message is on **channel 1** (`kPresenceChannel`, `online.h:73`) except shared looks
(channel 2). Its first payload byte is the message type; the rest is a fixed little-endian record
or a hand-built one (`online.cpp:43-47`). `send_to(peer, m)` = reliable on channel 1
(`online.cpp:391-396`). Messages on other channels, empty messages, and unknown types are ignored
(`online.cpp:1124-1128`, `online.cpp:2297-2304`).

The receiver dispatches in this order (`on_message`, `online.cpp:1124-1830`): `kTell` (41) first,
then `kPartyChat` (42), then `kChat` (3), then a `switch` over the rest, then `kInfo` and `kState`.
**`kTell` and `kNoInstance` share the value 41**: who sent it says which it is. See
[Gotchas](#6-gotchas).

Message type values (`online.cpp:47`, `online.cpp:317-347`, `mmo/server/src/proto.rs`). **This is
the one table of them**: the engine server, the client and the mmo server share one namespace, so
a new type is added here first, with the next free number (41 was given twice once; see below).

| Value | Name | Value | Name | Value | Name |
| --- | --- | --- | --- | --- | --- |
| 1 | kInfo | 15 | kField | 29 | kOperate |
| 2 | kState | 16 | kTrade | 30 | kNpc |
| 3 | kChat | 17 | kMail | 31 | kTalk |
| 4 | kInvite | 18 | kBbs | 32 | kDialog |
| 5 | kAnswer | 19 | kMember | 33 | kDialogAnswer |
| 6 | kParty | 20 | kServer | 34 | kInventory |
| 7 | kLeave | 21 | kServe | 35 | kGiveItem |
| 8 | kGate | 22 | kHp | 36 | kTakeItem |
| 9 | kFloor | 23 | kHpDelta | 37 | kShop |
| 10 | kEnemies | 24 | kCondUp | 38 | kAccount |
| 11 | kCircle | 25 | kCond | 39 | kCharacter |
| 12 | kAffect | 26 | kAssign | 40 | kCharacterUp |
| 13 | kDrop | 27 | kHeading | 41 | kNoInstance **and** kTell |
| 14 | kLoot | 28 | kStoryState | 42 | kPartyChat |
| 43 | kFieldKinds (mmo) | 47 | kStoryDone (mmo) | 51 | kTellTo (server-run) |
| 44 | kSp (mmo) | 48 | kStoryInput (mmo) | 52 | kChannels (server-run, step 3) |
| 45 | kSpDelta (mmo) | 49 | kStoryOn (mmo) | 53 | kMailTo (server-run) |
| 46 | kStoryFacts (mmo) | 50 | kSaid (server-run) | 54 | kNamed (server-run) |
| 55 | kSlots (mmo) | 58 | kStaff (mmo) | 60 | kAi (mmo) |
| 56 | kSlotDo (mmo) | 59 | kMove (mmo) | 61 | kClass (mmo); 62 kept for the Archipelago branch |
| 57 | kLinkCode (mmo) | | | 63 | kExchange (mmo); 64 kRandomizer (mmo, randomizer-api.md); 65 kBlocked (mmo); 66 next free (62 is taken on another branch) |

(41: from the mmo server running the session the client shows it as the server's own private line;
from any other known server it's kNoInstance, and from a player kTell.)

### 2.2 Message reference

"Dir." uses: C = a player's client, H = the host, S = a dedicated server peer (host, hub or
instance), O = the field's owner (a server, or a party's leader), L = party leader, P2P = guest to
guest through the host's relay. "Rel." = reliable. "Host must originate" says whether a server
impersonating the C++ one has to create the message itself (as opposed to only relaying it).
Unless stated, the receiver checks the exact size given and drops other sizes.

#### Presence and chat

**kInfo (1)**: a player's look and record. 95 bytes, `#pragma pack(1)` struct `InfoMsg`
(`online.cpp:121-132`), sent by memcpy (`online.cpp:3144`, `online.cpp:2255`):

| Off | Size | Field |
| --- | --- | --- |
| 0 | 1 | type = 1 |
| 1 | 1 | body `u8` (body id, `port/game/body.cpp` kBodies) |
| 2 | 20 | look `i16[10]` |
| 22 | 1 | job `i8` (class 0-5) |
| 23 | 2 | weapon `i16` (-1 none) |
| 25 | 2 | level `i16` |
| 27 | 2 | maxhp `i16` |
| 29 | 2 | maxsp `i16` |
| 31 | 24 | name `char[24]` (NUL-padded, printable ASCII; receiver forces byte 23 = 0) |
| 55 | 32 | elm: `ccCharParamElement` = battleAbility `i16[8]` (pAtk, pDef, pHit, pEva, mAtk, mDef, mHit, mEva), attribute `i16[6]` (soil, water, fire, wind, thunder, dark), tolerance `i16[2]` (spirit, body) (`common.h:30-63`) |
| 87 | 8 | equip `i16[4]` (head, body, arm, leg) |

Dir.: C → broadcast, reliable, whenever it changes (checked every 30 frames,
`net_presence.cpp:1308-1327`, `online.cpp:3138-3145`); also C → each peer it sees join
(`online.cpp:2254-2256`), so a newcomer gets every look without the host's help. A dedicated
server never sends one (`online.cpp:3115-3117`). The receiver takes the name as the player's from
then on (`online.cpp:1775-1791`); out-of-range body/class/weapon/armour are replaced by defaults
(`online.cpp:4511-4527`). Host must originate: no.

**kState (2)**: where a player is. 44 bytes, `StateMsg` (`online.cpp:133-147`):

| Off | Size | Field |
| --- | --- | --- |
| 0 | 1 | type = 2 |
| 1 | 1 | act `u8`: 0 idle, 1 walk, 2 run |
| 2 | 1 | area `i8`: 0 town, 1 field, 2 dungeon, -1 not in The World |
| 3 | 1 | town `i8` (game->town in towns, else -1) |
| 4 | 4 | zone `i32` (see [Places](#41-places-and-their-numbers)) |
| 8 | 1 | floor `i8` (dungeons; -1 otherwise) |
| 9 | 1 | block `i8` (dungeon room; -1 otherwise) |
| 10 | 2 | hp `i16` |
| 12 | 2 | sp `i16` |
| 14 | 4 | time_ms `u32` (sender's monotonic clock) |
| 18 | 12 | pos `f32[3]` |
| 30 | 12 | dir `f32[3]` (radians; facing is dir[2]) |
| 42 | 1 | server `i8` (the game's server Δ/Θ…, `game->GetServer()`) |
| 43 | 1 | story `i8`: an event area's story owner peer, else -1 |

Dir.: C → broadcast, **unreliable**, 20 a second by the clock (`imoq_net_pace`,
`online.cpp:4336-4350`, `net_presence.cpp:1329-1331`); reliable once with area -1 when the player
leaves The World (`online.cpp:4362-4366`). Not sent while a scene change is pending nor for 15 sends
after it (`net_presence.cpp:451-463`). A receiver drops a state whose `time_ms` isn't newer than the
newest (signed 32-bit difference) (`online.cpp:1795-1797`) and draws others 100 ms behind
(`online.cpp:753`). Host must originate: no (but the server reads it to know where players are).

**kChat (3)**: `[3] + text` (printable ASCII, ≤ 70 chars; receivers clean and truncate to 70,
`online.cpp:720-730`, `online.cpp:1151-1161`). C → broadcast, reliable (`online.cpp:3190-3195`).
Relay only. On a server-run session a line starting with `/` is a command for the server: C → host
alone (`online.cpp` `say`). The mmo server never relays one, whoever it was sent to, and answers with
kTell lines (`mmo/server/src/roles.rs`); a muted player's kChat, kTell, kPartyChat, kMail and kBbs
aren't relayed either.

**kTell (41)**: `[41] + text`. C → one peer, reliable (`online.cpp:3271-3274`). Receiver logs it
as a private line (`online.cpp:1130-1137`). Relay only.

**kFieldKinds (43, dedicated server only)**: `[43, zone i32, floor i8, block i8, width f32,
height f32, n u8]` then `n` of `kind i16, animations u16`, then `story u8` (the field's size, which
it wraps at; bit a: the kind's model has animation a, 0-10; story: bit 0 the crisis
(`saveData->crisis`), bits 4-7 `WORLD::isHacked`, which take part in laying the field out: the
server lays it out as the game does). In a dungeon two more bytes follow: `volume u8` (1-4,
`volumeNum`: the room sizes' odds) and `dungeon u8` (which of the field's dungeons,
`game->dungeon`), which its layout needs. C → its field's
owner when that is a server, reliable, once per owner and place as the client starts following it
(`net_enemies.cpp` `send_kinds`, `online.cpp` `field_kinds`). See [mmo-server.md](mmo-server.md).

The mmo server also reads the kParty and kLeave it relays between players, to give each party
its own copy of a dungeon floor (mmo-server 6b). A floor's peer sends each player of the party a
kServe of their own room (`to` the player, not broadcast; again as they change rooms and every
2 s), and a kServe with `on` 0 for that room when they leave the floor or the party.

**kPartyChat (42)**: `[42] + text`, C → each party member, reliable (`online.cpp:3219-3226`); taken
only from a member of the receiver's party (`online.cpp:1138-1150`). Relay only.

#### Board and mail

**kBbs (18)**: a board post (`bbs_message`, `online.cpp:1087-1098`):

```
[18] | id str8 | thread str8 | title str8 | author str8 | body_len u16 | body[body_len]
```

`id` is `author + "@" + system_clock ticks` (`online.cpp:4202`), used to drop duplicates. Receiver
needs ≥ 6 bytes, clamps lengths to what's there, cleans text, cuts thread/title to 30 and body to
600; drops posts with an empty id or thread or an id it has (`online.cpp:1623-1656`).
Dir.:

- C → broadcast, reliable, on posting (`online.cpp:4213-4216`).
- H → a joiner: its newest 100 posts, one message each, reliable (`send_bbs_all`,
  `online.cpp:1103-1111`, `bbs_catch_up` `online.cpp:1117-1122`, called on `Joined`
  `online.cpp:2240`).
- C → host only, when the **host** joins it (i.e. right after connecting): its own newest 100
  posts (`online.cpp:1119-1120` with `peer == kHost`). The host keeps the ones it lacks and
  re-sends each new one to every other peer (`online.cpp:1657-1664`).

Note the host's re-send also fires for a guest's broadcast post that the transport already relayed,
so others get it twice; receivers drop the duplicate by id. Host must originate: yes (catch-up of
joiners, forwarding catch-up posts). The C++ host keeps posts in `imoq_bbs.txt` beside the game
(`online.cpp:381-385`, `online.cpp:1073-1085`).

**kMail (17)**: one mail (`send_mail`, `online.cpp:4154-4174`):

```
[17] | face u8 (sender's body) | title str8 (≤ 24) | from str8 | body_len u16 | body[body_len] (≤ 400)
```

C → one peer, reliable, and only to a peer currently in the session (`online.cpp:4158`). The
receiver needs ≥ 6 bytes and stores it in its own `imoq_mail.txt` (`online.cpp:1668-1699`). The
`from` is whatever the sender says. Relay only: the client never sends mail to someone offline, so
there is nothing for a server to keep unless it adds its own interface.

#### Parties (guest ↔ guest; a server takes no part)

| Type | Layout | Dir. | Receiver's checks |
| --- | --- | --- | --- |
| kInvite (4) | `[4]` or 12 bytes `[4, grp u8, mask u64, grp u16]` | C → C, rel. (`online.cpp:3435-3443`) | busy → answers `kAnswer 0` (`online.cpp:1489-1505`) |
| kAnswer (5) | `[5, accept u8]` | C → C, rel. | only from someone invited (`online.cpp:1506-1533`) |
| kParty (6) | `[6, leader u8, n u8, member u8 × n, owner u8 (0xFF: the leader)]` | L → members, rel. (`online.cpp:646-658`) | ≥ 3 + n bytes; **not checked to come from the leader**; dropped by a dedicated server (`online.cpp:1534-1553`) |
| kLeave (7) | `[7]` | C → C, rel. | (`online.cpp:1554-1561`) |
| kGate (8) | `[8, w0 i32, w1 i32, w2 i32, server i32]` = 17 | L → members, rel. (`online.cpp:3540-3557`) | from the leader (`online.cpp:1562-1568`) |
| kFloor (9) | `[9, area i32, dungeon i32, floor i32, zone i32]` = 17 | L → members, rel. | from the leader (`online.cpp:1569-1574`) |
| kTrade (16) | `[16, kind u8, …]`, items 5 bytes each `(category i8, id i16, num i16)` | C → member, rel. (`online.cpp:4116-4141`) | from a party member (`online.cpp:1700-1745`) |
| kField (15) | `[15, kind u8, zone i32, floor i8, block i8, pos f32[3]]` = 20 | C → members, rel. (`online.cpp:4069-4089`) | in a party (`online.cpp:1746-1756`) |
| kMember (19) | `[19, kind u8, data ≤ 256]` | C → members (rel. or not), or S ↔ C in event areas | see `online.cpp:1592-1611` |

The party leader's `kParty` includes the field owner (`online.cpp:644-658`); the leader's own
`g_party.owner` is never set anywhere, so the C++ leader always sends 0xFF ("the leader")
(**unclear** whether a future build plans to set it).

#### Dedicated servers

**kServer (20)**: "I am a dedicated server". `[20, flags u8]` (2 bytes), or 18 bytes
`[20, flags, server_id u8[16]]` when flags has `kServerKeeps` (`online.cpp:2242-2249`). Flags
(`online.cpp:65`): `kServerHub = 1` (its instances run fields; clients send `kHeading` and hold
their loading screens), `kServerAnyArea = 2` (its instances run event areas too), `kServerKeeps = 4`
(it keeps characters; id follows), `kServerStory = 8` (it runs every player's story),
`kServerSlots = 16` (character slots, [7.10c](#710c-character-slots-and-linked-devices-implementation)),
`kServerFresh = 32` (new characters must be a New Game's: `--fresh-characters`), `kServerShow = 64`
(players keep their own saves, and it runs their stories from them: each time Kite logs in, a client
sends its save as `kCharacterUp` with `what` 3 and waits for `kStoryOn`; as what he owns changes, with
`what` 2. No `kCharacter` answers these). The mmo server
never sends the first two.

- Sent by every dedicated process (host, hub, instance) to each peer as that peer's `Joined`
  arrives (`online.cpp:2242-2253`). The host sends it to the newcomer; an instance sends it
  (relayed by the hub) to every player it learns about. An instance's flags are 0 unless
  `IMOQ_SERVER_ANY_AREA` (`online.cpp:2245`).
- Receiver (`online.cpp:1466-1488`): marks the peer a server (`g_servers[peer]`, place "none"),
  hides it from every player list (`remote_players`, `online.cpp:4293-4295`); the lowest server id
  becomes `g_server_peer` (`online.cpp:1471-1473`); with the hub flag records `g_hub_flags`
  (`online.cpp:1474-1476`); with `kServerKeeps` from `g_server_peer`, answers `kAccount`.
- Never from a guest: the server drops it ([1.7](#17-how-the-host-relays)).
- There is no "not a server any more": the mark goes only when the peer leaves
  (`online.cpp:2273`).

Host must originate: **yes**, to every joiner.

**kServe (21)**: where a server runs a field. 10 bytes (`online.cpp:3800-3808`):

| Off | Size | Field |
| --- | --- | --- |
| 0 | 1 | type = 21 |
| 1 | 1 | on `u8` (0: runs nothing) |
| 2 | 1 | area `i8` (1 field, 2 dungeon) |
| 3 | 4 | zone `i32` |
| 7 | 1 | floor `i8` |
| 8 | 1 | block `i8` |
| 9 | 1 | story `i8` (-1 shared) |

S → broadcast, reliable, when the place changes and every 2 s (`online.cpp:3775-3809`). When `on`
is 0 the C++ sender zeroes area/zone and sends floor/block/story = -1 (`online.cpp:3782-3788`).
Accepted only from a peer already marked by `kServer` and only at exactly 10 bytes
(`online.cpp:1192-1207`). Each server peer has **one** place (`g_servers[peer]`). Host must
originate: **yes** for owning a field (milestone 3).

**kHp (22)**: `[22, hp i16, maxhp i16]` = 5. S(owner) → player, reliable
(`online.cpp:3657-3669`). Accepted only from the current owner that is a server
(`online.cpp:1164-1173`). See [4.6](#46-hp-and-conditions-authority).

**kHpDelta (23)**: `[23, amount i16 (signed, nonzero), kind u8]` = 4; kind 0 loss, 1 heal,
2 revive, 3 other (`presence.h:261`). C → owner, reliable, only when the owner is a server and the
client has had a `kHp` (`online.cpp:3743-3757`, `net_enemies.cpp:922-1010`). The C++ server
accepts it from its field players only (`online.cpp:1185-1191`).

**kSp (44, dedicated server only)**: `[44, sp i16, maxsp i16]` = 5. The mmo server → a player in
a field it runs, reliable, when it changes and every 30 frames. Taken only from the current owner
that is a server; the client takes it as Kite's SP when it has differed for 30 frames with nothing
in flight (`net_enemies.cpp` `sp_authority`).

**kSpDelta (45, dedicated server only)**: `[45, amount i16, kind u8, skill i16]` = 6. C → owner,
reliable, only once a `kSp` has come. Kinds (`presence.h` `IMOQ_SP_*`): 0 a skill's cost (amount
-cost, with the skill: sent as the skill starts, `_ccSkillRequest`), 1 an item's gain, 2 another
gain (beyond those), 3 a loss (Data Drain's cost, set by its menu), 4 a skill an
item cast (amount 0, with the skill), 5 SP a skill or condition gave (a weapon's drain, SP
regeneration: `EntryAffect` 10, where 1 is an item's, `EntryAffect` 8). Kinds 1 and 4 wait up to 2 s
for that item to leave the player's bag (`kInventory`; mmo-server.md, 5e3). The server takes a skill's hits (`kAffect` 1, 0x11, 0x12)
only when it was paid for (kind 0 or 4) in the last 10 s. See [mmo-server.md](mmo-server.md), 5a.

**kCondUp (24)**: `[24, claims u8, note[100]]`; claims bit 1 = a cure, bit 2 = a condition skill
(`presence.h:265`). C → owner (server), reliable, when Kite's conditions change and every 60 frames
(`net_enemies.cpp:857-867`, `online.cpp:3673-3686`). Note layout in [4.6](#46-hp-and-conditions-authority).

**kCond (25)**: `[25, note[100]]`. S(owner) → player, reliable (`online.cpp:3704-3715`); accepted
from the owner server, 1..257 bytes (`online.cpp:1179-1184`), used only if exactly 100 bytes after
the type (`online.cpp:3717-3726`).

**kHeading (27)**: `[27, area i8, zone i32, floor i8, block i8, server i8, story i8]` = 10. C →
host only, reliable (`online.cpp:3298-3320`), as a scene starts loading and again at the loading
hold, but only when the session has a hub (`g_hub_flags >= 0`) and the place is a field or dungeon
(`net_presence.cpp:506-525`, `net_presence.cpp:563-575`). Taken by a dedicated host only
(`online.cpp:1220-1234`). Host must originate: no (input).

**kAssign (26)**: hub → instance, `[26, on, area i8, zone i32, floor i8, block i8, server i8,
story i8]` = 11 (`online.cpp:1937-1953`), on assignment, on the instance's joining, and every 5 s
(`online.cpp:2110-2112`). Taken only by a dedicated non-host from the host (`online.cpp:1271-1289`).
Not needed by a server without real instances.

**kNoInstance (41)**: hub → broadcast, `[41, area i8, zone i32, floor i8, block i8]` = 8
(`online.cpp:2150-2154`). Taken from the host only, and not from an mmo server, whose 41 is a line
to the player ([2.1](#21-framing)). No current server sends it.

**kStoryState (28)**: `[28, story i8, part u8, parts u8, bytes ≤ 960]`. Leader C → hub (when a hub
is present and the place is an event area), hub → instance (`online.cpp:1914-1935`,
`online.cpp:3322-3331`, receiver `online.cpp:1235-1258`). Input only for a server; ignorable unless
running event areas.

**kOperate (29)**: `[29, num i8, type i32, code i16, pos f32[3]]` = 20. Leader C → owner server in
an event area (`online.cpp:3355-3371`). Ignorable.

**kMember (19)** from a server: a story's note, broadcast by an instance running an event area
(`online.cpp:3815-3842`); a client takes a server's only when that server's `kServe` place equals
its own (`online.cpp:1594-1601`). Ignorable outside event areas.

#### Server scripting, items, characters (all optional)

| Type | Layout | Dir. | Receiver's checks |
| --- | --- | --- | --- |
| kNpc (30) | 64-byte `NpcMsg` (`online.cpp:172-187`): type, flags u8 (1 gone, 2 all of this server's gone), id u16, body u8 (0-17; 200-203 the towns' shopkeepers, CTR1 to CTR4; others show as 0), town i8, act u8, look u8, name char[24], pos f32[3], target f32[3], speed f32, dir f32 | S → broadcast, rel.; and to each joiner after kServer (`online.cpp:2250-2252`, `2578-2600`) | from a server, exactly 64 (`online.cpp:1447-1465`) |
| kTalk (31) | `[31, npc u16]` | C → that server (`online.cpp:2729-2740`) | dedicated (`online.cpp:1407-1411`) |
| kDialog (32) | `[32, ask u16, npc u16, name char[24], len u16, text, n u8, (len u8, text)×n]`, then with any choice greyed `greyed u24` (a bit each) (≤ 600 text, ≤ 24 choices of ≤ 15) | S → C (`online.cpp:2629-2651`) | from a server (`online.cpp:1417-1446`) |
| kDialogAnswer (33) | `[33, ask u16, choice u8]` | C → S (`online.cpp:2714-2727`) | dedicated |
| kInventory (34) | `[34, n u8, (category u8, id u16, count u8)×n]` | C → every server peer, on a change (checked every 10 frames) and every 5 s; counts include what Kite wears (mmo-server 5e; `net_presence.cpp`) | dedicated; the mmo server judges gains in its fields (5e1) |
| kGiveItem / kTakeItem (35/36) | `[t, category u8, id u16, count u8]` = 5 | S → C (`online.cpp:2742-2753`) | from a server (`online.cpp:1300-1306`) |
| kShop (37) | `[37, npc u16, kind u8, n u8 ≤ 24, (category u8, id u16)×n]` | S → C (`online.cpp:2776-2790`) | from a server (`online.cpp:1307-1320`) |
| kClass (61) | `[61, class u8, ticket u16]`, then with a cost `n u8 ≤ 8, (category u8, id u16, count u8)×n`; the answer `[61, ticket u16, result u8 (0 done, 1 no room in the bag, 2 already it, 3 not in a town, 4 busy, 5 the cost isn't carried), slots short u8]` | S → C; C → S | from a server; the mmo server's scripts |
| kExchange (63) | `[63, ticket u16, taken u8 ≤ 8, given u8 ≤ 8, (category u8, id u16, count u8)×(taken + given)]`; the answer `[63, ticket u16, result u8 (0 done, 1 not carried, 2 no room in the bag, 3 busy), slots short u8]` | S → C; C → S | from a server; the mmo server's scripts |
| kStoryFacts (46) | `[46, section u8, …]`: 0 core, 1 event points, 2 markers, 3 Kite's bag, 4 enemies, 5 gimmicks (laid out at `parse_story_facts`, `mmo/server/src/proto.rs`) | C → the server running the story | mmo server |
| kStoryDone (47) | `[47, group i16, step i16, played u8]` | C → the server running the story | mmo server |
| kStoryInput (48) | `[48, kind u8 (0 a BBS post, 1 a mail, 2 a news item, 3 whether the game holds its party leader's story), a i16, b i16, value i8]` | C → the server running the story | mmo server |
| kStoryOn (49) | `[49, on u8]`: the server runs this player's story from now, or no longer | S → C | from a server |
| kAi (60) | `[60, n u8, n × 68 bytes]`: the player's AI party members, each slot u8, job i8, weapon, level, HP, most HP and SP i16, elm i16[16], equip i16[4], pos f32[3], the way it faces f32 | C → the field's server | mmo server |
| kAccount (38) | `[38, key u8[16]]` | C → `g_server_peer`, on a kServer with kServerKeeps (`online.cpp:1477-1487`) | dedicated keeping (`online.cpp:1321-1341`) |
| kCharacter (39) | `[39, what u8, …]`: 0 new, 1 kept (`part u8, parts u8, ≤ 1000 bytes`), 2 saved, 3 refused (`text`) | S → C (`online.cpp:502-518`) | from `g_server_peer` (`online.cpp:1366-1406`) |
| kCharacterUp (40) | `[40, what u8 (0 first, 1 save, 2 a save the game sends by itself), part u8, parts u8, ≤ 1000 bytes]` | C → S (`online.cpp:2997-3007`) | (`online.cpp:1342-1365`) |

A client in a session with a non-player host waits up to 1.5 s after the host's SYS_JOIN to learn
whether it keeps characters (`online.cpp:2975-2985`), so a `kServer` with `kServerKeeps` must come
within that time.

#### Field combat (owner ↔ players)

**kEnemies (10)**, **kAffect (12)**, **kCircle (11)**, **kDrop (13)**, **kLoot (14)**: described in
[section 4](#4-field-ownership-as-the-client-sees-it).

#### Shared looks (channel 2)

Channel 2, reliable OFFER(1)/REQUEST(2) and **unreliable** DATA(3) chunks of 1000 bytes, between
players (`looks.h:9-11`, `looks.cpp:35`, `looks.cpp:612-630`). Each game offers its look to each
peer that joins (`looks.cpp:488-496`). Nothing waits for the host's offer; a server may stay silent
on channel 2 but must relay it, or players won't see each other's modded bodies.

Kinds: 1 a body, 2 and 3 its Japanese and English voice, 4 a server's NPC look, 5 a body's portrait
(`ILP1`, the inflated size, then deflated: the body, three zeros, 328 x 328 RGBA pixels, rows from the top,
alpha 0-128). A kind a game doesn't know is left out of the offer it reads.

### 2.3 What every peer does on `Joined` and `Left`

On `Joined(peer, name)` (`online.cpp:2225-2257`), every game, in this order:

1. Records the name; a guest notes the time the host (peer 0) joined.
2. (A hub adopting its instances: the retired C++ server's, gone.)
3. BBS catch-up (host → joiner; guest → host when the joiner is the host).
4. Shared looks offer (channel 2).
5. A dedicated process: `kServer` to the peer, then its script NPCs (`kNpc`).
6. Its own `kInfo` to the peer, if it has a save loaded.

On `Left` (`online.cpp:2258-2292`): party bookkeeping, forgets the remote, its server mark, its
script NPCs; if it was `g_server_peer`, the next lowest server becomes it.

---

## 3. Dedicated server behaviour

*Recorded from the C++ server, removed on 2026-12-12 (its last code: commit `2916bfe`; the line numbers
are older still). `imoq_mmo` keeps the parts a player's game sees; the games have no hub or instances.*

### 3.1 Announcing a server

A dedicated server (`--server`, `main.cpp:363-367`) is a host whose `Config::dedicated` is true:

- It has no player: never sends `kInfo` (`online.cpp:3115-3117`) or `kState`
  (`online.cpp:3152-3154`) or chat (`online.cpp:3187-3189`).
- It sends `kServer` to every peer that joins (`online.cpp:2242-2249`); clients then leave it out
  of player lists (`online.cpp:4293-4295`) and accept server-only messages from it
  (`is_server_locked`, `online.cpp:614-617`).
- Its name in SYS_JOIN is its `--name` (default `"Server"`, `main.cpp:1484-1486`); the lobby lists
  it under that name with 0 players of 15 (`net.cpp:848-855`, `online.cpp:2468-2470`).

### 3.2 On a guest joining (C++ server, exact order on the wire to the newcomer)

1. ACCEPT (raw, not in a DATA) (`net.cpp:702-704`).
2. Reliable, system channel: SYS_JOIN(0, server name), then SYS_JOIN(o, name) for each other peer
   (`net.cpp:706-712`).
3. Reliable, channel 1, from the pump thread's `Joined` handling: up to 100 `kBbs`
   (`online.cpp:2240`), shared-looks OFFER on channel 2 if it has NPC looks (`looks.cpp:492-495`),
   `kServer` (`online.cpp:2246-2249`), its `kNpc`s (`online.cpp:2250-2252`).
4. Later, every 2 s: `kServe` broadcast (from whichever process runs a field), relays of everyone's
   `kInfo`/`kState`/chat.

All reliable messages on one link are delivered in queue order, so the newcomer sees SYS_JOIN of
the host before `kServer`.

### 3.3 Content and build matching

Only the host checks: `protocol == 4`, `build == 8`, `version` the same commit (when both sides have one), and `content` byte-equal to its own
([1.2](#12-packets)). The guest checks nothing about the host. A from-scratch server can choose its
policy: hold a fingerprint (the 40-hex SHA-1 of the base archive and shared mods, from
`assets::content_id`) and refuse others with the same text, or accept any and rely on players
having the same disc. Clients' messages carry indices into the game's tables (enemy kinds, items),
so mixing content is unsafe (`docs/online.md` "Mods").

### 3.4 Hub and instances (C++ layout, for reference)

A hub (`--instances N`) runs no field; it starts game processes with `--instance --join <hub>`
and `IMOQ_INSTANCE_KEY=<key>` in their environment (`online.cpp:1973-2013`). An instance joins
with that key (taking an instance slot), sends `kServer` (flags 0) to every player, and runs the
place the hub assigns (`kAssign`) (`server_world.cpp:151-166`, `server_world.cpp:1060-1077`). Every
500 ms the hub matches places players are in (their `kState`, or a newer `kHeading`) to instances
(`hub_tick`, `online.cpp:2022-2185`): a place empty for 15 s is let go; an assignment is re-sent
every 5 s. An instance announces `kServe` for its assigned place as soon as the scene starts
loading, before its players arrive (`server_world.cpp:1145-1158`), and thereafter each frame
through `serve_place` (sent on change and every 2 s) (`server_world.cpp:1070-1077`).

A Rust server doesn't need real instances: as the host it can **invent peers**. It sends SYS_JOIN
for a virtual peer id (say 16..31), `kServer` and `kServe` with `from` = that id, and receives
messages addressed `to` that id (the host consumes them; nothing checks a peer is a real link).
One virtual peer per field it owns, since each server peer has exactly one `kServe` place.

---

## 4. Field ownership as the client sees it

### 4.1 Places and their numbers

A client numbers its place as (`net_presence.cpp:421-433`, the same in `net_enemies.cpp:103-112`):

- `area` = 0 town, 1 field, 2 dungeon.
- `zone` = 0 in towns; in an **event area** `-GetField()` (negative); otherwise the field's
  keywords `A*1000000 + B*1000 + C` (`worldman->A/B/C`).
- `floor`, `block` = the dungeon floor and room in area 2; **-1** in fields.
- `story` = in an event area, the peer whose story the place follows (the party leader, or the
  player alone); -1 elsewhere (`online.cpp:3155-3160`, `online.cpp:620-623`).

Two places are the same (`FieldPlace::operator==`, `online.cpp:248-251`) when `on`, `area`,
`zone` and `story` match, and, for dungeons only, `floor` and `block`.

### 4.2 Who owns the field

`owner_locked()` (`online.cpp:594-607`), on a player's client:

1. If Kite is in a field or dungeon (`g_self_place.on`, set by its own `kState` publishing,
   `online.cpp:3155-3160`, and by `kHeading`, `online.cpp:3305-3310`): the first server peer (in
   ascending peer id) whose last `kServe` place is `on` and equal to Kite's place is the owner.
2. Else, in a party: `Party::owner` from the leader's `kParty` if not 0xFF, else the leader
   (`online.cpp:606`, `online.cpp:1546-1548`).
3. Else -1 (no owner: the client runs its own enemies as in single player).

So a server owns a player's field purely by announcing, via `kServe`, the exact place the player is
in. A server beats a party leader. A player alone (no party) also follows a server.
`imoq_field_owner` / `imoq_field_owning` expose this to the game (`online.cpp:4888-4891`,
`online.cpp:4962-4966`).

### 4.3 The loading-screen hold (only with a hub)

With a hub flag received (`g_hub_flags >= 0`, `online.cpp:1474-1476`):

- As a field or dungeon scene starts loading the client sends `kHeading` (`net_presence.cpp:506-525`,
  `mother.cpp:896`).
- Before anything in the scene starts (`mother.cpp:1027`), `PC_NetSceneHold`
  (`net_presence.cpp:563-591`) sends `kHeading` again and keeps the screen black until
  `place_served()` (an owner that is a server, i.e. a matching `kServe`) or until the place's
  15-second budget is spent (`PC_NetServerWaitOver`, `net_presence.cpp:532-561`). Event areas hold
  only if the hub also has `kServerAnyArea` (`net_presence.cpp:568-571`).

Without the hub flag there is no hold and no `kHeading`: the client loads, starts its own enemies,
and switches to the owner's when `kServe` matches (it deletes its own then, `net_enemies.cpp:406-421`).

### 4.4 What the owner sends so the client shows enemies

#### kEnemies (10): the snapshot

Unreliable, owner → **each** field player individually (`send_owned`, `online.cpp:634-642`;
`send_enemies`, `online.cpp:3592-3606`), 20 a second from a game, 15 from the mmo server (`imoq_net_pace(IMOQ_PACE_ENEMIES)`, 50 ms,
`net_enemies.cpp:1880-1882`, `online.cpp:4336-4350`), and only while some player is in the place
(`net_enemies.cpp:1880`). Layout (`#pragma pack(1)`, `online.cpp:99-119`; `imoq_enemy` mirrors the
entry, `presence.h:111-123`, static_assert `online.cpp:4588`):

Header, 12 bytes:

| Off | Size | Field |
| --- | --- | --- |
| 0 | 1 | type = 10 |
| 1 | 1 | count `u8` (≤ 29, `kMaxNetEnemies`, `online.cpp:120`) |
| 2 | 1 | floor `i8` (-1 in a field) |
| 3 | 1 | block `i8` (-1 in a field) |
| 4 | 4 | zone `i32` |
| 8 | 4 | seq `u32` (increments per snapshot) |

Then `count` entries of 34 bytes each:

| Off | Size | Field |
| --- | --- | --- |
| 0 | 2 | id `u16`: the owner's number for the enemy while it lives; 0 is never used (`net_enemies.cpp:165-186`) |
| 2 | 2 | kind `i16`: index into the game's `enemyTbl` (`obj->entParam.id`, `net_enemies.cpp:271`; `presence.h:114`; valid 0..0x12E, `server_world.cpp:1122`) |
| 4 | 1 | anim `u8`: `ccEnemy::anmNum`, an index into that kind's animation-name table (`enemyTbl[kind].anm`, `enemy.cpp:271`, `enemy.cpp:914-916`) |
| 5 | 1 | dead `u8`: `condition.dead`: 0 alive, 1 held (a drained enemy appearing), 2 dying, 3 gone (`enemy.cpp:1380-1414`, `enemy.cpp:1443`) |
| 6 | 2 | hp `i16` |
| 8 | 2 | maxhp `i16` |
| 10 | 2 | pp `i16` (protect points) |
| 12 | 2 | ppcount `i16` (frames left with protection broken: Data Drain offered while > 0) |
| 14 | 12 | pos `f32[3]` (world position, as the owner has it) |
| 26 | 4 | dir `f32` (`dirc[2]`, radians) |
| 30 | 4 | conditions `u32` (below) |

Total message size `12 + 34*count`, ≤ 998 bytes. The C++ owner sends the 29 enemies nearest to any
player, none farther than 10000 units (`net_enemies.cpp:229-292`).

`conditions` bits (`cond_bits`, `net_enemies.cpp:206-226`; reader `set_cond_bits`,
`net_enemies.cpp:300-329`): bit *k* (1..15) = `ccCondition` field *k* non-zero, in the order dead(0),
hold(1), drainHP, drainSP, critical, dying(5), invincible, regeneSP, curse(8), sleep, confusion,
charm(11), regeneHP, poison(13), paralysis, speed(15) (`common.h:137-155`); bit 0 = the speed
change is faster (speedValue > 1); bits `16 + 2k` / `17 + 2k` = battle ability *k* (pAtk, pDef,
pHit, pEva, mAtk, mDef, mHit, mEva) raised / lowered. The client shows a speed of 1.5 (bit 15 and
bit 0) or 0.5 (bit 15 alone).

**Client acceptance** (`online.cpp:1575-1591`): from the owner only (`e.peer == owner_locked()`),
not when the client owns, size exactly `12 + 34*count`, `count ≤ 29`, and `seq` newer than the last
accepted (signed 32-bit difference > 0). The last seq is kept for the whole session, across owners
(it is reset only by `stop()`, `online.cpp:2522-2523`).

**Client display rules** (`follow`, `net_enemies.cpp:538-599`; `PC_NetEnemyMain`,
`net_enemies.cpp:1403-1460`), each game frame:

- Mirroring is on when there is an owner, the client isn't it, the owner is "here" (for a server
  owner: simply that it is the owner; for a party leader: its presence says the same place,
  `net_enemies.cpp:438-445`), and no scene change is pending (`!game->request[0]`). While on, the
  client deletes its own enemies every frame and makes none (`net_enemies.cpp:553`,
  `net_enemies.cpp:1512-1515`), and its magic circles spawn nothing (`net_enemies.cpp:1855-1858`).
- A snapshot is used only if its `zone/floor/block` equal the client's own (`net_enemies.cpp:561-563`);
  `area` and `story` are not in the snapshot.
- An id already shown updates its target. A new id becomes a puppet unless `dead >= 2`; at most 4
  are made per snapshot (`net_enemies.cpp:578-590`). Making one needs the kind valid and **its model
  loaded in this field** (`enemyTbl[kind].entry.func && .ccsc`), else it is skipped and logged
  `"the leader's enemy %d (kind %d) isn't loaded here"` (`net_enemies.cpp:356-364`). Which kinds are
  loaded depends on the field (its keywords register its enemies).
- A puppet whose id is missing from a used snapshot is removed next frame (except while Kite is
  draining it in the Data Drain scene) (`net_enemies.cpp:591-598`).
- Each frame a puppet: is put at the target position the first time or when more than **1000**
  units off (with the field's wrap-around); otherwise moves half the remaining way in x, y and z;
  takes dir, hp, maxhp, pp, ppcount, dead, conditions (when alive) and anim as sent; is made a
  target while alive; plays its animation (`net_enemies.cpp:1413-1459`). It is made with
  `land = 0`, i.e. at the sent height, not snapped to the ground (`net_enemies.cpp:374`).

#### Deaths and experience

The C++ owner's enemy dies as the game's does (`enemy.cpp:1380-1414`): at HP ≤ 0 act 8 sets
`dead = 2` at once (and plays the death animation); **90 frames** later it gives experience and
calls `PC_NetEnemyKilled`, which sends `kAffect(id, t = 2000)` to every field player
(`net_enemies.cpp:1719-1736`); **30 frames** after that `dead = 3` and the enemy is removed (and
leaves its drop). So the kill message arrives while the enemy is still in the snapshots with
`dead = 2`.

The client, on `kAffect` with `t = 2000` (`kKilled`) for a puppet that still exists and while
mirroring (`net_enemies.cpp:1112-1121`): `ccExpDistributor(e->base->level)` (experience from the
**client's own** table for that kind), counts the kill in its save, and the area of the kill. The
server cannot choose the amount.

#### kAffect (12): hits and events

11 bytes (`send_affect`, `online.cpp:3639-3654`):

```
[12] | id u16 | t i16 | p0 i16 | p1 i16 | p2 i16
```

Always reliable, one peer (`send_to`). Every value is truncated to 16 bits on sending
(`online.cpp:3647-3648`). Accepted (`online.cpp:1612-1622`) when the receiver has an owner and the
sender is that owner **or** one of the receiver's field players (a dedicated server's players, a
client's party members); queued (≤ 256) and applied each frame **only while in a field with an
owner** (`net_enemies.cpp:1869-1896`), so hits sent to a player who left stay queued.

`t` values used on the wire (`net_enemies.cpp:677-681`, `net_enemies.cpp:607-609`; the game's own
affect types are from `ccChar::EntryAffect`, `common.cpp:171-211`):

| t | Meaning | Direction |
| --- | --- | --- |
| 1 | a hit: p0 damage (-1 a miss), p1 skill id (`skill.cpp:1149`, `skill.cpp:1181`, `player.cpp:1963-1966`) | player → owner (on enemy `id`); owner → player (by enemy `id`, on Kite) |
| 3 | damage of another kind (a skill's fixed or failed hit `skill.cpp:1995`, a damage tick `common.cpp:768`) | same |
| 5 / 6 | hold / release (a boss holding the party) | owner → player |
| 7 | a heal of p0 | player → owner (on the owner's characters) |
| 13 | Data Drain on enemy `id` | player → owner |
| 0x10 | a cure, p1 skill (178 Antidote, 179 Restorative) | |
| 0x11 / 0x12 | a condition skill p1 took (a buff / an ailment) | owner → player, player → owner |
| 20 | a revival (p0 HP given, p2 the most HP) | player ↔ player |
| 1000 + t | `kShowOnly`: show a hit `t` (1, 3, 7, 9) with amount p0 on enemy `id`, don't apply. An mmo server's says who hit: p1 is 0 (not said) or 0x100 + that player's id as the receiver's game numbers peers (0xFE: out of its view), p2 1 for an AI party member of theirs | owner → other players |
| 2000 | `kKilled`: enemy `id` died; give experience | owner → each player there |
| 3000 | `kProtect`: a player's hit wore enemy `id`'s protection by p0; p1 = 1 broke it | player → owner |
| 4000 + t | `kOnNpc`: a hit on the leader's NPC party member `id` | player → party leader |
| 5000 | `kShield`: enemy `id` shrugged a hit off (p0: 0 physical, 1 magic) | owner → players |
| 6000 | `kBossState` (id 9999): p0 boss HP, p1 most HP, p2 1 = alive | owner → players, every 10 frames |
| 6001 | `kBossPos` (id 9999): p0, p1, p2 = boss x, y, z as **int16** | owner → players |
| 6002 | `kBossAct` (id 9999): its new action p0, p1 1 with its animation | mmo server → players |
| 6003 | `kBossDrain` (id 9999): its Data Drain on that player; p0 the scene's stream (0: Skeith's) | mmo server → player |
| 6004 | `kBossSkill` (id 9999): it casts skill p0 on player p1 (-1: itself; 0xFE: one out of view; -2 - n: its part n); p2 over 0: its part p2 - 1 casts it | mmo server → players |
| 6005 | `kBossFace` (id 9999): the way it faces, p0 in 1/10430 radians | mmo server → players |
| 6006 | `kBossGauge` (id 9999): its protection gauge and count | mmo server → players |
| 6007 | `kBossHint` (id 9999): a decision for the copy to show, p0 the kind, p1 its value | mmo server → players |
| 6008 | `kBossLeaf` (id 9999): Magus's leaf p0 took order p1; hits on part n go to id 9999 + 1 + n | mmo server → players |
| 6009 | `kBossPart` (id 9999 + 1 + n): where the boss's part n is, x, y, z; sent unreliably | mmo server → players |
| 7000 + t | `kOnAi`: enemy `id`'s affect `t` on the player's AI party member in party slot p2 | mmo server → player |

**A player's hit on an owner enemy** (`PC_NetAffect`, `net_enemies.cpp:1600-1626`): when the client
lands a hit on a puppet, the game has already worked out the damage locally (against its copy of
the enemy's stats). Instead of applying it, the client sends to the owner:

1. If the hit broke the puppet's protection (`PPcount` rose above the snapshot's):
   `kAffect(id, 3000, 0, 1, 0)`; else if it raised PP: `kAffect(id, 3000, PP_now - PP_snapshot, 0, 0)`.
2. `kAffect(id, t, p0, p1, p2)`, the hit itself (t = 1 for an attack or skill: p0 damage, p1 skill
   id; 13 for a Data Drain).
3. It shows the number and hit mark locally at once.

The C++ owner (`take_affects`, `net_enemies.cpp:1071-1111`): `kProtect` adds to the enemy's PP and
breaks it (PPcount = 300) when full; a hit is applied to the enemy as the player's proxy's hit, a
server first cutting p0 of t 1/3 to the most the player's record allows (`PC_ServerHitCap`,
`server_world.cpp:939-962`), and then sends `kAffect(id, 1000 + t, p0)` to every other field player
for display (`show_to_members`, `net_enemies.cpp:695-707`). There is no explicit reply to the
hitter: the hitter learns the result through the snapshots' `hp` and `dead`.

**The owner's hits on a player** (`PC_NetAffect` on a server, `net_enemies.cpp:1546-1569`;
`PC_ServerHit`, `server_world.cpp:909-932`): when an owner's enemy hits a player's proxy, the server
takes `p0` off its own copy of that player's HP (types 1 and 3, p0 > 0) and sends
`kAffect(enemy id, t, p0, p1, p2)` to that player. Hold/release (t 5/6) go once per change. The
client (`net_enemies.cpp:1144-1164`) applies it on Kite with the puppet of that id as the attacker
(Kite himself if the id is unknown) through the game's own hit code, and, for t 1/3 with p0 > 0,
remembers the amount as the owner's so it isn't reported back as a `kHpDelta`.

#### kCircle (11): magic circles

`[11, pos f32[3]]` = 13, reliable, owner → field players (`online.cpp:3624-3635`). A mirroring
client opens its own copy of a circle when an owner's `kCircle` came within 200 units of it (the
last 8 remembered) and spawns nothing from it (`net_enemies.cpp:1467-1508`). The C++ server sends
one when a player comes within 3000 units of a circle (`net_enemies.cpp:1469-1481`). Optional:
without it the clients' circles stay closed.

#### kDrop (13): items left in the field

`[13] + imoq_drop` (40 bytes, `#pragma pack(1)`, `presence.h:133-139`), reliable, owner → field
players (`online.cpp:3919-3930`):

| Off | Size | Field |
| --- | --- | --- |
| 0 | 2 | type `i16` (entity type: 0 enemy, 1 gimmick e.g. a box, `server_world.cpp:865`) |
| 2 | 2 | id `i16` |
| 4 | 2 | entRoot `i16` |
| 6 | 2 | drop `i16` (the owner's number, for loot rolls; the C++ owner sends 0, `net_enemies.cpp:1746`; the mmo server its own, from 1) |
| 8 | 16 | param `i32[4]` (the entry's: the game reads `param[1]` as the box's item and `param[2]` as a Risky Treasure's trap, rolling its own where -1; the mmo server sends its rolls there) |
| 24 | 12 | pos `f32[3]` |
| 36 | 4 | dir `f32` |

Taken only at exactly 40 bytes (`online.cpp:3932-3944`), validated (`PC_NetEntryValid`), and made in
the client's field at that spot, while mirroring (`net_enemies.cpp:1924-1953`).

#### kLoot (14): rolls

`[14, kind u8, id u16, …]` (`online.cpp:353-354`, `online.cpp:914-962`):

- kind 1, C → owner: `item i32 (category<<16 | id), pos f32[3], name str8` (a player opened a box;
  ≥ 21 bytes).
- kind 2, owner → players: same layout, an offer (the clients open their copies of the box).
  Not sent when only one player could roll: they get kind 6 with `what` 4, then kind 4.
- kind 3, C → owner: `choice u8` (1 need, 2 greed, 3 pass), 5 bytes.
- kind 4, owner → players: `item i32, winner i8, n u8, (player u8, choice u8, roll u8)×n, name str8`.
- kind 5, owner → players: `n u8, (player u8, choice u8)×n` (who rolls and what each chose so far).
- kind 6, owner → player (mmo server, 6d): `what i32, pos f32[3]` = 20 bytes. `what`: 2 a field's
  portal there is cleared, 3 it's back, 4 a box just opened that the receiver isn't asked about
  (its copy opens once, nothing kept); 0 a box, 1 the statue: that box is open or the statue used already. The client remembers it for
  the floor and opens its own copy (affect 11, no menu) whenever that room is loaded.
- kind 7, C → owner (mmo server, 6d): `0 i32, pos f32[3], n u8 (≤ 3), item i32 × n`: the player
  used the statue at `pos`, whose menu would have given these (`drainItem[0..2]`; the server ignores
  them). The server draws the items: kinds 2 to 5 for those rolled for, and for a quest's item a
  kind 4 with one player to each on the quest.
- kind 8, C → owner (mmo server, 6f): `item i32, pos f32[3]` = 20 bytes: breaking the breakable
  at `pos` gave this (`ItemObjMenu`'s 1 in 3). The server counts it once per breakable per room
  entry when `areaItemList` gives it on the floor.
- kind 9, C → owner (mmo server, 6f): `frames i32, pos f32[3], n u8 (≤ 5), item i32 × n`: the
  player used the Zeit Statue at `pos`, `frames` after leaving town (`gameCnt[2]`), and its menu
  gave these (`TimeIdolMenu`). The server judges the prizes from its own copy of the player's
  best times, with the time no shorter than it saw.
- kind 10, C → owner (mmo server): `item i32, pos f32[3]` = 20 bytes: the Grunty food at `pos` gave
  this (`FoodMenu`).
- kind 11, C → owner (mmo server): `item i32, pos f32[3], thrown i32` = 24 bytes: the Spring of Myst
  at `pos` took `thrown` and gave `item` (`FountainMenu`).

Rolls close after 30 seconds. The dedicated server uses the same rules for its boxes
(see [server design](mmo-server.md), section 4h). A client that opens a box asks its owner
and waits for a kind 4 message naming it the winner.

### 4.5 Boss mirror (story bosses, milestone 6d)

A story boss is not in the snapshots: each client runs its own copy, and the owner sends
`kAffect(9999, 6000, hp, maxhp, alive)` and `kAffect(9999, 6001, x, y, z)` every 10 frames
(`net_enemies.cpp:1016-1032`); the client's copy takes the HP and eases toward the position while
it heard within 60 frames (`net_enemies.cpp:1035-1050`); Kite's hits on it go to the owner as
`kAffect(9999, t, …)` (`net_enemies.cpp:1587-1599`). Not needed for ordinary fields.

### 4.6 HP and conditions authority

Optional, server owners only. If the owner never sends `kHp`, `server_hp()` returns -1
(`online.cpp:3761-3771`) and the client keeps Kite's HP and conditions itself, applying the owner's
hits as they come: nothing below happens.

Once a `kHp` has come from the owner server (`net_enemies.cpp:922-1010`):

- Each frame the client compares Kite's HP with the last frame; a loss beyond the owner's own hits
  it applied goes as `kHpDelta(-n, 0)`; a gain as heal (1) up to the heals it saw, revive (2), and
  the rest as other (3).
- When the server's HP (if under 1.5 s old) has differed from Kite's for 30 frames, with nothing
  reported for 30 frames and no owner hit waiting, the client takes the server's: at 0 it knocks
  Kite out (a hit for his HP); otherwise sets his HP.
- So a server that sends `kHp` takes over the player's HP: it must subtract its own hits and take
  the player's reported heals, or the player's heals are undone a second later. The C++ server
  sends `kHp` on a change and every 30 frames, judges gains (heals one per 45 frames, revives only
  when down, other gains from a 5%-per-5-s allowance) (`server_world.cpp:193-234`,
  `server_world.cpp:672-676`).

Conditions (only after `kHp`, `net_enemies.cpp:816-883`): the client sends `kCondUp` on a change
(with claims) and every 60 frames; when the server's last `kCond` (under 1.5 s old) has differed
for 30 frames with no change of its own for 30 frames, it takes it. The note is 100 bytes,
`#pragma pack(1)` (`net_actions.cpp:88-93`, `server_world.cpp:79-86`):

| Off | Size | Field |
| --- | --- | --- |
| 0 | 32 | cond `i16[16]`: `ccCondition` dead..speed, as timers (`common.h:137-153`) |
| 32 | 4 | speedValue `f32` |
| 36 | 32 | temp `i16[16]`: `ccCharParamElement` raised/lowered amounts (battleAbility 8, attribute 6, tolerance 2) |
| 68 | 32 | time `i16[16]`: their timers |

The C++ server sends `kCond` only after the player's first `kCondUp` (`server_world.cpp:680`).

---

## 5. Minimal compatible server checklists

### 5.1 Transport core (both milestones)

- [ ] UDP socket on 47267 (or the configured port); parse `magic, type`.
- [ ] CONNECT: protocol 4, build 8, the same commit, content policy, slots; ACCEPT or REJECT with the exact strings
      players expect ([1.2](#12-packets)); re-send ACCEPT to a known address.
- [ ] Per link: packet seq, ack and 32 ack bits, reliable ids, in-order delivery with a reorder
      buffer, resend after `max(50, 1.5·rtt + 20)` ms (200 before an RTT), window 256, packets
      ≤ 1200 bytes, keepalive ≤ 100 ms, timeouts 10 s (both kinds).
- [ ] SYS_JOIN / SYS_LEAVE as in [1.6](#16-system-messages); DISCONNECT handling.
- [ ] Relay ([1.7](#17-how-the-host-relays)): broadcasts to all others (and consume), directed
      messages to the one link, `from` set to the sender; channels 1 and 2 and anything else
      untouched. Drop `kServer` from guests.

### 5.2 (a) A town-only host (milestone 2)

Beyond the transport and relaying:

1. On each join, after the SYS_JOINs: `kServer` `[20, 0x00]` reliable to the newcomer (no hub flag:
   a hub flag would make every field load wait 15 s for a `kServe` that never comes). Within 1.5 s
   if it ever uses `kServerKeeps`.
2. BBS: keep posts (dedupe by id). On a join send the newest ≤ 100 as `kBbs` to the newcomer. Take
   the newcomer's own catch-up (up to 100 `kBbs` addressed to the host) and pass each unknown post
   to every other player. Broadcast posts are relayed by the transport already; resending them is
   harmless (receivers dedupe).
3. Chat (`kChat`, `kTell`, `kPartyChat`), mail (`kMail`), presence (`kInfo`, `kState`), parties,
   trades, looks: relay only. Mail can't be kept for offline players: clients only send to peers in
   the session.
4. Optionally: lobby REGISTER every 2 s; `kNpc` town NPCs (after `kServer`); the `kState` relay filter.
5. Expect and ignore: `kInventory` (sent to every server peer on change), `kHeading` (only with a
   hub flag), `kAccount`/`kCharacterUp` (only with `kServerKeeps`).
6. Don't send `kNoInstance`: no current server has instances.

### 5.3 (b) The owner of one field (milestone 3)

Smallest set: `kServer`, `kServe`, `kEnemies`, `kAffect` (in: t 1/3/3000/13; out: t 1, 2000,
optionally 1000+t). Optional: `kHp`, `kCond`, `kCircle`, `kDrop`, `kLoot`.

Setup: pick the owner peer id: 0 (the host itself), or a virtual peer (SYS_JOIN it to everyone and
send its `kServer` with `from` = its id) if the server will own more than one place.

Sequence for a client walking into field F (keywords A, B, C) through a Chaos Gate:

| When | Who | What |
| --- | --- | --- |
| join | server → client | `kServer [20, 0]` (or with the hub flag 1, see below) from the owner peer id |
| loading | client | scene changes; its `kState` stops during the change and for 15 sends after (≈ 0.75 s) (`net_presence.cpp:456-463`). With a hub flag: `kHeading` to the host now, and the black screen holds until a matching `kServe` (≤ 15 s) |
| in F | client → all | `kState` 20/s: area 1, zone `A*1000000+B*1000+C`, floor -1, block -1, story -1, server S |
| at once, then every 2 s | owner → broadcast | `kServe [21, 1, 1, zone i32, -1, -1, -1]` (reliable). The client now has the owner; its own enemies are deleted |
| every 50 ms while the player is there | owner → that player | `kEnemies`: header `{10, n, -1, -1, zone, seq}` (seq increasing; start it high, see Gotchas) + n entries `{id, kind, anim, dead 0, hp, maxhp, pp, 0, pos, dir, 0}` |
| player hits | client → owner | (`kAffect(id, 3000, …)` if protection wore) then `kAffect(id, 1, dmg, skill, 0)` |
| owner applies | owner | hp -= dmg (capped as it sees fit); next snapshots carry the new hp; optionally `kAffect(id, 1000+1, dmg)` to the other players there |
| hp reaches 0 | owner | snapshots: `dead = 2`, the death animation's index |
| +90 frames (1.5 s at 60 fps) | owner → each player there | `kAffect(id, 2000, 0, 0, 0)` (reliable): experience. The id must still be in the snapshots |
| +30 frames (0.5 s) | owner | drop the entry from the snapshots (the client removes the puppet) |
| an enemy attacks | owner | snapshots: the attack animation index; at the hit moment `kAffect(enemy id, 1, damage, skill id, 0)` reliable to the victim (Kite takes it with the game's own hit reaction) |
| leaving | owner | stop the player's snapshots; `kServe on=0` (or another place) when nobody is left |

With the hub flag (`kServer [20, 1]`) the client also sends `kHeading` before it loads, so the
server can send `kServe` for that place first and the player's game starts with only the owner's
enemies (no own enemies flashing in, then deleted). Then every place any player heads to must get a
`kServe` from some server peer, or that player waits 15 s on its loading screen there, every time
(only a host that isn't server-run could send `kNoInstance` to end the wait).

What the server must know from the game's data (not from the protocol): which enemy kinds field F
loads (only those can be shown, [4.4](#kenemies-10-the-snapshot)); each kind's animation indices
(idle, move, attack, damage, death); ground heights (puppets are placed at the sent z); the
enemies' stats for HP and damage. The client computes experience and its own outgoing damage from
its own tables.

---

## 6. Gotchas

1. **kTell and kNoInstance are both 41.** The client goes by the sender: in an mmo server's session
   a 41 from the server is its private line to the player (why it sends them away, say); from
   another known server it's `kNoInstance`, taken from the host only and at exactly 8 bytes; from a
   player it's a tell. So an mmo server can't send `kNoInstance`.
2. **False acknowledgement of packet 0.** A DATA always carries `ack = remote_seq`, which is 0
   before anything was received (`net.cpp:154`, `net.cpp:787`), and the receiver applies `ack`
   before looking at anything else (`net.cpp:519-525`). A client that sends DATA before it has
   received the host's first DATA thereby "acknowledges" the host's packet 0, whose reliable
   messages are then never resent; if that packet was lost, the client's reliable stream from the
   host stalls for good (`next_expected` stuck, `net.cpp:566-578`). The C++ host has the same
   exposure. A Rust host avoids it by numbering its packets from **1**, and by sending
   `ack = 0xFFFF` (a number the client hasn't used yet) until it has received a DATA.
3. **The snapshot seq outlives the owner.** The client keeps the last accepted `kEnemies` seq for
   the whole session and accepts only newer ones (`online.cpp:1580`, reset only at `online.cpp:2523`).
   Each C++ owner counts from 1 (`online.cpp:3599-3601`), so a player who saw a long-running
   owner ignores a new owner's snapshots until its count passes the old one. A Rust owner should
   start its seq around `0x40000000` (newer than any small counter, by signed 32-bit difference)
   and keep it increasing across places.
4. **The place must match exactly**, including `story = -1` for ordinary fields and `zone` as the
   keyword number (`A*1000000+B*1000+C`) or `-field` for event areas; `kServe`'s floor/block only
   count in dungeons, but the snapshot header's floor/block must be `-1` in fields
   (`net_enemies.cpp:110-111`, `net_enemies.cpp:561`). `kServe` must be exactly 10 bytes
   (`online.cpp:1193`) and `kEnemies` exactly `12 + 34·count`.
5. **One place per server peer** (`g_servers[peer]`, `online.cpp:1205`). To own several fields at
   once a server needs several peer ids (virtual instances, [3.4](#34-hub-and-instances-c-layout-for-reference)).
6. **Experience is the client's** (`net_enemies.cpp:1117`), from its own enemy table, and only if
   `kKilled` arrives while the puppet still exists. Send it before removing the enemy from the
   snapshots; the snapshots are unreliable but `kKilled` is reliable, so keep the dying entry in
   the snapshots for a while after sending it.
7. **The client computes its own damage** against its copy of the enemy and sends the number
   (`net_enemies.cpp:1619`); the owner must cap it (the C++ server does, `server_world.cpp:939-962`).
8. **All `kAffect` values are 16-bit** (`online.cpp:3647-3648`): the boss position in `kBossPos`
   is truncated to int16 (`net_enemies.cpp:1029`), so positions beyond ±32767 wrap.
9. **Affects queue while out of the field** (`online.cpp:1618-1620`, applied only in
   `PC_NetEnemiesFrame` in a field, `net_enemies.cpp:1869-1896`): don't send hits to a player who
   has left the place, or they land in the next field.
10. **Puppets need loaded kinds and real heights.** A kind the field didn't load is skipped
    (`net_enemies.cpp:358-364`); puppets keep the sent z (`net_enemies.cpp:374`,
    `net_enemies.cpp:1429-1431`). Only 4 new puppets are made per snapshot (`net_enemies.cpp:578`),
    and new entries with `dead >= 2` are never made.
11. **Field coordinates wrap.** A field wraps at its edges and each game keeps the copy of a point
    nearest its own Kite (`net_enemies.cpp:85-100`, `net_enemies.cpp:1434-1438`): the owner's
    coordinates may differ from a client's by the field's size; the client handles the wrap when
    following.
12. **`kHp` is a commitment.** Sending it once switches the client into server-HP mode for as long
    as that server owns its place (`online.cpp:3761-3771`): the server must then track the
    player's HP (its own hits, the player's `kHpDelta`) or the client's HP is overwritten.
13. **Joins come with a BBS flood:** each client sends the host up to 100 `kBbs` right after
    connecting (`online.cpp:1117-1122`), and the C++ host sends each joiner up to 100.
14. **Reconnecting from the same address** gets the old link back: sequence
    numbers and reliable ids continue from the old session, which a restarted client doesn't
    expect. Clients bind an ephemeral port (`net.cpp:997`), so this is rare.
15. **Unreliable messages that don't fit are dropped** at the end of a flush (`net.cpp:837`); the
    loop normally sends extra packets instead, so this only matters if a sender's message can't fit
    an empty packet (impossible within `kMaxMessage`).
16. **The `from` byte is the host's to set.** Guests can't spoof it (`net.cpp:467`), but whatever
    the host writes is believed (`net.cpp:457`): server-only messages are trusted on the strength
    of a prior `kServer` from that id (`is_server_locked`, `online.cpp:614-617`).
17. **Structs are memcpy'd with `#pragma pack(1)`** (`online.cpp:99-148`, `online.cpp:172-187`,
    `presence.h:111-139`, `net_actions.cpp:78-93`, `server_world.cpp:79-86`): no padding; only
    `imoq_enemy == EnemyMsgEntry` is static_asserted (`online.cpp:4588`); the other sizes above
    (InfoMsg 95, StateMsg 44, NpcMsg 64, EnemyMsgHead 12, entry 34, imoq_drop 40, note 100) are
    computed from the field lists, not asserted.
18. **`kParty` is not checked to come from the leader** (`online.cpp:1534-1553`): any peer can put
    a client into a "party" with a named owner. A server shouldn't rely on or send this; `kServe`
    is the owner mechanism.
19. **Hit messages are taken from the owner only.** A client drops a `kAffect`, `kEnemies`,
    `kHp`, `kCond`, `kDrop` or `kCircle` from a server that isn't its owner at that moment (place
    mismatch, e.g. the player just left) (`online.cpp:1164-1184`, `online.cpp:1575-1591`,
    `online.cpp:1612-1622`, `online.cpp:1762-1773`).
20. **Frame-based timings are game frames.** 90 + 30 frames for a death, 30 frames for HP/condition
    adoption, 60 for condition resends are counted in the game's frames (`PC_NetFrame` per frame of
    the game control thread, `net_presence.cpp:1281-1298`), not milliseconds; the C++ owner's are
    the same. Snapshot and presence rates are by the clock (50 ms).

## 7. Dedicated sessions with more than 15 players

See [raising the player cap](mmo-server.md#raising-the-player-cap). The server uses
`mmo/net` and `mmo/server`, and the client uses `port/net` and `port/game/net_*.cpp`.
Sections 1-6 still apply unless noted. Player hosts use one shared numbering scheme
and leave bit 0 of the ACCEPT flags clear.

### 7.1 What changes, in one paragraph

Each client keeps its own small numbering of the others: **local ids**, one byte, as peer ids
are today. The server decides who gets a local id on which client (its **view**: the party,
then people in the same place, then the nearest) and translates every message's `from` and
`to`, and the peer ids inside the few payloads that carry them, between its own numbering
(16-bit connection ids, any number of players) and each receiver's. To the client a player
coming into view is a `Joined` and one leaving it a `Left`, as now, so most of the game's
network code doesn't change. Guests no longer reach each other through a blind relay: every
message goes through the server's translation, and a message to someone outside the sender's
view is dropped.

### 7.2 CONNECT and ACCEPT

As [1.2](#12-packets): CONNECT's `ids` says how many local ids the client can hold (its
`kMaxPeers`: 32); the mmo server refuses fewer than 3
("the game holds too few players"). Its ACCEPT is `your_id` = **1**, protocol 4, `flags` bit 0
set (server-run). The server's own id is 0 (`HOST`), as always.

### 7.3 Local ids

A client's local ids are `0 .. ids - 1` (CONNECT's `ids`), never 0xFF (`BROADCAST`). The server
lays them out, at 32:

| Local id | Who |
| --- | --- |
| 0 | the server itself (`kServer` from it, as now) |
| 1 | the client itself |
| 2 .. 31 | whoever is in the client's view, each given the lowest free id: players, and the server's own peers this client needs (the field or floor serving its place, the town's script-NPC peers) |

A client may assume nothing about the ids beyond "0 the server, 1 me": the system messages (7.4) and `kServer` say who is what.
A local id names one player or server peer until its `Left`; after it, the same id may name
someone else.

### 7.4 System messages

Channel 0xFF from the server, reliable, as in [1.6](#16-system-messages):

```
SYS_JOIN   what=1 | local u8 | name str8 | player u32 | flags u8
SYS_LEAVE  what=2 | local u8 | reason str8
```

- `player`: the lasting player id (the account's id on this server; 0 for a server peer). The
  same player keeps it across view changes, logins and server restarts: it is what a friends
  list, a block list or a tell out of view (7.7) names.
- `flags` bit 0, **in view**: the player was already in the session and has just come into this
  client's view; the client shouldn't announce an arrival ("X has come"). Without it, a real
  arrival.
- SYS_LEAVE `reason` `"view"`: they are still in the session but out of view; the client shouldn't
  announce a departure. Other reasons as now (`"left"`, `"timed out"`, ...).
- Right after a player's SYS_JOIN, before anything else from them, the server sends that player's
  latest `kInfo` (and their looks offer on channel 2 if they have one), `from` their local id:
  views aren't symmetric (A may see B while B doesn't see A), so B's game can't be relied on to
  send A its `kInfo` on `Joined`. A client still sends its own `kInfo` on each `Joined`, as now;
  the server forwards it if the receiver has the sender in view and keeps it for later.

### 7.5 Routing

Every message from a client has `from` = its own local id (1) and `to` one of its local ids or
0xFF. The server:

1. Translates `to`: 0 is the server; another local id is the connection it names on that client;
   0xFF means **everyone who has the sender in view** (not "everyone": a town of 200 doesn't hear
   each step), except as 7.6 says for chat. A `to` that names nobody (a stale local id after a
   `Left`) is dropped.
2. For each receiver, writes `from` as the sender's local id on that receiver. A receiver that
   doesn't have the sender in view doesn't get the message (unless 7.6).
3. Rewrites peer ids inside the payloads of 7.6's table into the receiver's local ids.
4. Paces unreliable `kState` by distance: full rate (20 a second) within the same place and close
   by, lower farther away (a server setting; the client already draws others 100 ms behind and
   copes with gaps).

### 7.6 Payloads that name players

Rewritten by the server per receiver, local id for local id. A player the receiver doesn't have in
view is written as **0xFE** ("someone out of view"). The party is always in view (the view's first
rule), so a party's own messages never need 0xFE.

| Message | Field(s) |
| --- | --- |
| kState (2) | `story i8` (an event area's story owner) |
| kParty (6) | `leader u8`, `member u8 × n`, `owner u8` (0xFF kept as "the leader") |
| kServe (21), kStoryState (28) | `story i8` (-1 kept as "shared") |
| kLoot (14) kind 4 | `winner i8`, `player u8` in each `(player, choice, roll)` (the name str8 already says who won) |
| kLoot (14) kind 5 | `player u8` in each `(player, choice)` |
| kAffect (12) 1000 + t | p1's low byte, when it's 0x100 + a player |
| kMember (19) kind 1 (an action's note), target kind 2 (a player) | the target's number, `data[6]`. An enemy's or an NPC's is the same for everyone and stays. Left as it was, "myself" (1) read as each other game's own Kite: an Antidote cured them |

In 7.6's fields a player out of view is 0xFE, which is **-2** as an `i8`: kept distinct from -1
("shared", "the leader"). A client that tests `story >= 0` for "a player's" reads -2 as shared;
the client takes -2 as "someone out of view".

Messages that only travel between two players (kInvite, kAnswer, kTrade, kTell, kPartyChat)
carry no peer ids inside: their `from`/`to` translation is enough. Three kinds of message change
reach in a server-run session:

- **Chat (kChat, 3): the whole session's.** Those who have the speaker in view get it
  relayed, and everyone else, wherever they are, gets it from the server as kSaid (7.7): each
  once. (Until 2026-12-19 only those in the same place did, so past a view's 30 or so players, or
  in another channel of a town, some lines were missed.)
- **The board (kBbs, 18): the server keeps it.** A client
  sends its post `to` the server (0) only; the server keeps it and sends it to **everyone in the
  session** (not view-limited), `from` 0. At login (after ACCEPT, before or after the first
  SYS_JOINs) the server sends its newest 100 posts, once. A client in a server-run session sends no catch-up,
  neither to newcomers nor to the server; the server's board is the board.
- **Mail (kMail, 17)** to a player in view works as now. To anyone else, by lasting id: kMailTo
  (7.7); the server delivers it as a kMail `from` 0 (the kMail's own `from` str8 says who wrote
  it), at once or when they next log in.

### 7.7 New messages (channel 1)

| Type | Layout | Dir. | |
| --- | --- | --- | --- |
| kSaid (50) | `[50, player u32, name str8, text str8]` | S → C | a chat line from someone not in view, wherever they are; `player` 0: from no player ("The World", or `[Discord] NAME`). The client shows it as chat under `name` |
| kTellTo (51) | `[51, player u32, text str8]` C → S; `[51, player u32, name str8, text str8]` S → C | C → S → C | a tell to anyone in the session by lasting id, in view or not; the server delivers it (or answers kTellTo with `player` 0 and the text "not here") |
| kChannels (52) | S → C `[52, town i8, channel u8, count u8, players u16 × count, total u16, cap u16, why u8]`; C → S `[52, channel u8]` | S ↔ C | town channels (7.10b). S → C: the player's town (-1 outside towns), their channel (1 and up; 0 outside), the town's channels' populations, the server's total (the game's "N online", which would otherwise count only those in view), the channel size, and `why`: 0 periodic or done, 1 the channel asked for is full, 2 kept with the party, 3 kept as the wish (not in a town, or for a named town), 4 a listing of another town (channel 0). Sent on entering or leaving a town, after a move (after its SYS_JOINs), on a request, and every 2.5 s to everyone. C → S: a channel of the current town (0 any with room; one past the last: a new one), kept as the wish for the next town too; `[52, 0xFF, town i8]` lists that town's channels (the gate; answered with why 4); `[52, channel u8, town i8]` is a wish for that town only, never a move (answered with why 3) |
| kNamed (54) | `[54, name str8]` | S → C | the name the player goes by on this server (unique: `NAME#2` when another account has theirs); sent when first set and on each change. A client uses it wherever it compares a name with its own (a tell to "me") |
| kMailTo (53) | `[53, player u32, face u8, title str8, body_len u16, body]` (title ≤ 24, body ≤ 400 as kMail's) | C → S | mail to anyone with an account on the server, by lasting id; delivered as kMail (7.6); kept for an offline player; answered with a kTellTo `player` 0 "no such player" when there's no such account |

### 7.8 What stays the same

Packets, DATA, acks, reliability and the 1024-byte message limit; channels; every message layout
not named above; field ownership (`kServer`/`kServe` from the server's peers, now on
per-client local ids); the HP and condition authority; looks on channel 2 (offers come from the server's
cache per 7.4).

### 7.9 The lobby

Lobby protocol 4, [1.8](#18-the-lobby-optional): u16 player counts (200 of 500), a paged LISTING,
flags for dedicated and official servers, and each session's `ws` address for browsers, which list over the Rust lobby's WebSocket
(`/lobby`) and join at `ws` with no JOIN/PUNCH.

### 7.10 For the client side (checklist)

1. CONNECT's `ids`; ACCEPT's protocol and flags (bit 0: the server-run behaviour below).
2. SYS_JOIN's `player` and `flags`, SYS_LEAVE's `"view"`: no arrival/departure notices for view
   changes; keep the lasting id per local id for the UI.
3. 0xFE in the 7.6 fields: "someone out of view" (e.g. a loot roll's line without a slot).
4. kSaid, kTellTo, kMailTo.
4a. The board: posts `to` 0 only; no catch-up sent; the server's posts come `from` 0.
4b. "N online" is kChannels' `total`.
4c. Town channels (7.10b): the gate lists the last kChannels' channels; the request may go before
    the warp (kept as the wish) or from a menu in town; `why` says what became of it.
5. Reset everything kept per peer on `Left` (it already does: a local id is reused).
6. Don't rely on a peer that joined answering with its `kInfo` (the server sends it, 7.4).

### 7.10a How the mmo server fills the view (implementation)

- **Order:** the party, the server peers of the places the player is in or entering, the players in the
  same place (a town is the same place only in the same town) nearest first, then everyone
  else nearest first. Recomputed every 10 frames and at once when the player changes place, so a
  field's peer is in view before it speaks.
- **Intros:** a player's latest kInfo; a field's kServer and kServe (its story byte written per
  receiver); a floor's kServer (its kServe follows per room as before).
- **Pacing** (`Host::set_pace`, unreliable kState only): every one from the party and players
  within 3000 units in the same place, one in 2 farther in the same place, one in 4 elsewhere.
- **Lasting ids:** a stand-in (0x8000_0000 and up) from the moment the server lets a game in, the
  account's (the `players` table of mmo.db, under 0x8000_0000) once its kAccount comes; both
  find the player for kTellTo/kMailTo while they're here. Mail to an account that's away is kept
  (50 each, `mail` table) and given at its next kAccount.
- **The board:** a post sent to the server, or broadcast by a game not everyone sees, is sent on
  by the server to the rest.
- **Names are unique per server.** The server, not the net layer, sends each kInfo on (to those
  who see the player, and as the intro for those who come to), with the name the player goes
  by here: the first account to come with a name keeps it (mmo.db `names`), later ones are
  `NAME#2`, `#3`, ... (cut to kInfo's 23 characters), told once by a kSaid with `player` 0 from
  "The World" (for the player to read) and by kNamed (for their game). Before a game's kAccount, unique among those here. kSaid, kTellTo and kMail's
  `from` use the same name. A client keys the players it knows by lasting id, not by name.

### 7.10b Town channels (implementation)

Each player in a town (area 0) is in one channel of it: a copy of the town. Players in another
channel of the same town are never in view (they'd stand on the same ground); chat crosses channels
(kSaid) and the board is server-wide; fields and floors are unchanged (a party's).
- **Entering a town:** a party member's channel if one is in that town (why 2 if the player
  wished for another); else the wished channel if it has room; else the first with room (why 1
  if the wish was full); else a new one. Room is `channel-size` (50); the party rule may overfill.
- **Moving (C → S kChannels in a town):** a player alone moves if it has room; a party's leader
  moves the members in that town and channel if there's room for all; a member's own request is
  refused (why 2). Everyone in the town has their view brought up to date at once (the old
  channel's SYS_LEAVE "view", the new one's SYS_JOIN in view with intros), then the movers get
  kChannels.
- **The gate:** `[52, 0xFF, T]` lists town T's channels (why 4, channel 0) when the player picks
  a town; `[52, N, T]` just before the warp is the wish for T only (a wish without a town is for
  whichever town comes next). Live (2026-12-11, two games): size 1 kept them apart with chat per
  channel and refused a full channel; size 2 moved one away and back with view leaves and joins
  and the note after the joins.
- **Measured:** 500 bots in one town: 10 channels of 50, 6.9 ms frames (17 most), kSaid 0.6 a
  second per player instead of 14.

### 7.10c Character slots and linked devices (implementation)

`kServer`'s flag `kServerSlots` (16, with `kServerKeeps`) says the account behind a player's key has
several characters. Then `kAccount` (38, the device's 16-byte key) is answered with `kSlots`, and no
`kCharacter` comes until one is chosen. Without the flag (the engine's server) `kAccount` is
answered with `kCharacter` as before.

| Message | Layout |
|---|---|
| `kSlots` 55, S to C | count u8 (8), note str8 (what came of the last choice, at most 31 characters, or empty), then per slot: 0 empty, or 1 (2: a name with characters the menus can't type), name str8, level u8, class u8, volume u8, days since it was saved u16, 1 the one saved last |
| `kSlotDo` 56, C to S | what u8, slot u8 (1 and up), text |
| `kLinkCode` 57, S to C | minutes it's good for u8, the code (`ABCD-EFGH`) |

`kSlotDo`: 0 choose (then `kCharacter`: kept, or new for an empty slot, whose first `kCharacterUp`
starts it), 1 delete (text: the name as typed, in any case, or `DELETE` for a name of kind 2; a new
`kSlots`), 2 ask for a code (`kLinkCode`), 3 use a code (text; the device's account becomes the
code's; a new `kSlots`), 4 the list again (the only one taken once a character is chosen: to change
character the game joins again). A character chosen while another connection plays it: that one gets
a `kTell` and leaves a second later, then this one gets `kCharacter`. Five wrong codes end a
connection's tries.

### 7.10d Staff

The dedicated server sends these messages directly. Clients accept them in server-run sessions.
Older clients ignore unknown message types. See [Staff](mmo-admins.md#staff-moderators-game-masters-admins).

| Message | Layout |
|---|---|
| `kStaff` 58, S to C | `role u8` (0 player, 1 moderator, 2 game master, 3 admin). The sender ID identifies the player. A server sender ID identifies the receiver's own role. |
| `kBlocked` 65, S to C | `n u8, n × (name str8, k u8, k × name str8)`: whom the player blocked, each with the names of their characters. Sent once the account is known and at every change. The server holds back what blocked players write; the client also hides their earlier lines and posts. Blocks and reports are made with `/block`, `/unblock` and `/report` lines (kChat). |
| `kMove` 59, S to C | `area i8, town i8, zone i32, floor i8, block i8, dungeon u8, server i8, position 3 f32, keep_party u8`. Total 24 bytes including the message type. `keep_party` is 1 to stay in the party. |

`kSaid` and `kTellTo` append the speaker's role byte after the text for staff. The server watches
`kState` for arrival for up to 100 seconds. Dungeon moves select the destination party's instance
until the moved player returns to town. Town moves select the destination channel even if full.

### 7.11 Open

- Whether `kState`'s pacing needs a field telling the receiver the sender's rate (so it can ease
  over longer gaps). Probably not: it draws by `time_ms`.
- Friends and block lists by lasting id: not part of this step.
