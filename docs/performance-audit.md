# Performance audit (December 2026)

An audit of the whole port for performance improvements, done on 2026-12-05 against the `server`
branch at `11258c2` (which contains `main` and `online`). Most of it has been fixed since: a **Fixed**
line under a finding's heading names the commit. Still open are N9, N11, T4 and R4, and what the lines
of N1, N3, S4, S6, U7 and M3 say is left. The rest of each finding, and the summary, describe the port
as it was on that day. The dedicated server it measured (`--server`, hubs and instances) is gone,
replaced by the Rust server in `mmo/` on online. The online and server branches have been rebased since,
so their commits named here aren't in today's history.

- **Line numbers** are as of `server` `11258c2`. Each finding names the branch its code lives on.
- **Evidence** is one of:
  - **Measured**: a run confirmed it.
  - **Traced**: found by reading, and the code path was followed a second time to check it.
  - **Read**: found by reading in a review pass. The cited lines were checked to exist; the logic
    was not traced again.
- **Estimates** are arithmetic from the code or general knowledge, not timings. They are marked.

## Summary

Single-player performance needs no work. On a laptop with an RTX 5060 the game uses a fifth of one
core and 5% of the GPU at 60 fps, and runs at 1,300 to 1,900 fps when unpaced. No graphics setting
changes that on this GPU. The work worth doing is elsewhere:

| Rank | Finding | Branch | Evidence | Details |
|---|---|---|---|---|
| 1 | Network traffic scales with the frame rate | online | Measured | [N1](#n1-send-rates-follow-the-frame-rate) |
| 2 | A hub relaunches a failing instance twice a second, forever | server | Measured | [N2](#n2-a-hub-relaunches-a-failing-instance-forever) |
| 3 | An idle dedicated process costs 4-5% of a core | server | Measured | [N3](#n3-idle-dedicated-processes-cost-4-5-of-a-core-each) |
| 4 | Messages wait for a 20 Hz pump; board posts flood every join | online | Traced | [N4](#n4-the-20-hz-pump-is-the-only-reader), [N5](#n5-board-catch-up-on-every-join) |
| 5 | Texture pack memory is not capped; textures are decoded again and again | main | Traced | [T1](#t1-colour-replacements-are-never-evicted-and-are-decoded-twice), [T2](#t2-one-finished-png-makes-every-waiting-texture-decode-again) |
| 6 | Half of a UI mod's frame cost is host overhead | main | Measured | [U1](#u1-the-whole-game-table-is-rebuilt-for-every-mod-every-frame), [U2](#u2-style-names-are-looked-up-by-building-strings) |
| 7 | Start-up and the first-start build do avoidable work | main, online | Traced | [S1](#s1-the-first-start-build-round-trips-every-member-for-a-log-line), [S3](#s3-every-start-hashes-every-shared-mod-file) |
| 8 | Mod files are read slowly under the disc lock | main | Traced | [M1](#m1-deflated-zip-entries-are-inflated-whole-under-the-disc-lock), [M2](#m2-files-a-mod-extends-are-read-one-sector-per-call) |
| 9 | Server scripting and looks keep and rewrite more than they need | server, online | Read | [N7](#n7-lua-player-data-is-rewritten-for-every-known-player), [N8](#n8-looks-on-dedicated-hosts) |

## Measurements

Windows figures are from a laptop with an RTX 5060 at 1280x720, on the default settings unless
said. Linux figures are from WSL2 with 16 logical CPUs and software Vulkan (llvmpipe), so only CPU
time, thread counts and packet rates from Linux mean anything.

| Case | Result |
|---|---|
| Town at 60 fps (Windows) | 0.2 of a core, 4-5% GPU, 151 MB VRAM, 465-527 MB private memory |
| Unpaced, town (Windows) | 1,700-1,900 fps, about 380 draws a frame |
| Unpaced, dungeon (Windows) | 1,300-1,450 fps, about 420 draws a frame, 0.2 ms to record them |
| Unpaced, dungeon, 2560x1440 | about 1,300 fps, GPU 42% |
| Unpaced, dungeon, 2560x1440 with 4x MSAA | about 1,300 fps, GPU 72%, 365 MB VRAM |
| Depth of field off, shadows off or classic, PS2 texture filter | no change in frame rate |
| Launch to first frame (Windows) | 0.9 s |
| Late frames, town to dungeon, 130 s at 60 fps | 7 over 20 ms: 3 at start-up, 2 at the town load (worst 33 ms), 2 within 1 ms of the threshold |
| Obsidian UI mod, unpaced town (Windows) | 1,160 fps against 1,745 without: +0.29 ms a frame |
| Dedicated server, idle (Linux) | 4-5% of a core, 88 MB, 6-7 threads |
| Dedicated server with 3 guests in town (Linux) | 5% of a core |
| Hub with one spare instance, nobody connected (Linux) | 4.3% + 4.5% of a core, 86 + 59 MB |
| Memory over a run (Linux) | flat at about 192 MB |

The unpaced runs are CPU-bound: the frame rate does not fall as the GPU load rises from 24% to 72%.
In the steady state no new textures or meshes are uploaded.

## Online play and dedicated servers

### N1. Send rates follow the frame rate

**Fixed** on online in `331aca7`: presence, enemy snapshots and NPC members are paced at 20 a second by the clock (`imoq_net_pace`). In `423cff0` the host sends players' state at full rate only to those in the same place and once a second to the rest (tested: three players, one warped to a dungeon, got one a second from each in town; those in town still had each other's at full rate). Left: newest-wins queueing. The unreliable channel carries more than replaceable state (one-off events share it), so the queue cannot tell which message a newer one replaces; at 20 a second the queue no longer backs up.

Branch: online. Evidence: measured at low frame rates, extrapolated above them.

- **Where:**
  - `port/game/net_presence.cpp:1314`: the player's own state, every second frame.
  - `port/game/net_enemies.cpp:1852`: the field owner's enemy snapshot, every second frame.
  - `port/game/net_members.cpp:934`: the leader's party members, every second frame.
  - `port/game/net_enemies.cpp:988-1003`: boss state every 10 frames, sent reliably.
  - `port/game/server_world.cpp:651` and `:659`: HP and conditions at least every 30 frames.
  - `port/net/net.cpp:355-364`: every unreliable message is queued; a newer one never replaces an
    older one of the same kind.
  - `port/net/net.cpp:458-481`: the host relays each broadcast to every other link.
  - `port/net/online.cpp:2975`: state is broadcast to all peers, whatever place they are in.
- **What:** with the dynamic timestep (on by default) the game's control thread runs once per
  rendered frame, so every "every N frames" send rate scales with the frame rate.
- **Measured:** one guest in town, traffic on loopback. A server alone sends nothing. With the
  guest at 26 fps there were 22 packets a second (1.6 KB/s); at 38 fps, 28 packets a second
  (2.1 KB/s). Six more packets for twelve more frames is one message per two frames.
- **Not measured:** higher rates (the Linux machine has no GPU). By the code that is 30 state
  messages a second at 60 fps, 72 at 144 Hz and about 750 with vsync off. `docs/online.md` says
  about 15-20.
- **Sizes, from the source:** a state message is 50 bytes. An enemy snapshot is 18 bytes plus 32
  per enemy: 210 bytes for 6 enemies, 946 for 29. Estimate: an 8-player session on a player's
  machine at 60 fps sends about 73 KB/s for presence alone, and 2.4 times that at 144 Hz.
- **Also:** the 30- and 60-frame authority windows shrink at high frame rates for the same reason.
- **Fix:** pace sends by the clock (15-20 Hz). Keep only the newest unreliable message per kind and
  destination in the queue. Send full-rate state only to peers in the same place, and about once a
  second to the rest. `send_owned` (`port/net/online.cpp:623-631`) sends one copy per player from an
  instance to the hub; one message with several destinations would do.

### N2. A hub relaunches a failing instance forever

**Fixed** on server in `8f3d7c2`: the hub waits 1, 2, 4 ... up to 60 s after each instance that fails at start, and the third failure points at its log.

Branch: server. Evidence: measured.

- **Where:** `port/net/online.cpp:1978-2112` (`hub_tick`), `:1926-1966` (`spawn_instance`).
- **What:** an instance that has ended is removed, and the rule that keeps one spare starts another
  on the same tick. The tick runs every 500 ms. There is no backoff and no limit.
- **Measured:** with an instance made to fail at start (its base file removed), the hub launched it
  40 times in 20 seconds and kept going.
- **Cost:** each launch copies the memory card folder and starts a process, both under the online
  lock on the pump thread. The instance's log is opened for appending and never rotated
  (`port/net/spawn.cpp:154`). In the test the instance exited at once, so the hub stayed at 6% of a
  core. An instance that fails later in its start-up costs a game start each time.
- **Why it matters now:** this is the first thing to look for in a report of a server using a lot
  of CPU: `[hub] instance N ended` followed by `[hub] started instance N`, repeating.
- **Fix:** back off (doubling up to a minute, say), and after a few failures stop and say so in the
  log. Do the copy and the spawn outside the lock.

### N3. Idle dedicated processes cost 4-5% of a core each

**Fixed**: a server's loop runs at 30 Hz without the spin (server `34f98ce`), the network thread waits for its next tick (online `027f4c5`), and the audio feeder sleeps until a stream plays (main `623b142`). An idle server now takes about 2% of a core. Then an instance with no place runs at 5 Hz and wakes on its assignment (server `b877382`): 0.8% of a core while it waits, and the first place served 5-20 ms after the hub assigns it. Left: the DMA thread's wake (0.2% of a core; running chains synchronously on a server would change its timing).

Branch: server (the loop and the audio feeder are main's). Evidence: measured.

- **What:** a `--server` process with nobody connected uses 4-5% of a core. A hub always keeps one
  spare instance, so a hub with `--instances` idles at about 9%, and each further instance adds the
  same whether or not it has a place to run.
- **Per thread, measured:**

  | Thread | CPU | Wakeups a second | Cause |
  |---|---|---|---|
  | Game | 2.4% | 60 | runs once per host frame |
  | Host loop | 1.4% | 120 | 60 Hz loop that sleeps, then spins the last 250 µs |
  | Network | 0.6% | 244 | `select` with a 4 ms timeout |
  | DMA | 0.2% | 120 | woken every frame though a server drops the work |
  | Pump | small | 20 | 50 ms sleep |

- **Where:** `port/main.cpp:2048-2074` (pacing and the spin), `port/host/host_headless.cpp:261`
  (the headless display rate is 60 Hz though the game ticks at 30), `port/net/net.cpp:900` (the
  timeout), `port/ps2/audio.cpp:849` (the audio feeder polls every 5 ms with no stream playing).
- **Fix:** in server mode run the loop at 30 Hz without the spin, block on the socket until there is
  something to do, and do not start the audio feeder or wake the DMA thread. Give an instance with
  no place a much slower loop. Estimate: 1-2% of a core per process afterwards.

### N4. The 20 Hz pump is the only reader

**Fixed** on online in `6f83bd6`: the pump wakes when the network thread has an event and does its own periodic work every 50 ms. Then on server in `e3d4795`: the hub assigns an instance as the player's heading arrives (measured 5-56 ms from heading to assignment, was up to 500 ms).

Branch: online. Evidence: traced; the latency sums are estimates.

- **Where:** `port/net/online.cpp:2138` (the only `poll`), `:2254` (`sleep_for(50 ms)`), `:1536-1551`
  (only the newest enemy snapshot is kept), `:1981` (`hub_tick` every 500 ms).
- **What:** every message that arrives waits up to 50 ms for the pump, on top of the sender's 16 ms
  flush, and again at the host when it is relayed.
- **Effect (estimates):**
  - A hit from a member to the field's owner gains about 55 ms on average and 105 ms at worst before
    any network time. Through a hub and an instance it is about double.
  - Snapshots arrive 30 times a second or more and are used 20 times a second, so a third or more
    are sent, relayed and thrown away.
  - Looks transfers are held to about 320 KB/s by the pump's rhythm.
  - A player waits up to 500 ms on the loading screen before the hub assigns an instance
    (`port/game/net_presence.cpp:553-580`).
- **Fix:** wake the pump from the network thread with a condition variable, or drain events on the
  game thread each frame. Assign an instance when the player's heading arrives.

### N5. Board catch-up on every join

**Fixed** on online in `6f83bd6`: only the host serves catch-up (and a joiner sends its posts to the host alone), the host relays new posts, and the board file is saved once per batch.

Branch: online. Evidence: traced; the totals are estimates.

- **Where:** `port/net/online.cpp:2154` (on every join), `:1089-1097` (`send_bbs_all`: the last 100
  posts, each its own reliable message), `:1610-1616` (a linear search for each post received, then
  the whole board file rewritten per new post, under the online lock).
- **What:** every peer, the hub and every instance included, sends its last 100 posts to each peer
  it sees join, and the joiner does the same to each of them.
- **Effect (estimate):** one join into a 12-peer session is about 2,200 reliable messages, 0.3 to
  1.5 MB, nearly all duplicates and most relayed through the host. They share the ordered stream
  with the joiner's own setup, which waits behind them.
- **Fix:** only the host or hub serves catch-up, after an exchange of post ids. Instances skip the
  board. Save once per batch.

### N6. Hub instance management

**Fixed** on server: with no instance free and none able to start, the hub tells the players and their games stop waiting at once (`779eb1d`; tested: a second player warping elsewhere waited 0.0 s instead of 15 s per place). Instances have their own slots (`7fa1214`): a session holds 15 players and up to 16 instances, an instance known by the key its hub gave it. Travel (`52cf33d`): an instance catching up takes the stairs straight into its players' room, and the stair position is read from the right table entry (it was swapped). Measured, a freed instance went from area 17's field to area 14, floor 1, room 4 in four steps 11 frames apart: scene-by-scene travel itself is not slow, as an instance's players wait for it at each scene.

Branch: server. Evidence: read.

- **No "none free" answer:** when every instance is busy the hub tells the player nothing, so each
  scene entry waits out the full 15 seconds (`port/game/net_presence.cpp:532-551`).
- **Shared slots:** players and instances share the session's 15 guest slots.
- **Travel:** an instance reaches its place one scene change at a time (town, gate, field, dungeon,
  stairs, room): `port/game/server_world.cpp:314-437`.
- **Fix:** an explicit "no instance" reply, and see N2 and N3.

### N7. Lua player data is rewritten for every known player

**Fixed** on server in `c20106a`: a player's file is written only when its text changed since the server last wrote it, and a leave saves only the leaver. Players are still not evicted (a script may hold their table).

Branch: server. Evidence: read; timings are estimates.

- **Where:** `port/net/scripts.cpp:1065-1104` (`save_data`), `:1563-1567` (on each leave),
  `:1611-1615` (every 30 seconds), `:1032-1062` (`push_data`: read and parsed on the game thread
  the first time a player is seen; never evicted), `:480-519` (`npc_look` reads up to 4 MB on the
  game thread).
- **What:** there is no dirty flag, so each save writes one file per player name the server has
  ever loaded.
- **Effect (estimate):** a hub that has seen 200 names does about 200 write-and-rename cycles every
  30 seconds and on each leave: tens of milliseconds on Linux, more on Windows with antivirus.
- **Fix:** a dirty flag per player, save only the leaver on a leave, evict players who left, write
  on a background thread.

### N8. Looks on dedicated hosts

**Fixed** on server in `7117a39`: a dedicated host no longer fetches or builds players' looks (its relay passes them on; it still offers its scripts' NPC looks). Then on online in `d51299f`: a built look is shared by hash between players and rejoins, released when its players leave, and dropped after 5 minutes unused (sooner when the 256 MB limit needs room; `IMOQ_LOOKS_UNUSED_MS` shortens it for tests); chunks go unreliably, the receiver asking again for missing ones after a second, so they no longer hold up the ordered stream. Tested on Windows with a host and two guests.

Branch: online and server. Evidence: read.

- **Where:** `port/main.cpp:98` and `:1468` (`--looks on` by default; only instances get `off`, at
  `:1502`), `port/net/looks.cpp:491-595` (`tick`), `:316-318` (built looks kept "until the game
  ends"), `:35-46` (the limits).
- **Wasted work:** a hub or a single server fetches and builds every player's body look (up to 2 MB)
  and voice look (up to 24 MB compressed) though it draws nobody.
- **Memory:** built files are never dropped, nor shared by hash across rejoins, so a long-running
  process climbs to the 256 MB limit and then refuses new looks. Long client sessions do too.
- **Transfers:** they have no congestion control and share the ordered reliable stream with play.
- **Fix:** dedicated hosts pass looks on without building them. Share by hash and drop on leave.
  Limit the transfer rate or give transfers their own stream.

### N9. Blocking work under the one online lock

**Left for now:** the board and mail files are a few KB and are also written by game-thread calls while offline, so writing them outside the lock needs ordering between writers; the instance start (the large case) is rare since N2's backoff, and moving it out needs a placeholder instance through the hub's bookkeeping.

Branch: online and server. Evidence: read.

- **Where:** `port/net/online.cpp:455-548` (character load, store, take), `:993-1008` (`save_mail`),
  `:1061-1073` (`save_bbs`), `:1926-1966` (`spawn_instance`); `port/net/spawn.cpp:193-200` (stopping
  an instance waits for it); `port/ps2/log.cpp:9-18` (a flush per log line); `port/net/net.cpp:982`
  and `:992` (name lookup on the caller's thread when a session starts).
- **What:** every `imoq_*` call from the game thread takes the same lock, so file writes or a
  process start on the pump thread stall a game frame. Normally milliseconds; the instance start is
  the large case. Relaying is not affected (the network thread has its own lock).
- **Fix:** do the file work outside the lock or on a worker thread.

### N10. Only eight other players are ever visible

**Fixed** on server in `f1cd50d` (the lists on online in `3c6b6ef`): every list of other players holds `IMOQ_MAX_REMOTES` (15), the avatars 15 players plus 8 script NPCs. Tested: a hub with an instance and 15 guests in one town, each showing the other 14; a 16th refused (the session is full).

Branch: online and server. Evidence: read. A limit, not a cost.

- **Where:** `port/net/online.cpp:4268-4269` (`RemotePlayer r[8]`), `port/game/net_presence.cpp:60-61`
  (8 player slots), `port/game/server_world.cpp:75` (8 proxies).
- **What:** a session accepts 15 guests, but the ninth player and later are neither shown nor
  served, while their traffic is still relayed to everyone.

### N11. Smaller items

Branch: online and server. Evidence: read.

- **Full inventory resends:** up to about 1 KB to every dedicated server on each change
  (`port/net/online.cpp:2603-2621`, `port/game/net_presence.cpp:711-759`).
- **Reliable broadcasts to everyone:** instance story notes and `kServe` go to all peers, not just
  the place (`port/net/online.cpp:3564-3631`).
- **Periodic state sent reliably:** HP, conditions and boss state are resent on loss though the
  next one replaces them.
- **Allocation per message:** the packet writer grows byte by byte and each relayed message is
  copied per link (`port/net/net.cpp:83-95`, `:458-481`). Fixing N1 removes most of it.
- **Stale documentation** (fixed on server in `3f80413`): `docs/server.md:154` names `IMOQ_PROFILE_STACKS=1`, which the code no
  longer has.

## Texture packs

### T1. Colour replacements are never evicted and are decoded twice

**Fixed** in `f0523db`: dropping a colour image drops its made entry; the renderer's map holds replacements weakly and its decode caches give them a 512 MB budget.

Branch: main. Evidence: traced. Not run with a pack.

- **Where:** `port/ps2/tex_replace.cpp:553` (a colour replacement is remembered as 0 bytes),
  `:444-456` (`remember_locked` evicts by bytes), `:417-428` (`trim_images_locked`), `:526-531` (the
  lookup asks for the image again before it looks in the made cache).
- **What:**
  - A colour (RGB or RGBA) replacement enters the "made" cache holding the decoded image, counted
    as 0 bytes. With a pack of colour PNGs the cache's total stays at 0, so it never evicts.
  - When decoded images pass their 512 MB budget, the trim drops only the entry's own reference and
    marks it unloaded. The pixels stay alive through the made cache.
  - The next lookup of that texture queues a fresh decode, shows the game's own texture meanwhile,
    then returns the old pixels while the new decode sits in the entry as a second copy.
- **Also:** `port/render/scene_capture.cpp:510-522` and `:355-356` hold decoded HD textures in two
  caches limited by entry count (2,048), not bytes. For indexed replacements every distinct palette
  is a new entry.
- **Effect:** memory grows with every replacement ever drawn, without limit short of the pack's
  size. Past 512 MB (about 128 textures at 1024x1024) there is repeated decoding and pop-in.
- **Fix:** count a colour replacement's bytes once and evict by bytes in one cache. Skip the decode
  when the pixels are still held. Give the two renderer caches a byte budget.

### T2. One finished PNG makes every waiting texture decode again

**Fixed** in `f0523db`: only the waiting textures whose replacement is ready are looked up again.

Branch: main. Evidence: traced; the cost is an estimate.

- **Where:** `port/render/scene_capture.cpp:1313-1320` (the clear), `:627-630`, `:700-709`.
- **What:** whenever any worker finishes a decode, the whole cache of textures still waiting is
  cleared. Each of them is then looked up again, its original decoded and hashed again, and put
  back, in that frame.
- **Effect (estimate):** for K replaced textures on screen, about K²/2 extra decodes of the game's
  textures during the burst after entering an area. For 100 to 300 textures at 256x256 that is 0.3
  to 3 seconds of the recording thread's time, several milliseconds a frame.
- **Fix:** drop only the waiting entries whose own replacement became ready.

### T3. PNG bytes are read through the virtual disc under its lock

**Fixed** in `711f715`: a mod's own file is found under the lock and read after it, with no virtual file and no caching; reads past the disc find their file by binary search.

Branch: main. Evidence: read.

- **Where:** `port/ps2/tex_replace.cpp:299`, into `port/ps2/cdvd.cpp:642-651`, `:246-250`, `:312-330`.
- **What:**
  - The two to four decode workers read their files inside the disc's one lock, so they wait for
    each other, for game loads and for the audio feeder.
  - Each PNG adds a permanent entry to the virtual file list, which every read scans from the
    start.
  - From a zip pack, each PNG's inflated bytes are also kept in the 256 MB entry cache though they
    are never read again, pushing out entries that are.
- **Fix:** find the PNG's source under the lock, then read it outside the lock straight into the
  worker's buffer, with no virtual file and no caching. Search the list by binary search (it is
  sorted).

### T4. Indexed replacements are expanded on the frame path

**Left for now:** expanding on a worker would show the original texture for a frame at every step of a palette animation; a GPU palette lookup is the real fix.

Branch: main. Evidence: read.

- **Where:** `port/ps2/tex_replace.cpp:555-559`, and regions at `:621-643`.
- **What:** each new texture-and-palette pair allocates a full RGBA buffer and fills it on the
  calling thread while holding the pack's lock. A palette animation makes a new buffer per step.
- **Effect (estimate):** 1-2 ms per megapixel plus the upload: 4-8 ms for a 2048x2048 result.
- **Fix:** expand on a worker, or upload the indices and look the palette up on the GPU.

## UI mods and the overlay

Obsidian costs 0.29 ms per rendered frame on the Windows machine. At 60 fps that is 2% of a frame;
it matters at high refresh rates, with several mods, and on slow CPUs. Timed on Linux, the mod's
frame splits into 23% for U1, 26% for U2 and the rest for the mod's own Lua and drawing.

### U1. The whole `game` table is rebuilt for every mod, every frame

**Fixed** in `c67acbc`: the lists are built when a mod first reads them in a frame.

Branch: main. Evidence: measured (23% of Obsidian's frame).

- **Where:** `port/host/ui_mods.cpp:1087-1088` calls `set_game_table` for each mod without
  condition. Its body is `port/host/ui_mods_game.cpp:681-1096`, with
  `port/host/ui_mods_menu.cpp:1343-1439`.
- **What:** every frame, for every mod, new Lua tables are made for the party, enemies, NPCs,
  items, key items, options, members, map icons, actions, the party menu, and whatever is open
  (storage, shop, gate, save cards, trade). A mod that reads only `game.player` pays for all of it.
  By count, a typical field scene is about 350 tables and 1,300 field writes, and it leaves 40 to
  80 KB of garbage per mod per frame.
- **Fix:** make `game` lazy: build each top-level section when it is first read in a frame. Reuse
  last frame's section when its bytes in the snapshot have not changed. Cache what never changes
  (option descriptions, item and skill information) by id.

### U2. Style names are looked up by building strings

**Fixed** in `c67acbc`: a table from squashed name to index, built once.

Branch: main. Evidence: measured (26% of Obsidian's frame, 166 calls a frame).

- **Where:** `port/host/ui_mods_imgui.cpp:256-277` (`squash`, `style_color_arg`), `:1046-1062`
  (`l_push_style_var`).
- **What:** each `ui.push_style_color` or `ui.push_style_var` call lower-cases its argument into a
  new string, then does the same to each of ImGui's names in turn until one matches.
- **Fix:** build a table from name to index once, or remember the answer per Lua string. This is
  the cheapest large win in the mod layer.

### U3. Party heads are rendered whenever any face is drawn

**Fixed** in `2b2295c`: a portrait not yet ready asks for the heads, then only drawing `@head` does; the heads age only while drawn, so they stay ready when no mod wants them. Measured: with Obsidian's model portraits off the heads draw for the first second only. Then in `b0c1574`: one slot a frame in turn (each 10 times a second or more; the renderer loads the picture and clears only the slots drawn), and only the parts that show the head (under the head bone, or skinned to a bone there). Tested on Windows with a party of two, with and without 4x MSAA: both portraits whole and steady.

Branch: main. Evidence: traced (the trigger); the cost is not established.

- **Where:** `port/host/ui_mods_imgui.cpp:1447-1449` (drawing any image from `menu/XWIN_F00.CCS`
  asks for the heads), `port/game/heads.cpp:235-252` (up to three whole-body draws per game frame),
  `port/render/scene_capture.cpp:965-968` (the request lasts a second), and a separate render pass
  at `port/vk/vk_renderer.cpp:1604-1653`.
- **What:** the 3D heads are rendered every frame for any HUD that shows the 2D faces, including
  one that never shows the heads. Turning Obsidian's model portraits off does not stop it.
- **Fix:** ask for the heads only when `@head` is drawn. Refresh one slot per frame or at 10-15 Hz.
  Draw only the head.

### U4. The game refills its whole snapshot on every buffer swap

**Fixed** in `5af1b4a`: the gate's lists are kept while their inputs (the known words, the server's warp history and event keywords, the town flags) are unchanged. Measured (Linux): the snapshot costs 25 us a frame without the gate and 83 us with it, 57 of them `fill_gate`; cached, the gate costs 2 us. The snapshot is only filled while a UI mod is loaded. Left: the rest of the refill (0.6% of a core at the 240 fps cap).

Branch: main. Evidence: read; the cost is an estimate.

- **Where:** `port/game/ui_state.cpp:1258-1671`, `fill_gate` at `:219-273`, linear word lookups in
  `game/src/source/world_man.cpp:327-340`.
- **What:** everything is worked out again per rendered frame although the game's logic changes at
  30 Hz and most sections rarely change. With the Chaos Gate open, `fill_gate` runs 480 ids through
  linear lookups.
- **Effect (estimate):** 0.15-0.4 ms per rendered frame on the game thread with the gate open. No
  matter at 60 fps; it shows at several hundred.
- **Fix:** fill slow sections at the 30 Hz tick or on change; cache the gate's lists per opening.

### U5. Mod settings are saved on frame counters, and during every drag

**Fixed** in `c67acbc` and `2f88a92`: the checks go by the clock (a sixth of a second, two seconds); a settings file is written once its settings are unchanged for one check (at once on unload), so a drag writes nothing until it ends; an oversized `savedata` is looked at again after about five seconds.

Branch: main. Evidence: traced (the counters); file timings are general knowledge.

- **Where:** `port/host/ui_mods.cpp:1164-1177`, `port/host/ui_mods_settings.cpp:165-190`, `:242-272`,
  `:345-384`, `:522-540`.
- **What:** every 10 rendered frames each mod's `savedata` is turned into text and compared; every
  120 frames each mod's `settings` likewise, and written if different. The comments say "a sixth of
  a second" and "about two seconds", true only at 60 fps. While a mod's window is dragged the text
  differs every time, so the file is rewritten each period, for every mod, on the render thread.
  A `savedata` over the size limit is turned into text every period for ever.
- **Fix:** go by the clock. Write a second or two after the last change, and on mouse release and
  shutdown. Have the layout code set a dirty flag.

### U6. First-use texture uploads block the render thread one at a time

**Fixed** in `d64ce48` and `316285a`: a CCS file's textures are decoded once and kept (the last four files, for every mod), and a frame's new uploads go in one submit before the overlay draws.

Branch: main. Evidence: read.

- **Where:** `port/host/debug_overlay.cpp:1643-1718` (one submit and wait per texture),
  `port/vk/vk_context.cpp:276-287`, `port/host/ui_mods_imgui.cpp:1435-1501` (on a miss the whole CCS
  file is read, unzipped and every texture in it parsed to pick one).
- **What:** the first frame a window with many icons opens, each image is uploaded with its own
  wait. The 19 portraits from `menu/XWIN_F00.CCS` read and parse that file 19 times. A mod reload
  repeats all of it.
- **Fix:** keep the decoded CCS per file, and upload a frame's images in one submit or a few per
  frame.
- **Related limit:** ImGui's descriptor pool holds 128 sets (`port/host/debug_overlay.cpp:1611`).
  What happens when mods use more images than that was not checked.

### U7. Smaller items

**Fixed** in `619913b`: b (Graphics settings saved when the control is let go), the Performance window's memory reading in c (twice a second), and e (a handler failing the same way is logged once); d on online in `29563b0` (`online::started()` and `chat_seq()`; the chat panel also missed new lines once the log was full). In `8b0fa1b` the rest of c: `ui.world_to_screen` takes the picture's rectangle once a frame and `ui.draw_list()` hands out one table per layer. Left in c: a window's option lookups and id string, and `emit`'s name compares (well under a microsecond each; the names fit the strings' own buffer). a in `cea078e`: the game publishes each snapshot as a new shared one and the host holds it for the frame (no copies on the render thread; the game thread's own copy into the shared slot is gone too).

Branch: main (U7d online). Evidence: read.

- **a. Snapshot copies:** the snapshot (about 46 KB) is copied four to seven times a frame
  (`port/ps2/ui_state.cpp:40-55`, `port/host/ui_mods.cpp:1049` and `:1129`,
  `port/host/ui_mods_input.cpp:309-315`, `port/host/ui_mods_menu.cpp:1300-1310`). Keep one host copy
  and hand out pointers.
- **b. Overlay settings:** a Graphics control being dragged rewrites the settings file every frame
  (`port/host/debug_overlay.cpp:539`, `:718-721`). Save when the control is released.
- **c. Per-call glue:** `ui.world_to_screen` asks SDL for the window size on every call
  (`port/host/ui_mods_game.cpp:600-642`); each window does ten option lookups and builds a string
  id (`port/host/ui_mods_imgui.cpp:374-411`); each `ui.draw_list()` call makes a new table
  (`:1747-1762`); `emit` compares handler names as strings (`port/host/ui_mods.cpp:736-755`); the
  Performance window opens `/proc/self/statm` every frame (`port/host/debug_overlay.cpp:1321`).
- **d. Online accessors:** `online::status()` builds strings and lists under the online lock
  several times a frame (`port/net/online.cpp:2358-2379`), and `online::chat_log()` copies up to 50
  lines a frame only to count them (`:4053-4058`). Use a flag and a sequence number.
- **e. Errors in event handlers:** a broken `on("damage")` or `on("chat")` handler logs and raises
  the notice on every event (`port/host/ui_mods.cpp:157-181`); only `frame` handlers are stopped
  after their first error.

## Start-up and the first-start build

The first-start build could not be timed during the audit: the four disc images were not on the audit machine. S1 and S2 were later measured with them.

### S1. The first-start build round-trips every member for a log line

**Fixed** on main in `4caf286`: members are only listed and written straight from the disc. `IMOQ_BASE_ROUNDTRIP=1` brings back the tree and the check (still 0 repacked differently). With S2, four discs on 16 cores: 98 s became 32 s (the Windows build: 35 s).

Branch: main. Evidence: traced; the share of the build's time is inferred.

- **Where:** `port/main.cpp:1294-1311`, `port/assets/archive.cpp:118-192` (every DATA.BIN member
  unpacked to a temporary tree), `:395-432` (each member read and unzipped again, its folder packed,
  the result compared, then the disc's bytes kept), `:433-450` (the same for SNDDATA.BIN),
  `port/assets/ccs.cpp:2490-2499`, `port/assets/json.cpp:120-134`.
- **What:** every CCS file is decoded to JSON and PNG on disk; models and animations are written
  as text, parsed and encoded again, with up to nine print-and-parse attempts per number. Then all
  of it is packed back, compared and thrown away. Only a count in `imoq-base.json` and a log line
  use the result. It also creates and deletes tens of thousands of small files, which antivirus
  scans.
- **Fix:** take the member list from the disc's own index and write members and stored files
  straight from the disc images. Keep the round trip as a test or behind a switch.

### S2. The build holds more in memory and on one thread than it needs

**Fixed** on main in `4caf286`: stored entries are written in 4 MB blocks with a slice-by-8 CRC, and members are read at write time. The Japanese banks use level 6 and at most 6 threads. Peak memory went from 5.7 GB to 3.5 GB; what is left is the bank build's per-thread copies. The banks still go through the temporary folder (about 750 MB), now streamed back. The archive's entries match the old build's, and the banks' sub-streams decode the same.

Branch: main. Evidence: read; speeds are from memory, not measured.

- **Members in memory:** every member's bytes are kept until the write phase, about the whole of
  DATA.BIN (`port/assets/archive.cpp:427-429`).
- **Whole stored files in memory:** each stored file (movies and stream banks, up to gigabytes) is
  read whole into a zeroed buffer before it is written (`:513-530`, `:282-290`).
- **Checksum:** miniz's byte-at-a-time CRC runs on the one writer thread over about 6.5 GB
  (`third_party/miniz/miniz.c:95`).
- **Japanese banks:** every sub-stream is deflated at level 9 (`port/assets/jp_banks.cpp:262-265`),
  written to the temporary tree and read back.
- **Fix:** write stored entries in chunks with a fast CRC, write members at write time, use level
  6, and hand the built banks over in memory.

### S3. Every start hashes every shared mod file

**Fixed** on online in `1702126`: the hashes are kept in the mods' cache by path, size and time; a start hashes only files that changed.

Branch: online. Evidence: traced; the time is an estimate.

- **Where:** `port/assets/content.cpp:136-161`.
- **What:** for the online fingerprint, each file that other players must share is read whole and
  hashed with SHA-1, on every start, offline too. That covers cutscene members, field and town
  members, whole stream banks and modules.
- **Effect (estimate):** reading through `istreambuf_iterator` measured 337 MB/s against 2.1 GB/s
  for a sized read. With the hash, roughly 3-5 seconds per start for 500 MB of shared files.
- **Fix:** keep path, size, time and hash per file in the mod cache and hash only what changed, or
  hash when a session is hosted or joined.

### S4. Mod folders are walked two or three times with `fs::relative`

**Fixed** in main `8a33e40` and online `f237ddd`: `lexically_relative`. The walks are not yet shared.

Branch: main. Evidence: read; the Linux cost was measured in a micro-benchmark.

- **Where:** `port/ps2/cdvd.cpp:950-959`, `port/assets/content.cpp:142-150`,
  `port/assets/cache.cpp:56-60`, `port/assets/snapshot.cpp:112`, `port/assets/mods.cpp:746-753`.
- **What:** `fs::relative` resolves both paths on disk for every file, though the iterator's path
  already begins with the root.
- **Effect:** 29 µs a file against 0.8 µs for `lexically_relative` (5,000 files, Linux). That is
  0.3 s per 10,000 files per walk on Linux; Windows is expected to be several times worse.
- **Fix:** `lexically_relative`, and one walk shared by the disc and the content list.

### S5. Mod payloads are read whole into memory at every start

**Fixed** in `3901103` and `603d452`: an edited voice line is read from its WAV in place (only the headers at start), a DATA.BIN member given as a `.bin` from that file, and a cached cutscene member, sound bank or packed DATA.BIN member from its cache file; members packed for the first time stay in memory for that session. Tested: the files read back the same, byte for byte, with the cache cold and warm, and Mac Anu loads from a cached copy. One exposure the in-memory copies didn't have: a second launch at the same time with other mods enabled could sweep a cache file this one reads (the read then fails and is logged).

Branch: main. Evidence: read.

- **Where:** `port/assets/cache.cpp:84-94` and `:133-142`, `port/ps2/cdvd.cpp:141-173`,
  `port/assets/voice.cpp:498-499` and `:523`, `port/assets/stream.cpp:370-396`,
  `port/assets/sound.cpp:1512-1535`.
- **What:** every cached packed member, every edited voice line and every cached cutscene or sound
  bank is read at start-up and held for the session whether or not the game loads it.
  `ccs_pack_cached` also returns a full copy (`cache.cpp:137`).
- **Effect:** start time and memory both grow with the total size of the mods. A 1 GB voice redub
  would be about 3 seconds of reading and 1 GB resident.
- **Fix:** point the virtual file at the cache file and read ranges on demand.

### S6. Opening a zip reads every entry's local header, and archives are opened twice

**Fixed** in `8a363bb`: an entry's local header is read at its first read, so an open reads only the central directory and opening twice costs little. The archives are still opened twice.

Branch: main. Evidence: read; the cold-disk cost is inferred.

- **Where:** `port/ps2/zip.cpp:92-116`, `port/assets/archive.cpp:311-333` then `port/main.cpp:1325`,
  `port/assets/mods.cpp:362-373`.
- **What:** opening costs one seek and read per entry across the file. `base.zip` (1,188 entries
  over 6.5 GB) is opened once to read its format note and again to mount it. Each zip mod likewise.
- **Effect:** nothing with a warm cache (launch to first frame is 0.9 s). On a cold hard disk,
  seconds.
- **Fix:** work out an entry's data offset at its first read, and reuse one reader.

## Reading mod files during play

### M1. Deflated zip entries are inflated whole under the disc lock

**Fixed** in `b211739` and `45fc849`: an entry of 8 MB or more is inflated once into a temporary file and read from it afterwards, so it is never inflated again and stays out of the memory budget; that first inflate runs with the disc lock released.

Branch: main. Evidence: traced; the stall is an estimate.

- **Where:** `port/ps2/cdvd.cpp:265-287`, `port/ps2/zip.cpp:139-153`, the budget at `cdvd.cpp:95`.
- **What:** any read of a deflated entry inflates the whole entry into memory while holding the
  disc's lock and the zip's. Entries over 2 GB fail.
- **Effect (estimate):** 3-5 ms per megabyte. A 100 MB voice bank in an ordinary zip is a 0.3-0.5 s
  stall of every read, the audio feeder's included. Two entries over 128 MB read in turn inflate
  again each time.
- **Fix:** at mount, unpack deflated entries over a few megabytes into the mod cache once and read
  them in place, or inflate outside the lock.

### M2. Files a mod extends are read one sector per call

**Fixed** in `bf9a00d`: the disc's part is one read and the appended part one copy.

Branch: main. Evidence: traced; the time is an estimate.

- **Where:** `port/ps2/cdvd.cpp:289-307`. Such files are made at `port/assets/stream.cpp:402`,
  `port/assets/sound.cpp:1542` and `port/assets/voice.cpp:529`.
- **What:** once a mod edits one cutscene member, sound bank or voice line, every read of the file
  that holds it, untouched parts included, goes one 2 KB sector at a time, each with its own seek.
- **Effect (estimate):** a 20 MB cutscene member is about 10,000 seeks and reads under the lock
  instead of one: 30-50 ms on Linux, 100 ms or more on Windows.
- **Fix:** read the disc's part in one call and copy only the appended part.

### M3. Smaller items

**Partly fixed** in `72de0c8`: `PC_ReadEntry` reads whole sectors straight into the destination. Left: the save-card walk (a tiny folder, and caching it would have to follow every writer: the game, autosave, online saves); the shared looks offer is online's.

Evidence: read.

- **`PC_ReadEntry`** (`port/ps2/cdvd.cpp:1200-1212`, main): three extra passes over the bytes of
  every uncompressed load. Read whole sectors straight into the destination.
- **Shared looks offer** (`port/assets/looks.cpp:495-500`, online): with no voice mod it still reads
  each whole voice bank twice to compare them. Compare the sources first.
- **Save-card screen** (`port/ps2/libmc.cpp:144-155`, main): walks the memory card folder twice a
  frame while it is open. A tiny folder, so a small cost.

## Renderer and frame pacing

All on main. None of these shows on the test GPU; they are listed for weaker ones, which were not
tested.

- **R1. No cap with vsync off (measured).** **Fixed** in `49e2e98`: a hard cap of 240 frames a second (the user's choice), whatever the settings; 237 fps measured on Windows with v-sync off and no limit. With vsync off and no frame cap the game runs up to
  4,000 fps (`port/main.cpp:2048`): two cores and half the GPU for frames no display shows, and by
  N1 a flood of traffic online. A default cap applied when vsync is off would settle both.
- **R2. A scene copy per tick (traced).** **Fixed** in `1fb724a`: copied only while an effect sampled the last tick's picture in the last 120 frames (none in area 14; every tick in the corrupted 17:2:2). The whole scene is copied at full resolution once per
  game tick whether or not anything samples the previous frame (`port/vk/vk_renderer.cpp:1570`),
  with another copy for each draw that samples the frame. Measured 0.5 to 1 copy a frame in the
  dungeon.
- **R3. Pipelines are created on first use, mid-frame (measured).** **Fixed** in `2ce9f04` and `6d6f6ed`: the cache file is written five seconds after the last new pipeline, so a crash or forced close keeps it; the mesh and UI pipelines earlier runs used (their keys in `vk_pipeline_keys.txt`) are made with the scene targets, not on first use (9 in town, 25-33 ms on llvmpipe at load). A pipeline no run has used yet is still made on first use. Each takes 0.07 to 3.5 ms on
  the test GPU (`port/vk/vk_renderer.cpp:673` and `:707`). The pipeline cache is written only on a
  clean exit (`port/vk/vk_context.cpp:89`), and pipelines are made again when the render targets
  change.
- **R4. The software path uses 12 threads (measured).** The headless build run without `--server`
  draws with the CPU rasterizer on 12 threads at about 30% of a core each
  (`port/ps2/gs.cpp:1606`). It only matters for tools and tests that run that way.

## Looked at and found fine

- **Steady-state rendering:** recording about 420 draws takes 0.2 ms. No new textures or meshes are
  uploaded once a scene is loaded. Frame pacing at 60 fps is clean.
- **Build flags:** `-O2`/`-O3` with `x86-64-v2` and no link-time optimisation. With this much
  headroom no change is suggested (not measured).
- **UI mods:** no forced Lua garbage collection; no polling of mod files; a failing `frame` handler
  is stopped after its first error; the snapshot lock is held only for a copy, never while Lua
  runs; ImGui's font atlas is rebuilt only on a scale change; the overlay returns before starting a
  frame when nothing is shown.
- **Input and settings:** gamepads are opened on device events only; settings are cached per thread;
  files are written only on a change.
- **Start-up without mods,** the updater (its version check runs on a background thread), saves and
  autosaves (34 KB files), the audio feeder's reads, the movie reader, and the per-load disc
  lookups.
- **Texture pack lookups:** disk reads and PNG decoding are on workers, misses are lock-free, and
  the index is built once.
- **Network:** the reliable window and acknowledgements are bounded; the network thread holds its
  lock only across non-blocking socket calls; the lobby server is fine at realistic sizes; Lua runs
  only on events and due timers; story-state transfers are one-off and about 18 KB.

## Not measured, and open questions

- **The first-start build** and **any run with a texture pack**.
- **Integrated GPUs,** and **Linux with a real GPU**.
- **Network rates above 38 fps,** and anything under packet loss.
- **Instances:** start-up time, memory under load, and the control thread's rate inside a field.
- **Windows memory:** private memory swings between 465 and 527 MB about every 25 seconds while
  idle in town. Linux stays flat, and no large allocations were found. The cause is unknown.

## Measuring again

No measurement code was left in the tree; the counters used for the audit were temporary.

- **Unpaced throughput:** `--sim-fps 60 --frames N` with `vsync = 0` in `imoq_settings.ini` beside
  the executable. The last log line gives frames, seconds, frames over 20 ms and the worst frame.
- **A fixed 60 fps:** `fps_cap = 60` in the same file.
- **Scenes:** `--quick-start 1` for the town, with `--warp-to 17:2:2` for a dungeon. On online and
  server builds a run without `--join` stops at the sign-in page: press cross with
  `IMOQ_INPUT="1500:cross,1620:cross,1740:cross,1860:cross"`.
- **Settings:** `resolution_mode = 1` with `resolution_percent`, `msaa_samples`, `dof_mode`,
  `shadow_mode`, `texture_filter` in the settings file.
- **A UI mod:** `IMOQ_UI_MOD=<folder>` alongside `--no-mods`.
- **Windows process figures:** sample `Get-Process` (CPU time, private bytes) and the
  `\GPU Engine(pid_N_*engtype_3D)\Utilization Percentage` and
  `\GPU Process Memory(pid_N_*)\Dedicated Usage` counters once a second.
- **Linux per-thread CPU and wakeups:** `/proc/PID/task/*/stat` and `status` at two moments.
- **Traffic:** the `lo` line of `/proc/net/dev` at two moments, with a server and guests on one
  machine.
- **Profiles:** `IMOQ_PROFILE_WALL` (see `docs/building.md`). `IMOQ_PROFILE` gives wrong answers
  under software Vulkan, whose worker threads block the sampling signal.
- **A debugger on WSL** can only debug a process it starts itself.
