# The four volumes

Aura uses one executable for Infection, Mutation, Outbreak and Quarantine. The engine comes from the [IMOQ_Decomp Super-ROM](super-rom.md) and picks each volume's data and dialogue at runtime.

## Game data

The setup screen accepts the four US disc images in any order. For command-line setup, pass `--iso` once per disc. The game identifies each disc from its boot file.

| Volume | Disc ID | Data used |
| --- | --- | --- |
| Infection | SLUS-20267 | Opening movie and voice banks |
| Mutation | SLUS-20562 | Opening movie and voice banks |
| Outbreak | SLUS-20563 | Opening movie, voice banks, boss audio and dual-audio cutscene bank |
| Quarantine | SLUS-20564 | Shared game and sound data, and the remaining movie, voice and cutscene banks |

`base.zip` combines these files and the rebuilt Japanese cutscene banks for Infection and Mutation. Keep the archive beside the executable. The browser can build or read the same archive.

## Saves

At the end of each volume, make the clear save when prompted. The game converts it and opens the next volume. Back up the full `memcard/` folder so the per-slot `dhextNN` extension files are included.

## Multiplayer

Match game builds and content across the session. The dedicated server builds a separate, much smaller `base.zip` from the Quarantine disc and reads rules and event data for all four volumes. See the [server guide](mmo-admins.md).
