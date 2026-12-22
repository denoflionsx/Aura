# The four volumes

Aura uses one executable for Infection, Mutation, Outbreak and Quarantine. The engine comes from the [IMOQ_Decomp Super-ROM](super-rom.md) and picks each volume's data and dialogue at runtime.

## Game data

Select one disc per volume from a single region. Pass `--iso` once per image in any order
or use the setup screen. Aura identifies each image by its boot file.

| Volume | US | PAL | KR | JP |
| --- | --- | --- | --- | --- |
| Infection | SLUS-20267 | SLES-52237 | SLKA-25080 | SLPS-25121 |
| Mutation | SLUS-20562 | SLES-52467 | SLKA-25138 | SLPS-25143 |
| Outbreak | SLUS-20563 | SLES-52469 | SLKA-25145 | SLPS-25158 |
| Quarantine | SLUS-20564 | SLES-52468 | SLKA-25174 | SLPS-25202 |

If you pass multiple complete sets on the first run, Aura builds `base.zip` from the first
available region in the order US, PAL, KR, JP. The base determines the default artwork and
voice options. The Japanese discs have Japanese voices only.

Setup extracts your region's text. US English is always available.
Additional sets supply [text and artwork](translations.md). When artwork is missing,
Aura keeps the base textures. The browser and native builds use the same `base.zip`.

## Saves

At the end of each volume, make the clear save when prompted. The game converts it and opens the next volume. Back up the full `memcard/` folder so the per-slot `dhextNN` extension files are included.

## Multiplayer

Match game builds and content across the session. The dedicated server builds a separate, much smaller `base.zip` from the US Quarantine disc and reads rules and event data for all four volumes. See the [server guide](mmo-admins.md).
