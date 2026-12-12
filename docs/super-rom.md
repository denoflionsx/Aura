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

## Text and table mods

Aura reads text directly from its compiled tables. Run `tools/gen_text_registry.py` after changing
registered tables. It generates the per-unit registry from the source and includes field offsets
and string lengths. `tools/text_tables_extra.txt` lists additional tables.

- `TEXT/<unit>.json` maps table names to rows. The unit is a source file such as `evmsg`,
  `itemtbl` or `strtbl`.
- Multi-line literals become arrays of strings. A missing string is `null`.
  Table references use the symbol name or a row such as `rtpcChat[3]`.
- A mod can include only the tables it edits. Voice and cutscene tooling use the same registries.
