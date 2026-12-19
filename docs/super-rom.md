# The Super-ROM migration

Aura initially used the matching Infection engine. The port moved to the four-volume engine from
IMOQ_Decomp's `IMOQ` branch in December 2026. The port's copy lives in `game/` and uses one engine
for all four volumes. See [Building Aura](building.md#running) for setup and save paths.

## Data and engine

- Quarantine supplies the shared DATA.BIN, sound, engine assets and most cutscene banks.
- The other three discs supply their openings and volume-specific voices. Outbreak also supplies
  the dual-audio STR3E cutscene bank and boss audio.
- The base builder assembles Infection and Mutation's Japanese cutscene banks using their voice
  chunks and Quarantine's English stream banks. The game stores the resulting tables in
  `STREAM/STRJP.TBL`.
- Duplicate cutscene member names use their index, for example
  `STREAM/STRSUBE.BIN/tmp_003.ccs/`.
- A clear save advances to the next volume. Extra slot data lives in `dhextNN` beside the save.
- Follow up engine changes with the [story runner](testing.md#story-and-gameplay-tests).
  See [upstream bug notes](superrom-upstream-bugs.md) for migration findings.

## Missable side quests

Retail volumes kept playing after the credits (the save menu, then back to the desktop in the same
volume), so each had a postgame. Aura goes on to the next volume as soon as the credits end, and a
cleared Vol. 1-3 save loads into the next one. Side quests from every volume keep running in later
volumes, except these, which check the volume number and so must be finished before that
volume's ending:

- Vol. 2: SIGN-02 to SIGN-05 (events 165-168), the memory fragments M:Wavemaster, M:Twin Blade,
  M:Heavy Axeman and M:Long Arm. SIGN-05 opens after story event 114, two before the ending (116).
- Vol. 3: SIGN-7 (event 265), the Grunty foods Mushroom to Bloody Egg.

Vol. 1's postgame Grunty step (GOB1-5, event 54, after the ending) has no volume check and runs in
Vol. 2. Vol. 4 doesn't move on, so its postgame (events 315-317, 360) stays. A choice to stay in a
cleared volume (as retail) was considered on 2026-12-18 and left for later: it needs a prompt after
the credits, one when a clear save loads, and the mmo server's story to wait for it.

## Text and table mods

Aura reads text directly from its compiled tables. Run `tools/gen_text_registry.py` after changing
registered tables. It generates the per-unit registry from the source and includes field offsets
and string lengths. `tools/text_tables_extra.txt` lists additional tables.

- `TEXT/<unit>.json` maps table names to rows. The unit is a source file such as `evmsg`,
  `itemtbl` or `strtbl`.
- Multi-line literals become arrays of strings. A missing string is `null`.
  Table references use the symbol name or a row such as `rtpcChat[3]`.
- A mod can include only the tables it edits. Voice and cutscene tooling use the same registries.
- Trades, shops, item boxes and the fountain's ranks were different on each retail disc. A table
  Vol. 1, 2 or 3 had in another form has a copy named `volN_TABLE` beside the main one (Vol. 4's,
  and every volume's that had the same): `vol1_npcDefTradeList` in `TEXT/tradelst.json`,
  `vol1_ItemBoxList00` in `TEXT/itemlist.json`. A mod edits the copy for that volume. The copies
  come from the matched decompilations in IMOQ_Decomp's history (`tools/gen_volume_tables.py`);
  the game reads them through `TABLEVol()` (`game/include/source/voltables.h`).
