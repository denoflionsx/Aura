# Texture packs

A texture pack replaces the game's textures with larger ones, up to 8× their size, without changing the game's files. Packs are ordinary mods (a folder or a zip) with a `textures/` folder.

> **Note** Texture packs are drawn by the Vulkan renderer (the default in the Windows and Linux versions) and by the browser player. The other native renderers draw the game's own textures.

## How a texture is named

Each texture is named by a **key**: a 64-bit hash of its pixels' palette indices, its size and its depth, but not its palette. So a texture is the same one whatever palette it's drawn with: one replacement covers every recolour of it.

A replacement is `textures/<key>.png`, the original's size times a whole number up to 8, on both sides.

## Making replacements

### 1. Dump the textures

| Command | What it writes |
|---|---|
| `imoq --dump-textures [DIR]` | Every paletted texture the game draws while you play, once each, as an indexed PNG named by its key (default `texture-dump` beside the game). `IMOQ_TEX_DUMP` does the same. |
| `imoq --dump-all-textures [DIR]` | Every paletted texture in the game's model files, including your mods', without playing (about 3400 textures, 70 MB, in seconds). |

Both write `index.tsv`, listing each texture's size and format. The second also lists the file and texture name it came from (`spc/CBU1BODY.CCS TEX_cbu1body`). Some textures are stored upside down, as the game holds them (the area names' lettering).

### 2. Paint or upscale

Edit the PNG at a larger size: 2×, 4× or 8× the original on both sides. Two kinds of PNG work:

- **Indexed PNGs** (8 bits or fewer per pixel) are drawn through the palette the game draws the texture with. Their own palette is ignored, so the game's recolours and palette animations keep working.
- **Colour PNGs** (RGB, RGBA, grey) are drawn as they are. Alpha 255 is fully opaque.

### 3. Put them in a mod

```
mods/my-pack/
  textures/
    0123456789abcdef.png
    ...
```

Turn the mod on in the Mods window and start the game.

## Making a whole pack with an upscaler

`tools/make_texture_pack.sh DUMP OUT.zip [--model M] [--rgba] [--work DIR] [--gpu N]` makes a pack from a dump with the Real-ESRGAN upscaler:

1. It writes each dumped texture through its palette, padded so edges and tiling come out right, with its transparency as an image of its own.
2. The upscaler makes it 4× larger.
3. It cuts the result back and maps it onto the texture's own palette, so recolours still work (`--rgba` keeps full colour instead).

Upscaled images are kept in the work folder (by default beside `OUT.zip`), and only textures whose input changed are upscaled again. A whole dump took 17 minutes on a laptop GPU and made a 628 MB pack.

## Region replacements

Some textures change as the game runs, such as the page the game writes text into. A region replacement covers a rectangle of one that stays the same:

```
textures/r<W>x<H>b<bits>_<x>_<y>_<w>x<h>_<key>.png
```

The key is that of the rectangle's own indices. `tools/texture_region.py DUMP.png X Y W H PACK_DIR` crops and names one from a dumped texture. The font page's glyphs are replaced this way.

## Memory and speed

- PNGs are decoded on worker threads the first time a texture is seen. The game's own texture shows until the replacement is ready.
- Decoded images are kept within 512 MB, and the coloured copies made from them for each palette within 384 MB. The least recently used are dropped and decoded again when needed.
- Each replacement gets mip levels, so it doesn't shimmer when it's drawn small.
- `IMOQ_TEX_REPLACE=0` turns packs off.
- Aura's logo is drawn over a pack's title logo too, unless **Title logo** in PC Settings is on Original.

## Online

Texture packs are personal. They're not compared between players in a session, and no one else needs yours. See [[Mods_online]].

## See also

- [[Models#full-size-textures-on-imported-models|Full-size textures on imported models]]
- [[Aura_Studio#pictures|Aura Studio's Pictures view]], for changing the textures in the game's own files
