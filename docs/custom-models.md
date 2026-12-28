# Making a custom player model

What a 3D model needs so that Aura can turn it into a playable character. It's written for whoever makes the
model, a person or an AI 3D tool. [Part 9](#9-a-brief-you-can-copy) is a short version to hand over.

**Must** means it fails or looks wrong otherwise. **Should** is what has worked well in practice. Sizes are fractions of the
character's height: 0.04 is 4% of it. The real size doesn't matter, because the importer scales the model to the game's.

## 1. The short version

| | |
| --- | --- |
| File | `.obj` with `.mtl` and PNG images, no skeleton needed. Or `.glb` / `.gltf` **with** a skeleton |
| Stance | Upright, Y up, facing +Z, A-pose: arms straight, 45 degrees out, clear of the body |
| Triangles | 8,000 to 12,000 in all is best, 50,000 at most |
| Arms and legs | At least 0.04 thick everywhere, wrists too |
| Materials | 2 to 4 |
| Images | Opaque colour PNG, sides a power of two, 2048 x 2048 at most |
| Texture coordinates | Multiples of 1/256, rounded **before** painting |
| Smallest modelled detail | 0.003. Paint anything finer |
| Moving face | Optional: materials `FACE_EYES_4` and `FACE_MOUTH_4` |
| Player's colours | Optional: materials named `LOOK_CLOTHES`, `LOOK_HAIR` and `LOOK_SKIN` follow the player's choices (part 8) |

## 2. The file

**Without a skeleton: `.obj`.** The importer builds the skeleton and weights from the shape. This is the route tested most.

- The `.mtl` names each image with `map_Kd` and a plain file name, in the same folder.
- Only the colour (`Kd`), opacity (`d`) and colour image (`map_Kd`) are read.
- Include normals. Without them they're worked out, and everything that shares points looks smooth.

**With a skeleton: `.glb` or `.gltf`.** It **must** have a skin (a mesh weighted to bones); without one it's refused, so export
an unrigged model as `.obj`.

- Bones are matched by name: `hips` or `pelvis`, `spine`, `chest`, `neck`, `head`, and for each side shoulder, upper arm, forearm,
  hand, thigh, calf, foot and toe. Mixamo's names are known. Any others can be matched by hand in Studio.
- Bones with no match move with their parent. The game's hand has one finger joint, so fingers move together.
- Each point keeps its four strongest bones.
- The file's own animations and shape keys aren't used.
- Images must be PNG. A JPEG is ignored, and the material becomes one flat colour.

Ocarina of Time player models (`.zobj`) also work.

## 3. Stance

These rules matter most for an `.obj`, because the skeleton is found from the shape alone.

- **Must** stand upright on Y = 0, facing +Z, centred on X = 0. A model lying along Z is stood up automatically.
- **Must** have two legs with clear air between them up to the crotch: 0.03 or more.
- **Must** have two arms clear of the body, hips and any cape.
- **Should** be an A-pose: arms straight, 45 degrees out, palms down, legs straight, feet flat, toes forward.
- **Should** be symmetrical, with no tilted head, bent hip or twisted shoulders.
- Unusual builds are fine: the body takes the model's own proportions. Each arm and leg bone can become 0.4 to 2.5 times the
  length it has on the original body.
- Nothing held in the hands. The game adds the weapon itself.

If no skeleton can be read from the volume, the importer falls back to the outline and says so in a note. Don't ignore that note:
the outline takes a hood for a head and a cape for arms.

## 4. Shape

**Thickness.** The skeleton finder sees the model as a grid 160 cells high and ignores anything thinner than about 5 cells
(0.031). Arms of 0.027 to 0.034 weren't found. These worked:

| Part | Thickness, in both directions |
| --- | --- |
| Upper arm | 0.048 |
| Elbow, forearm | 0.044 |
| Wrist | 0.040 |

**Triangles.** Aim for 8,000 to 12,000. That's a recommendation, not a limit of the game: it's enough for a detailed face and
hands, and it stays fast with a town full of players. The game's own characters have 1,200 to 1,700.

Measured on a laptop in a 1280 x 720 window with no frame limit, in frames a second. The same model was used at every size, cut
down for the first row and divided further for the last three:

| Triangles | One character, built-in graphics | 31 characters, built-in graphics | 31 characters, graphics card | Other players can see it |
| --- | --- | --- | --- | --- |
| 4,000 | 720 | 400 | 500 | Yes, 421 KB |
| 10,000 | 740 | 365 | 500 | Yes, 548 KB |
| 25,000 | 710 | 230 | 500 | Yes, 845 KB |
| 50,000 | 730 | 160 | 500 | Yes, 1.3 MB |
| 100,000 | 580 | 100 | 475 | No, too many points in one material |

(AMD Radeon 780M and NVIDIA RTX 5060 Laptop, Vulkan, the average of two runs. Runs differed by up to about 15% from their average.)

- **One heavy character costs almost nothing. A crowd does**, and other players see your model on their machines too.
- Up to **25,000** is fine if the design needs it. Treat **50,000** as the most: much beyond that, others may see the stand-in instead.
- Phones, handhelds and the browser version are slower and weren't measured. Stay near 10,000 for them.
- Few materials matter as much as few triangles. A crowd of the original Kite, who has 1,575 triangles but is drawn in 22 parts,
  ran at 260 to 300: slower than the 10,000 triangle model with its 4 materials.

Studio reduces anything heavier to 8,000 unless you raise the limit. Reducing also roughens faces and hair, so it's better to
deliver the right number and set the limit to match. A split that worked for 12,000:

| Head, hair, hood | Torso, arms, hands | Legs, boots | Cape |
| --- | --- | --- | --- |
| 4,500 | 3,200 | 3,000 | 1,300 |

**Pieces.** Separate named objects (`head`, `torso`, `legs`, `cape`) help the importer tell a cape from the body under it.

- Use 24 objects at most. With more, an `.obj` is read as one piece.
- Where two pieces are joined, they can share one loop of points, at identical positions. They shouldn't share points anywhere
  else: a fingertip that shares points with a thigh may be treated as joined to it.
- A join doesn't have to be welded. A hood that simply overlaps a cape works.
- Overlaps and crossings that nobody can see are harmless.

**Bends.** At least three edge loops round each shoulder, elbow, wrist, knee and ankle.

**Hands.** Relaxed, slightly curled, fingers together and thumb apart. They close round a weapon as one.

**Capes and long cloth.** A large, thin sheet follows the trunk only. It isn't simulated and doesn't swing with the legs.

- Make it a thin shell, about 0.01 thick, hanging behind the body.
- Leave 0.02 to 0.04 of air behind the back and 0.05 behind the calves, or the legs come through when running.
- Cover no more than the top third of the upper arm.

**Head, hood and hair.** Everything above the chin turns with the head.

- Keep hair tips and the hood's rim slightly clear of the shoulders.
- Use a few broad, solid locks. Thin cards and spikes look ragged, and a fringe should end above the eyes.
- Skirts, hair and straps have no physics.

**Small parts.** Points are stored in steps of about 0.001, so shapes under 0.003 crumble. Paint studs, seams and stitching.

**Surfaces.** Both sides are drawn with the Vulkan renderer. Let triangles face outwards anyway, and give them outward normals,
which decide the lighting.

## 5. Materials and images

**Names.** Any names work, except that the two face names in part 7 must be exact.

**Images.**

- PNG with sides that are powers of two, from 8 to 2048. They may be oblong, such as 2048 x 512.
- Colour only. Normal, roughness, metal and glow maps aren't used, so paint gloss and soft shading into the colour.
- **Opaque.** Partly transparent areas let you see through to whatever happens to be behind, including the far side of the head.
  Model the shape of hair and lace instead of cutting it out.
- Paint light gently and from above, because the game adds its own. Blacks turn out darker than you see them, so keep folds visible.

**Surface maps (optional).** Players who choose Toon character shading see an image with its folds flattened and a general shine on
the hair, because the game has to guess what each part is. A second PNG tells it, and your paint is then kept. Name it after the
material and put it beside the model file: `LOOK_HAIR.surface.png` for the material `LOOK_HAIR`. It has the same layout as the image,
at the same size or half of it, saved as RGBA. Its channels aren't colours:

| Channel | Meaning | Values |
| --- | --- | --- |
| Red | Skin | 255 on skin, 0 elsewhere |
| Green | Hair | 255 on hair, about 50 on fur and feathers, 0 elsewhere |
| Blue | Shine | Cloth 4, leather 50 to 85, steel 180, bright plate 230; about 120 on hair |
| Alpha | Relief | 128 is level, higher is raised |

- Red and green together must not pass 255: more than that makes the part glow.
- The map only counts for images drawn larger than the game's copy (see below). Without a map a model looks as it did before.

**How much fits.** All of a body's textures share 512 KB in the game's original texture memory, partly taken by the body you
import onto. If yours don't fit, the game makes smaller copies and draws your full image in place of the copy, up to 8 times its
size. This set was drawn at full size:

| Image | Drawn on your screen | Copy, as other players see it |
| --- | --- | --- |
| `body` 2048 x 2048 | 2048 x 2048 | 256 x 256 |
| `head` 2048 x 2048 | 2048 x 2048 | 512 x 512 |
| `FACE_EYES_4` 2048 x 512 | 2048 x 512 | 256 x 64 |
| `FACE_MOUTH_4` 2048 x 512 | 2048 x 512 | 512 x 128 |

- Copies have 256 colours at most. Check that your textures still read at those sizes.
- Every material costs room. Two large images beat six small ones.
- With far too many materials the import stops with "no room in the texture area".

## 6. Texture layout: the mistake that costs most

The game rounds every texture coordinate to a multiple of **1/256** of the image: 8 pixels at 2048. Automatic layouts with
hundreds of tiny pieces collapse under that, and the paint smears. In one model 43% of the triangles were flattened.

**Snap first, paint second:**

1. Lay the model out in few, large pieces: about 40 for a body, 25 for a head. Hide seams on the inner arms and legs, under
   straps and behind the head.
2. Round every coordinate to a multiple of 1/256.
3. Find the triangles this flattened to a line or turned over, and fix them by making them larger or merging them.
   The goal is zero.
4. Only now bake or paint onto the rounded layout. Rounding afterwards brings the smears back.

- Keep every coordinate between 0 and 1.
- Leave 16 pixels between pieces at 2048, and carry the colour into the gaps.
- Give the face the most room, then the chest and whatever has writing on it.
- Plain matching parts, such as soles and palms, may share one place.

## 7. A face that blinks and talks (optional)

Without this, the face is simply painted on and stays still. With it, the eyes blink every few seconds and the mouth moves while
the character speaks.

- Give the eyes one patch of the face with the material **`FACE_EYES_4`**, and the mouth one with **`FACE_MOUTH_4`**. The names must be exact.
- Each image is a row of four equal cells, for example 2048 x 512. The number in the name is the number of cells: 2 to 16 works,
  and 2, 4, 8 or 16 is best.
- Map the patch to the **first cell only**: U from 0 to 0.25 with four cells.

| Cell | Eyes | Mouth |
| --- | --- | --- |
| 1 | Open | Closed |
| 2 | Half closed | A little open |
| 3 | Almost closed | Open |
| 4 | Closed | Round |

- All cells show the same skin, light and edges. Only the eyes or lips change.
- Cell 1 must match the face around it without a visible line. Keep 16 plain pixels at each cell's edges.
- The patch's shape on the face and its cell's shape usually differ, which stretches the picture. If a patch comes out twice as wide
  as it was drawn, draw it half as wide, in every cell.
- Keep the surface under the patches smooth.

**Judge the head from all round, not only from the front:** at 0, 30, 60 and 90 degrees to both sides, and from above and below.
A face that's fine from the front can fall apart from everywhere else.

## 8. Into the game

1. In Aura Studio, open **Models**, choose a body (Kite is `CTU1BODY.CCS`) and press **Make it editable in Blender**. You don't
   need Blender itself.
2. Choose **Import a character...** and pick your file. Set **Triangles at most** to your model's number, or 0 to keep them all.
3. Check the skeleton in the preview, standing, walking and running. Look at the hands, feet and head up close.
4. Under **Motions**, choose **Universal** for a relaxed stand, walk and run. Otherwise the character keeps the stance of the
   body you imported onto. Attacks and spells always come from the class.
5. If the head looks down, raise its **Tilt**. Kite's own stance leans the head forward by 11 degrees.
6. Choose how to add it:
   - **Replace this body** changes an existing character.
   - **Add it as a new body** adds one to character creation. Only online builds have this.

A new body needs a name of up to 23 characters, a class, and a cast member it **stands in for**. That cast member supplies the
voice, portrait and place in the story, and is who you become if the mod is removed.

**A portrait of its own.** Put a square PNG with the face in the middle (330 pixels or more) in the mod, beside the body's files, and
name it in the mod's `bodies.json`: `"portrait": "DATA/DATA.BIN/spc/YOURBODY.CCS/portrait.png"`. The game cuts it to its round frame. Other players see it too, with the body.

Pick a stand-in of the same class: cast members only have skill lines for their own class, so a Heavy Blade with Mia's voice says
nothing when using skills. Attacks and skills are always the class's own, whichever body the model was fitted to.

The same from a command line. `--dry` changes nothing and only writes the preview pictures:

```bash
imoq_studio --import-character mymodel.obj CTU1BODY.gltf --triangles 12000 --kit Universal --preview check.png --dry
```

Without `--dry`, this adds a new body:

```bash
imoq_studio --import-character mymodel.obj CTU1BODY.gltf --triangles 12000 --kit Universal --new-body "My Hero" --base BlackRose --class "Heavy Blade"
```

`CTU1BODY.gltf` is the file Studio exported, in the mod's `DATA/DATA.BIN/spc/CTU1BODY.CCS/blender/` folder. Use its full path.

**Limits in the game**

| | |
| --- | --- |
| Bones | 64, including the body's own. Imported models use the body's bones |
| Bones per point | 4 |
| New bodies from all mods together | 64 |
| Sharing with other players online | 2 MB compressed, 4 MB unpacked, 64 materials, 65,536 points per material |

- A model within this page's numbers is far below the sharing limits: the example above was 560 KB. Other players then see it without
  installing the mod. A model over the limits still works on your own screen, but others see the stand-in.
- Bones added by hand in Blender also stop a model from being shared.
- The player's clothes, hair and skin colours leave a mod's materials alone, unless their names say what they are. A material whose
  name starts with **`LOOK_CLOTHES`**, **`LOOK_HAIR`** or **`LOOK_SKIN`** follows that choice, as a whole: keep each kind of thing in an
  image of its own, and the eyes in a fourth material with any other name. On a new body, other players online see its own colours.
- The shadow, and the models in the game's filmed cutscenes, stay the original's.

**When something looks wrong**

| What you see | Usual cause |
| --- | --- |
| Smeared or streaky paint | Coordinates not rounded before painting, or too many tiny pieces (part 6) |
| A part is one flat colour | Image missing, wrongly named, or not a PNG |
| Stretched or odd arms | Arms too thin, or touching the body or cape (parts 3 and 4) |
| The character crouches like Kite | No motion kit chosen (part 8) |
| You can see through the head | Transparent image (part 5) |
| The mouth or eyes look squashed | Patch and cell have different shapes (part 7) |
| Legs come through the cape | Not enough air behind the legs (part 4) |
| Ragged face or hair | Model was reduced from far more triangles (part 4) |

## 9. A brief you can copy

Fill in the brackets and send it with pictures of the design from the front, side and back, and of the face.

> Make a game character: [name and description]. The attached pictures decide the design. [Say which picture wins where
> they differ.]
>
> **Format:** `.obj` and `.mtl` with PNG images in the same folder. No skeleton. About 12,000 triangles.
>
> **Pose:** Y up, facing +Z, standing on Y = 0, centred on X = 0, 1.0 high. A-pose with straight arms 45 degrees out, palms down.
> Legs straight, feet flat, at least 0.03 of air between the legs up to the crotch. Symmetrical, head level. Empty hands.
>
> **Shape:** named objects `head`, `torso`, `legs` [and `cape`]. Upper arms at least 0.048 thick, forearms 0.044, wrists 0.040.
> Three edge loops at every joint. Fingers together, thumb apart. Hair in broad solid locks, no cards. No modelled detail
> under 0.003: paint it. Arms clear of the body and cape. The cape hangs 0.02 to 0.04 behind the back and 0.05 behind the calves.
>
> **Materials:** `body` (2048 x 2048), `head` (2048 x 2048), `FACE_EYES_4` and `FACE_MOUTH_4` (2048 x 512 each). Colour only, fully opaque.
>
> **Face strips:** four 512 x 512 cells side by side, the patch mapped to the first cell only (U 0 to 0.25). Eyes: open, half
> closed, almost closed, closed. Mouth: closed, a little open, open, round. Same skin and light in every cell, no visible edge
> in the first. Correct the drawing for any stretch between cell and patch.
>
> **Texture layout, in this order:** (1) few, large pieces; (2) round every texture coordinate to a multiple of 1/256; (3) fix every
> triangle that this flattens or turns over, down to zero; (4) only then bake or paint. 16 pixels between pieces, with the colour
> carried into the gaps. It must still look clean with `body` at 256 x 256 and `head` at 512 x 512.
>
> **First send the unpainted shape** with pictures from the front, side and back, and wait for an answer. Then paint.
>
> **Deliver:** the model and images; renders from the front, side and back; the head from eight angles; and notes with the number of
> triangles for each object, flattened triangles after rounding, and the licence.

Checking the unpainted shape first saves the most work. Run it through the `--dry` command above: if the skeleton and the moves
are right, painting can start.
