# New bodies

A mod can add player bodies to the game's 18, with a `bodies.json` at its root. New bodies show in character creation and in the **Kite's look** window (F7), after the cast's, in load order.

> **Note** Only the online builds read `bodies.json`. Players without your mod see your body as the cast member it stands in for, unless they take your shared look ([[Mods_online#shared-looks|Shared looks]]).

## bodies.json

```json
{ "bodies": [ { "file": "cmalbody", "name": "Malon", "base": "Kite", "class": "Twin Blade" } ] }
```

| Field | Meaning |
|---|---|
| `file` | The body's file, in the mod at `DATA/DATA.BIN/spc/<FILE>.CCS/` (`cmalbody` is `spc/CMALBODY.CCS/`). Up to 23 letters, digits or `_`, and not a name the disc uses. |
| `name` | The name shown in character creation. |
| `base` | The cast member it stands in for, by number (0-17) or name: its voice, face and portrait, its height for names above it, its place in the story's checks, and what other players see when they can't take the body's shared look. |
| `class` | The class character creation starts it in, by number (0-5) or name. The base's by default. |
| `portrait` | Optional. A square PNG in the mod with the face in the middle, 330 pixels or more: `DATA/DATA.BIN/spc/<FILE>.CCS/portrait.png`. It takes the place of the base's portrait on your menus. Other players still see the base's. |

A save keeps a new body by its file. If the mod is gone, the save loads with the base instead.

## Moves

A body's moves are named after the first four letters of its file (`ANM_cmalnut2`). Any it doesn't have come from elsewhere, retargeted to its bones by part name:

- stands, walks, runs, being hit and the rest from its **base's** file;
- attacks, spells and skills from a cast member of its **class**.

So a body needs only the shared skeleton's part names (`OBJ_t0 head` …), and no motions of its own at all.

The game's skin and hair recolouring is left off on new bodies, since their textures aren't the cast's.

## Making one in Aura Studio

1. Import a character on a body ([[Models#importing-a-character|Importing a character]]).
2. Choose **Add it as a new body**, with its name, base and class.

The Studio copies the body under a new file name made from the body's name (Malon becomes `cmalbody`). It renames the copy the way a swap does, writes the import into it, and lists it in `bodies.json`. The copy keeps all the motions of the body it came from.

## Motion kits

A new body stands, walks and runs as the body it was made from does. A **motion kit** plays clips made for another skeleton over those motions instead, so the body moves its own way.

A kit is a folder holding its clips (`.glb` or `.gltf` files, each a rig in a T-pose with its animations: an animation library as it comes, or one file per clip) and `kit.json`:

```json
{
  "name": "Universal",
  "about": "A relaxed stand, a walk and a sprint.",
  "motions": {
    "nut0": { "clip": "Idle_Loop", "arms": "nut4@1.2" },
    "nut2": { "clip": "Idle_Loop", "arms": "nut4@1.2" },
    "wal0": { "clip": "Walk_Loop" },
    "run0": "Sprint_Loop"
  }
}
```

- **Motions** are named by the end of the body's motion name: `nut0` to `nut4` the stands, `wal0` the walk, `run0` the run. A still player goes through all five stands, so a kit that leaves one out leaves the body's own pose popping in.
- **`clip`** is an animation's name in any of the kit's files, or the name of a file that holds one. A string alone is the clip.
- **`arms`** says how the arms go:
  - left out: as the clip has them;
  - `"own"`: the body's own motion's arms;
  - `"<motion>@<seconds>"`: held as another of the body's motions has them at that moment. The game always draws a weapon in the hand, and a clip made for empty hands would hang it at the hips, so borrowing the arms of a stand keeps the weapon clear.

In [[Models#importing-a-character|Import a character]], the **Motions** choice picks a kit, and the preview shows the body standing, walking or running with it. The kit's clips are written into the body's motions with the import. The **Universal** kit is built in. Put more kits in `<game>/studio/kits/<kit>/`.

## Testing

`IMOQ_TEST_BODY=N` makes Kite use body N whatever the save or the F7 choice says. 0-17 are the cast's bodies, and 18 and up are the mods' bodies, in load order.

It works only in a game built from source. The released packages ignore testing switches.

## See also

- [[Models]]
- [[Mods_online]]
