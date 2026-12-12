# Texture packs

A texture pack replaces the game's textures with larger ones, up to 8× their size, without changing the game's files. Packs are ordinary mods (a folder or a zip) with a `textures/` folder.

> **Note** Texture packs are drawn by the Vulkan renderer (the default in the Windows and Linux versions) and by the browser player. The other native renderers draw the game's own textures.

## How a texture is named

`textures/<texture>-<palette>.png` replaces one colourway. `textures/<texture>.png` covers all palettes and remains compatible with older packs. An exact pair wins over the general file. The later mod wins for the same path.

Each key is 16 hex digits. The texture key covers indices, size and depth. The palette key covers all 16 or 256 RGBA entries in index order, including transparency. Copy the filename from a dump before painting.

## Making replacements

### 1. Dump the textures

| Command | What it writes |
|---|---|
| `imoq --dump-textures [DIR]` | Indexed PNGs of pairs seen in play, including generated palettes and pages. `runtime.tsv` records new files, GS addresses and frames. `IMOQ_TEX_DUMP` also selects the folder. |
| `imoq --dump-all-textures [DIR]` | Static pairs from mounted DATA and cutscenes, including alternate palettes and mods. `index.tsv` lists each pair once. `bindings.tsv` lists every source, texture and palette name. |

Both default to `texture-dump` beside the game and keep existing PNGs. Some images are upside down in memory. Keep that orientation.

### 2. Paint or upscale

Use the original size or the same integer scale up to 8× on both axes. Save without interlacing.

- **Indexed PNGs** (8 bits or fewer per pixel) are drawn through the palette the game draws the texture with. Their own palette is ignored, so the game's recolours and palette animations keep working.
- **Colour PNGs** (RGB, RGBA, grey) are drawn as they are. Alpha 255 is fully opaque.

For changing palettes, use an **indexed** `<texture>.png` as the fallback. Keep equal-looking indices distinct if they animate separately. Add full-colour pairs for any fixed looks. Unmatched palettes use the live game texture when there is no fallback. A full-colour fallback intentionally fixes every remaining look to one image.

#### Native fonts

For high-resolution text, supply both colour sheets in `textures/` at 1× to 8× scale. Keep the sheets upright, with one base pixel of padding on each side of each glyph. Extend ink colours one pixel into transparent edges before saving.

| File | Base size | Padded cell |
| --- | --- | --- |
| `ef8x16.png` | 160×396 | 10×18 |
| `ef12x20.png` | 224×484 | 14×22 |

Each sheet has 16 columns and 22 rows. Use the original 112 cells in `FONT/` order, then U+00A0 through U+017F, then `‐‑–—‘’‚“”„•…€™‹›`. The optional `textures/xasc00.png` uses the dumped 256×256 sprite sheet orientation.

List extra non-ASCII characters in `textures/glyphs.txt` in increasing code point order (UTF-8, no duplicates, line breaks optional). Pack them left to right into `glyphs0.png`, `glyphs1.png` and so on, 512 per sheet. Each sheet is 32 columns by 16 rows of 22×22 cells (704×352 before scaling). Leave a one-pixel border around the 20×20 ink area. Use its left 10×20 for narrow characters.

Separate packs can add `textures/glyphs-japanese.txt`, `glyphs-japanese0.png` and so on. The game loads the main list first, then named lists alphabetically, up to 16 sheets total. The first available copy of each character wins.

Missing glyphs or sheets fall back to the game's renderer for the entire text run. Custom `FONT/` sheets or `FONT/spacing.json` take priority over the two text sizes.

#### Toon materials

For toon actors, add an optional `<texture>-<palette>.surface.png` beside the colour PNG. Use `<texture>.surface.png` for a general replacement. The two files can use different integer scales. Keep the same orientation and UV layout.

Save as linear 8-bit RGBA with straight alpha. Red selects skin and green selects hair. Alpha shifts the cel boundary. Use 128 for neutral, lower for a crease and higher to lift a cheek into the light. Opacity comes from the colour PNG.

Keep reflections out of the colour PNG. Blue controls the response to light.

- On clothing and equipment, use 0 for matte cloth, 177 for a broad metal reflection, 210 for a narrow band across a plate and 254 for a streak along the UV island's V axis.
- On hair, vary the grooves around 120 to break up the character's highlight.
- On skin, leave blue near zero. To place an eye catchlight, paint a small convex dome in the iris, from 255 at its centre to 0 at its edge.

Keep red and green at a combined 255 or below for ordinary surfaces. Any excess makes the pixel emit its painted colour into the scene before bloom. Use `(255, 255, 0, 128)` for full emission without gloss.

### 3. Put them in a mod

```
mods/my-pack/
  textures/
    97635f397b58d427.png
    97635f397b58d427-56ea993044a4244d.png
```

Turn the mod on in the Mods window and start the game.

## Making a whole pack with an upscaler

`tools/make_texture_pack.sh DUMP OUT.zip [--model M] [--rgba] [--work DIR] [--gpu N]` makes a pack from a dump with the Real-ESRGAN upscaler:

The default upscales one image per texture and maps each pixel to a nearby source index. `--rgba` processes every pair separately, keeping full colour. When calling `imoq_texpack` directly, use `--rgba` on both `prepare` and `finish`. RGB and alpha are padded and upscaled separately.

Upscaled images are kept in the work folder (by default beside `OUT.zip`), and only textures whose input changed are upscaled again.

## Region replacements

A region replacement covers a fixed rectangle on a texture that changes during play.

```
textures/r<W>x<H>b<bits>_<x>_<y>_<w>x<h>_<key>.png
```

The key is that of the rectangle's own indices. `tools/texture_region.py DUMP.png X Y W H PACK_DIR` crops and names one from a dumped texture. For example, crop the field minimap at `80 160 176 96` to replace just the icons while the game generates the terrain.

## Memory and speed

- Materials queue matching pairs and surface maps on first binding. Workers decode the remaining PNGs on demand. The game draws its own texture until the replacement is ready.
- The cache holds up to 512 MiB of decoded images and 384 MiB of palette expansions. It discards the least recently used first.
- Each replacement gets mip levels, so it doesn't shimmer when it's drawn small.
- `IMOQ_TEX_REPLACE=0` turns packs off.
- Aura's logo is drawn over a pack's title logo too, unless **Aura Settings → System → Title logo** is on Original.

## Online

Texture packs are personal. They're not compared between players in a session, and no one else needs yours. See [[Mods_online]].

## See also

- [[Models#full-size-textures-on-imported-models|Full-size textures on imported models]]
- [[Aura_Studio#pictures|Aura Studio's Pictures view]], for changing the textures in the game's own files
