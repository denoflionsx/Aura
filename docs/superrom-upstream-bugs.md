# Super-ROM issues

[Issue #4159](https://github.com/denoflionsx/IMOQ_Decomp/issues/4159) covers items 1–11 and [#4160](https://github.com/denoflionsx/IMOQ_Decomp/issues/4160) covers 12–13. Upstream fixed these by `3b0b02aa` and kept the `ccSaveDataEx` layout. [#4162](https://github.com/denoflionsx/IMOQ_Decomp/issues/4162) covers 14-16, all still there at `7f30b0d2`; for item 15, upstream has put back each volume's trades and shops, but not Vol. 1's statue items or the fountain's ranks.

Found while moving the port onto the Super-ROM tree (origin/IMOQ 3aa8f0d6). Each entry: where,
what is wrong, how the port handles it. Only problems in IMOQ's own code are listed here, not
merge mistakes of ours.

## Correctness

1. **Field food placement** (`src/source/world.cpp`, `WORLD::SetFood`'s `placeFood` lambda).
   (Corrected by upstream in #4159: the reroll described here was wrong. Retail's `k` is
   `unsigned int`, so the unsigned remainder is retail's arithmetic. The real difference: retail
   placed food only on objects with one to three points (`result.num < 4`); the data-driven
   version placed it on any, drawing random numbers retail never drew. Fixed upstream in
   4bd5c302, and pulled into the port the same day.)

## Portability (fine on the PS2, wrong on a 64-bit or stricter host)

2. **Pointers stored through `int`** (`src/source/dungeon.cpp`, 36 places in the dungeon BG
   setup): `new ccClump((ccClumpChunk*)(i = (int)ccs->GetChunkAdrsF("CMP_o_bac_l0_", 0), i))`.
   This truncates the pointer on any 64-bit host and also overwrites the loop counter `i` as a
   side effect. The port uses `(ccClumpChunk*)ccs->GetChunkAdrsF(...)`.

3. **`strcat` into a `const char*`** (`src/system/font.cpp`, `ccKanjiStrcat(const char* s0, const
   char* s1, int m)`): the function appends to `s0` (`strcat(s0, str)`), which only compiles
   against headers that don't declare `strcat`'s destination as `char*`. The parameter should
   be `char* s0` (callers pass writable buffers). The port casts the const away.

4. **`ccSaveDataEx`'s layout assumes 4-byte pointers**: the save file is the raw struct, and
   `spcParam` (with pointer members) follows `spcPresent` at 0x4B4. On a host with 8-byte
   pointers the struct no longer matches the file. Not a bug for the PS2 build; noted because
   the port packs and unpacks it field by field (sdmng.cpp, PC_SaveDataExPack).

5. **`ccEvent::DispInfo` writes through a null `dtMenu`** (evmng.cpp): on the desktop it waits for
   its info message to close and then calls `SetExternFlag(dtMenu, 1)`. If the scene changed while
   the message was up (logging into The World deletes the desktop menu), `dtMenu` is null by
   then; the earlier wait loop checks for that, this call doesn't. The PS2 writes to address 0x10
   and carries on; a host crashes. `ccEvent::Execute`'s desktop message commands do the same
   (three more `SetExternFlag(dtMenu, 1)` after a message closes). Found by the story runner
   (Vol. 1 G14 and G16, logging in while a message was up). Fix: `SetExternFlag` ignores a null
   menu.

6. **`bgmBreed` reads through a null player** (sndlib.cpp): the sound thread calls it every frame
   in the breeder's town, and it copies `plw.pw->pos` (and the town's `DMY_merchant6` dummy)
   without checking either. Logging out frees the player while the sound thread still runs it;
   the PS2 reads low memory, a host crashes. Found by the story runner (Vol. 1 G20, logging out
   in Mac Anu). Fix: return when there is no player, town or dummy.

7. **The test hook's `OpenGimmick` presses the action button on the wrong target**
   (testworld.cpp): it calls `eventMng->CheckOperate(9, 0)` before making the gimmick the target,
   so the action goes to whatever is targeted then. With a party member right beside Kite (Piros
   in Vol. 1 G22) his talk event takes it every time, and the runner loops talking to him. Fix:
   target the gimmick (held) first, and restore the old target when the action is refused, as
   `TalkTo` does.

8. **Event scripts read party member 3 of a party of three** (evmng.cpp, `ccPartyManager.GetMemberChar(-code)`
   with code -3; Vol. 2 G114's dungeon scene turns member 3 toward an NPC). `memberChar[3]` is
   past the array: on the PS2 it is `memberID[0]` (Kite's 0), read as a null pointer, so the
   command does nothing; with 8-byte pointers it reads two IDs as one pointer and crashes. Fix:
   `GetMemberChar`/`GetMemberID` answer none for an index outside 0-2.

9. **`FIELD::GetHeight` wraps a point off the map only once** (field.cpp; Vol. 1 sidequest S61,
   Raging Passionate Melody's snow: `SNOW::Move` → `calcPos2` → `WORLD::GetHeight`). A snowflake
   drifting more than a field's width past the edge leaves a negative quad index after the one
   wrap, and `map[x][y]` reads outside the height map: garbage on the PS2, a crash on a host.
   Fix: wrap the index the whole way (or clamp) before reading.

10. **The fly-font glyph strings have no terminator** (gamectrl.cpp `ffstrMISS`, `ffstrEXP`,
    `ffstrLEVELDOWN`, declared one char short: "no terminator"). They are passed to
    `ccDamUprStr::AddStr`, which copies up to a zero, and `ffstrEXP` to `strcat`. The PS2 build's
    layout happened to put a zero after each; another layout shows garbage glyphs after MISS (seen
    on the PC). Fix: size each one more so it ends in a zero.

11. **Event fades read `ccMenu` while the MENU thread is being remade** (evmng.cpp opcodes 0x91 and
    0x92, `ccMenu->menuFade`). The menu controller belongs to the MENU thread, deleted and created
    again around a scene change; a fade that runs in between (seen just after Vol. 3's G202, at a
    gate hack's transfer) reads a null `ccMenu`: the PS2 reads low memory and goes on, a host
    crashes. Fix: wait for the controller (or skip the fade) when `ccMenu` is null.

12. **The board's scroll bar divides by zero for a list exactly one page long** (bbs.cpp
    `ccScrollBar::SetPos`: `/ (m_lmax - m_lmin - m_nPage)`). The pages are 18 threads, 7 post
    rows and 10 text lines, so a thread of 6 replies or a post of 10 lines hits it. The PS2's
    divide doesn't trap; a PC crashes (SIGFPE), and a browser stops ("divide by zero", seen on the
    web build's board). Fix: no position (0) when the range is at most one page.

13. **The AI's message system reads five entries of a list that can be shorter** (personal.cpp
    `FindMessageSender`; personal.h `EntryAI`, `EntryIndex`, the entry's character, `Withdrawal`).
    `ccAISystem::entry` became an `imoq::Vector` that grows with the party, but these loops still
    go to 5. When the one looked for is gone (a member left with a message queued), they read past
    the end and can crash in `SendMessage` (Aura issue #21). An entry
    after the fifth is never found. Fix: loop to `std::ssize(entry)`.

14. **Level 1 falling spells take a remainder by zero every frame** (skill.cpp
    `ccSkill::FallSystem`: `(count - TC1) % fsDelay[level - 1]`, and `fsDelay[0]` is 0). Skills
    0xC1, 0xE1, 0x101 and 0x111 (Raining Rocks and its kin) reach it. The PS2's divide doesn't
    trap (the remainder is the dividend, so level 1 drops its one rock at `TC1`); a browser stops
    ("remainder by zero", seen on the web build). Fix: `PS2_MOD` (portability.h), the R5900's
    result.

15. **Every volume trades, shops and finds items from Vol. 4's tables** (tradelst.cpp, shoplist.cpp,
    itemlist.cpp, fetbl.cpp). The Super-ROM kept only Quarantine's copies, so a Vol. 1 game's
    NPCs offer level 50-70 equipment from the first town (the average level of an NPC's equipment
    offer is 9.5 in Vol. 1's tables, 64.4 in Vol. 4's), its party members trade Vol. 4 items, and
    some of its shops and treasure lists are Vol. 4's. Every NPC and party member trade list
    differs; shops differ in 5, 3 and 1 lists (Vol. 1, 2, 3), Gott Statue lists in 13 (Vol. 1),
    the fountain's ranks in 2 (Vol. 1). Fix (Aura): `tools/gen_volume_tables.py` puts back each
    volume's tables from the matched decompilations, the game reads the current volume's, and a
    save made with Vol. 4's offers gets its volume's on load (`ccSaveData::RepairTradeItemVolume`).

16. **Party members in dungeons read a scrambled map, find no way round a wall and stand still**
    (ccnavi.cpp `SetPathFindingMap`: `t[y + x * 256]`). `DUNGEON::smallmap` became an `imoq::Grid`
    of 200 x 200 cells (80 layout cells of 750 units, 300 a map cell); the original's was 256 x 256,
    and the route finder still steps 256 a column, past the grid's end for the higher ones. Its copy
    of the room is also empty in the first room of a dungeon (taken before the room is scanned), and
    a route longer than 48 cells writes past `ccNavi::route`. Fix: read the grid by column and row
    (`WORLD_MAN::Get2DMapCell`), copy the room again for each route, and a longer `route`.
