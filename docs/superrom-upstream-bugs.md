# Issues found in IMOQ_Decomp's IMOQ branch (for an upstream ticket)

Reported upstream as [denoflionsx/IMOQ_Decomp#4159](https://github.com/denoflionsx/IMOQ_Decomp/issues/4159) (items 1-11, checked against origin/IMOQ d3f85278 on 2026-12-02). Add new items below and file them separately.

Found while moving the port onto the Super-ROM tree (origin/IMOQ 3aa8f0d6). Each entry: where,
what is wrong, how the port handles it. Only problems in IMOQ's own code are listed here, not
merge mistakes of ours.

## Correctness

1. **Field food placement no longer keeps retail's random sequence** (`src/source/world.cpp`,
   `WORLD::SetFood`'s `placeFood` lambda). The pick is `k = static_cast<unsigned int>(ccRand()) %
   count`. Retail computed `k = ccRand() % count` and rerolled when `k` was negative (the PS2's
   stack under `foodIndex` held nonzero words, so the "used" test failed and the loop went
   round). With the unsigned cast a negative `ccRand()` yields a different `k` instead of a
   reroll, so food lands on different points than retail and the RNG stream after it differs,
   although the comment below says the traversal order is kept "so existing fields keep their
   random sequence". The port takes IMOQ's version for now. Suggested: `int k; do { k = ccRand()
   % (int)count; } while (k < 0 || used[k]);`.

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
