# Models

The game's models (characters, weapons, enemies, towns) live in its model files (`.CCS`). A mod changes one by holding the file unpacked in `DATA/DATA.BIN/<category>/<file>/`. Edit it in Blender, swap in another character, or import a model from elsewhere as one of the bodies.

A packed cutscene setup goes in `STREAM/setup/<entry name>`, for example `STREAM/setup/str0301e`. Both voice tracks use it.

## Editing in Blender

1. Export the file:
   - in [[Aura_Studio]]: the **Models** view, **Open in Blender**;
   - or from the command line: `imoq --blender spc/CTU1BODY.CCS --blender-out mods/my-mod`.
2. Edit the glTF in Blender and save it over itself, in the file's `blender/` folder.
3. Start the game. It imports what Blender saved and packs the file.

`--blender` takes a file of the game's data (`spc/CTU1BODY.CCS`), a whole category (`spc`), or `all`. The default output is `blender-export/` beside the game, laid out as a mod folder. A folder that's there already is left as it is, including its Blender files.

What comes back from Blender:

- **Moved, added or deleted geometry.** Changed models are rebuilt: positions snapped to the game's 16-bit grid, triangles restripped, skinned vertices weighted to their four heaviest bones.
- **Shape keys, vertex colours, shadows, and animation tracks** that moved.
- **New materials.** A glTF material with a name the file doesn't know, and a PNG as its base colour, becomes a new texture and material in the file. Keep the model's existing part order so the game finds its parts.

> **Tip** `imoq --blender-import <the file's folder>` imports without starting the game, to check the game takes it.

## Full-size textures on imported models

The game's files hold small textures: a body's textures share 512 KB of texture memory, so 512×512 at 256 colours at most. A larger image on an imported material is kept beside it at full size (`TEX_<name>.hd.png`, the game's size times a whole number up to 8). The game draws it in place of the small one, as a [[Texture_packs|texture pack]] would. Where the game recolours that texture, the image follows the new colours and keeps its detail.

> **Note** The full-size image is drawn where texture packs are: by the Vulkan renderer and the browser player. The other native renderers see the game's small copy.

## Character swaps

A character is found by its file's names, so another character's unpacked file works in a character's place once its names carry the target's prefix.

```
imoq --swap DONOR TARGET MOD
```

This copies `DONOR` into `MOD/DATA/DATA.BIN/TARGET`, and renames the prefix its animations carry (`ANM_ctu2atc0`: `ctu2`) to the target's (`ctu1`, from the target file's name) in every file name and JSON file. It renames the file's own name too: the game finds a loaded file by it, and a mismatch crashes as the player loads.

- `spc/CTU1BODY.CCS` is Kite in the field.
- `imoq --unpack-ccs FILE DIR` unpacks a single model file (as stored or gzipped) for a donor.
- A character's file holds much more than its mesh (Kite's: 36 bones, 47 models, 22 animations), so a swap starts from the donor's whole file. The donor's Blender files aren't copied: export the swapped folder for Blender afterwards.

## Importing a character

[[Aura_Studio]]'s **Import a character…**, on a body in the Models view, turns another model into that body.

**Sources:** an Ocarina of Time player model (`.zobj`), a rigged glTF or `.glb`, or an unrigged `.obj` with its `.mtl` and textures.

- **Rigged models.** Their bones are matched to the body's (Mixamo's and the usual names by word), in a table you can change, with a turn and a tilt for each part.
- **Unrigged models** are given a skeleton read from their shape: a person standing with the arms out or down. A heavy model is first brought down to 8000 triangles. A model split into pieces (pants, cape, torso, head) is rigged piece by piece, and capes and coat skirts follow the body by height.
- **Proportions.** By default the body takes the model's own proportions: the model at the body's height, with its own arm, leg and trunk lengths. Untick **Keep the model's proportions** to stretch it onto the body's build instead.
- **Tilt.** Kite's motions hold the head 11 degrees forward, so a model whose face looks level on its head bone looks at the ground. A head tilt of 11 levels it.

Aura Studio previews the import from the front and side. It saves the original export in `blender/original/` so each import starts from the same model.

## Motion kits

An imported model uses the original model's motions. A **motion kit** replaces its standing, walking and running clips.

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

The Studio's **Motions** panel previews a kit on the body. The **Universal** kit is built in. Put more kits in `<game>/studio/kits/<kit>/`.

## Limits

| Limit | Why |
|---|---|
| 64 bones | The game's skeleton format. |
| 512 KB of textures for a body | The PS2's texture memory, which the game lays its textures out in. Full-size images beside them have no such limit. |

There's no fixed limit on vertices otherwise. Very large meshes cost frame time.

## See also

- [[Texture_packs]]
- [[Tools_reference]]
