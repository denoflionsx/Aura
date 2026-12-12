# Modern lighting

On native Vulkan, open **Aura Settings → Graphics → Modern lighting** and turn it on. Original lighting is the default and the only option on the web.

Vulkan 1.0 is supported. The menus disable effects and sample counts the GPU cannot run. The renderer builds pipelines on first use and shows progress for slow builds. If modern lighting fails, the game continues with original lighting.

In **F2** or **Aura Settings**, choose **Graphics → Preset**. **PS2** restores the original 4:3 picture and motion. **Faithful** fills the window at native resolution and keeps the original lighting and field distance. **Modern** adds extended fields and real-time lighting. **Stylized** adds toon shading, painterly depth of field, painted light shafts and shadow hatching. All presets keep your frame limit, V-sync and HUD layout.

**Field distance** (PS2 or Extended to 156 m) and **Depth of field** work with either lighting mode. **Painterly** uses the scene's focus settings or fog range and scales strokes with depth and frame height.

**Display** includes the upscale filter and, for Ambient letterboxing, brightness and blur.

With original lighting, set **Shadows** to Off or PS2. Modern lighting adds Low through Ultra. Shadows and **Global illumination** default to Low on mobile GPUs and High on desktop GPUs.

- **Character shading** defaults to Soft. Toon adds stepped shading and softer face shadows.
- **Godrays** use half resolution on Ultra and quarter resolution at lower levels. Enable **Stylized streaks** for painted shafts of sunlight.
- **Shadow hatching** adds fine strokes in shade and crosshatching in deeper shadows.
- **De-light baked shadows** softens shadows in vertex colors before relighting.
- **Ambient dust** controls airborne particles and footstep dust independently of **Grass**.
- **Visibility disk cache** speeds up repeat visits to static scenes. The game trims the oldest entries at 512 MiB or 1,024 files. You can delete `cache/lighting_v1/` with the game closed.

Vulkan shaders are built in. For optional artwork, put these packs in `mods/` and list them in `mods/load_order.txt` in this order, one per line.

1. `UpscaledTextures` contains the `DATA/` and `textures/` folders.
2. `Illustration.zip` overrides character models, cutscenes, textures and material maps.
3. `IllustrationLighting.zip` adds brush and costume atlases.

Online, `textures/` replacements are personal. Packs that change `STREAM/` cutscenes must match the [server's content](online.md).

With the game closed, edit `imoq_settings.ini` for finer control. `grass_distance` is in meters (16–128, default 128). `grass_density`, `grass_width` and `grass_wind` are percentages. `ambient_brightness` and `ambient_blur` control the ambient letterbox.
