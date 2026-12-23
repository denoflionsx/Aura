# The Super-ROM migration

Aura initially used the matching Infection engine. The port moved to the four-volume engine from
IMOQ_Decomp's `IMOQ` branch in December 2026. The port's copy lives in `game/` and uses one engine
for all four volumes. See [Building Aura](building.md#running) for setup and save paths.

## Data and engine

- [One regional set](series.md#game-data) supplies all four volumes. Quarantine provides
  shared DATA.BIN, sound and engine assets. The earlier discs supply openings and voices.
- US builds combine Infection and Mutation's Japanese voice chunks with Quarantine's
  cutscenes and save the tables in `STREAM/STRJP.TBL`. Other regions use their retail
  cutscene banks and tables from the corresponding executables (`STREAM/REGION.TBL`).
- Duplicate cutscene member names use their index, for example
  `STREAM/STRSUBE.BIN/tmp_003.ccs/`.
- A clear save can stay in its volume or go on to the next. Extra slot data lives in `dhextNN` beside the save.
- Follow up engine changes with the [story runner](testing.md#story-and-gameplay-tests).
  See [upstream bug notes](superrom-upstream-bugs.md) for migration findings.

## Side quests across volumes

Retail volumes kept playing after the credits (the save menu, then back to the desktop in the same
volume), so each had a postgame. After Vol. 1 to 3's credits, Aura asks whether to stay or to go on to
the next volume, and asks again each time a cleared save that stayed is loaded (on the desktop). The
story runner goes straight on; `IMOQ_TEST_ASK_VOLUME` asks there too (`1` stays, `2` goes on, `12` the
first time one and then the other).

Staying keeps the volume's party members, dungeon layouts, shops, trades and treasure. Going on changes
them: Vol. 2's first event leaves only BlackRose to invite until its first chapter is done, and the
volume number changes how a keyword dungeon's rooms are rolled (`ChooseRoomSize`).

No new save data marks it: a save that cleared Vol. 1 to 3 and hasn't completed the next volume's first
event (100, 200, 300) has stayed (`ccSaveBetweenVolumes`, `mother.cpp`). Going on (`LoadGame(true)`)
completes it.

No side quest is lost by going on: each volume's keep running in the later ones. Some check the volume
number (events 165-168, SIGN-02 to SIGN-05, in Vol. 2; event 265, SIGN-7, in Vol. 3), but the check
means "this volume or later" (`evmng.cpp`, condition 0x27 with comparison 1). A later volume's side
quests all wait for one of its main events, so none starts early in a cleared volume.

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
