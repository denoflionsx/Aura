# Moving the port onto the 4-in-1 Super-ROM (IMOQ_Decomp `IMOQ` branch)

Analysis of 2026-11-30. Nothing is started yet; the first step is the spike below.

## What the branch is

`origin/IMOQ` (3aa8f0d6) is 763 commits past `origin/infection`. Its first-parent history is
infection → mutation → outbreak → quarantine (each a matched decomp), then 449dcdf8 "Build 4-in-1
.hack//IMOQ Super-ROM" (2026-11-26), then about 110 fixes and a story runner
(`tools/story_vol1..4.py`) that beat all four volumes in PCSX2. The user has also played Infection
through on the super ISO on a real PS2: the experience and UI felt identical to retail Vol. 1.

- **Not a matching decomp any more.** GCC 15 / C++20; `__MWERKS__`, `#line`, `DroppedDouble` and
  obsolete pragmas are removed.
- **Quarantine engine, all volumes.**
  - `volumeNum` is mutable and starts at Vol. 1 on a new game.
  - Each volume has its own dialogue, voice and subtitle tables.
  - Finishing a volume (`evmng.cpp`) plays its staff roll, offers the Clear Save, converts the save
    (`ccStartEventConvert` + `ConvGame`), plays the next `OPENING*.PSS` and goes to the next
    volume's desktop.
- **Saves.**
  - One memory card folder: `BASLUS-20564DOTHACK`. The port uses `BASLUS-20267DOTHACK`
    (`port/ps2/libmc.cpp`).
  - Each slot also gets an extension file, `dhextNN` (`savext.h`).
  - Saves from earlier volumes load and are converted automatically.
- **Engine limits lifted.**
  - The limits are named in `include/source/constants.h`.
  - Lists grow at runtime (`imoq::Vector`, `imoq::BlockPool`), and field and dungeon grids are
    sized at runtime.
  - This overlaps the limit lifts made for IMOQ Studio.
- **Text in source.** Text tables are source `.inc` files (`*_text.inc`), not read from the retail
  executable.
- **Data Drain crash.** 120204d5 keeps every character's ccChar part at offset 0. This is the same
  crash the port fixed for itself (the PC base-subobject offset).
- **Test tools.** A debug mode (`configure.py --debug-mode`) and a PINE test hook (`testhook.h`,
  `tools/pcsx2_test.py`).
- **Size.** Against infection: 642 files, +67k / −61k lines. About 369 source files.

### Data

- **Quarantine's disc:**
  - all 1,072 `DATA.BIN` members (`repack_assets.py` only recompresses them to LZ4; the code
    decodes both LZ4 frames and gzip);
  - the sound data;
  - the English cutscene banks `STRCMNE`, `STR1E`, `STR2E`, `STR4E` and `STRSUBE`.
- **Infection's disc:** `PSS/OPENING.PSS`, `VOICE/EVVOL1.BIN`, `VOICE_E/EVVOL1_E.BIN`.
- **Mutation's disc:** `OPENING2.PSS`, the `EVVOL2` voice banks.
- **Outbreak's disc:**
  - `OPENING3.PSS` and the `EVVOL3` voice banks;
  - `BOSSTALK`, `BSTALK_E` and `MIAE`;
  - the dual-audio `STREAM/STR3E.BIN`.
- **Built by the repack:** Japanese banks 6 and 7 (`STR1.BIN`, `STR2.BIN`). Each is the English
  stream with its voice chunks replaced by Infection's or Mutation's.

## Where the port stands

- **The game code.** `game/` is infection 9d041dd5, clang-formatted, with 1,250 `PC_PORT`
  references in 253 files. `game/units.txt` lists 214 units.
- **Tooling tied to Infection's disc:**
  - `base.zip` is built from one disc image, with DATA.BIN treated as 1,023 members.
  - `port/assets/text.cpp` (TEXT json) and `port/ps2/exec_assets.cpp` (fonts, VU microcode) read
    `SLUS_202.67` by symbol.
  - Also built on Infection's data: IMOQ Studio's catalog, the look tables
    (`tools/look_tables.py`), widescreen, texture packs and every `verify.py` scenario baseline.

## The task

1. **Swap the code base.**
   - Replace `game/` with IMOQ's `src/` and `include/`, then re-place the port blocks.
   - Use the decomp-final method: a three-way merge with base infection 9d041dd5, ours `game/` and
     theirs IMOQ, all clang-formatted.
   - Re-place port blocks per function rather than per hunk, because most hard files are
     Quarantine's versions: common, menu, evmng, sdmng, fellow.
   - Port blocks on the wrong side of a change still compile, so run the neighbour check and the
     `verify.py` screenshots.
   - CMake and `units.txt` need the new units: fellow18–20, kyvia*, boss08, pgbreed/pgrace,
     stfroll4/srdata4, savext and `imoq/`.
   - Audit the Vol. 2–4 code for 64-bit problems; it has never had the port's fixes.
   - Choose between IMOQ's limit lifts and Studio's.
2. **Data without the super ISO.**
   - The PC port doesn't need the PS2 executable, the overlays, LZ4 or the DVD-9 image.
   - The first launch builds `base.zip` from Quarantine's disc plus the other discs' files, as
     `build_iso.py` and `repack_assets.py` do. DATA.BIN members stay gzip, as today.
   - Still to test: whether Quarantine's disc alone runs, with the Vol. 1–3 voices and openings
     missing.
3. **Re-key the tooling.**
   - Fonts and microcode come from `SLUS_205.64`, or are built from source (`ccInitDL.dsm`).
   - Text mods come from the compiled tables.
   - Recheck Studio's catalog and the look tables, and the movie player for the four openings and
     the volume transitions.
   - Move to the new memory card folder, with a migration so Infection saves still load.
4. **Online design (open decision).**
   - Which volume does a shared world run at: the host's, or per player?
   - What happens to guests when the host crosses a volume transition?
   - What changes:
     - the lobby protocol version;
     - CharData and class growth;
     - server-side saves with `dhext`;
     - a `game.volume` API for Lua and UI mods;
     - the autosave opening rules for later volumes;
     - a changelog entry.
5. **Testing.**
   - Every scenario baseline resets.
   - Porting the story runner and test hook to the native build would give a run to the end of
     Vol. 4 as a regression test.

**Branching:** do the swap on a branch from main, not online. Once it's beatable, merge into main,
then main → online → server as usual.

**Risks:**
- re-placing the port blocks, which is the bulk of the work;
- players needing Quarantine's disc at least, and all four discs for everything;
- the scenario baselines resetting.

Gameplay parity of Vol. 1 is not a risk: real PS2 hardware confirmed it.

## First step: the spike

On a throwaway branch:
1. Swap in IMOQ's tree.
2. Restore only the essential port hooks: boot, gs, cdvd and memory.
3. Add a `base.zip` builder that reads the four disc images.
4. Try to reach the title.

Then count the port blocks that can't be placed, to measure the real cost before committing to the
swap.

## Status (2026-12-01, branch superrom)

Done:
- game/ is the IMOQ tree with the port merged in; builds on Linux and Windows.
- The first launch builds base.zip from all four discs (setup screen with a row per volume, or
  `--iso` once per disc): Quarantine's data, the other discs' openings and voice banks, Outbreak's
  dual-audio STR3E.BIN, and the Japanese Vol. 1/2 cutscene banks built as the decomp's
  repack_assets.py does (STREAM/STRJP.TBL patches the game's Japanese tables). About 6.5 GB.
- The DATA.BIN catalog is the retail Quarantine disc's (tools/superrom_catalog.py).
- Cutscene members all carry the gzip name `tmp.ccs` on these discs, so an unpacked tree and mods
  name them by index where a STREAM file's names repeat: `STREAM/STRSUBE.BIN/tmp_003.ccs/`.
- Checked: title, a new game's intro and name entry, an Infection save into Mac Anu, a field
  event; Windows on a real GPU.
- A review of every port block whose neighbours changed found and fixed nine misplacements.
- docs/superrom-upstream-bugs.md lists problems in the decomp's own code.
- Dynamic timestep in the code new with Vol. 2-4 (898a7f0): cutscenes, the Grunty race and
  breeding, town 6, menus, the Vol. 4 bosses and effects. Checked: a field warp at 240 and 20 fps
  reaches the same event. The boss effects the timestep PR never handled (all volumes' bosseff.cpp:
  missiles, thunder, Transform, Phantom, laser rains, HellSpecialExpress and the rest) are done too
  (not yet seen in a boss fight: no boss scenario).

To do:
- Text mods: the TEXT/*.json tools read Infection's executable by symbol; they have to take the
  game's compiled tables (the registries are pruned, not regenerated).
- A 64-bit audit of the code new with Vol. 2-4.
- A longer play-through (story runner), the volume transitions, autosave and the debug save.
- docs: building.md, desktop.md, testing.md for four discs.
- Merge into main, then online (volume design) and server.

## Text and tables for mods (TEXT/<unit>.json)

On this branch the text tools read the game's own tables instead of Infection's executable:

- `tools/gen_text_registry.py` scans game/src (and the .inc files it includes) and writes
  `game/include/source/<file>_registry.inc` for every file with tables: each table's name,
  address, size and type, the struct layouts it uses (offsetof: the PC build's own) and the length
  of every string literal (multi-line strings hold NUL-separated lines). Run it after changing game
  sources. `tools/text_tables_extra.txt` names tables registered besides those found by type.
- A unit is a source file (`evmsg`, `itemtbl`, `strtbl` ...), its JSON an object of tables by
  symbol name. Every text table of the four volumes is there (3,700 tables in 132 units), with Vol.
  2-4's new ones (`evMsgM401`, ...).
- A table is a list (of rows: objects by field name; a 2D table a list of rows). A string is text,
  or a list of lines when the literal holds NUL-ended lines (`["I'll check my e-mail first.", "",
  ""]`); `null` is no string. A pointer to another table (or a row of it) is its name (`"evMsgM101"`,
  `"rtpcChat[3]"`).
- Kept from the earlier format, for IMOQ Studio: messages' fields are `mode` and `lines`; item codes
  are `"R000"`; the item lists read `"R000 x5 Health Drink"` (shops, item boxes, starting items,
  trades, equipment lists), enemy lists `"130 Goblin"`. Names come from the tables as edited.
- Patching writes only what differs, so a mod can hold a whole unit or just the tables it edits.
  Checked: every unpacked unit, loaded back unchanged, changes nothing.
- Voice lines (VOICE/) and cutscene members (STREAM/) read the same registries; the cutscene banks
  are Quarantine's STRCMNE, STR1E-STR4E and STRSUBE (the built Japanese banks are rebuilt from
  them, not edited).
