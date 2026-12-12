# Aura architecture

Aura builds the four-volume engine in `game/` as native C++20 on x64 and ARM64, and as wasm32 for the web. The port started with the matching Infection decompilation and moved to the [four-volume Super-ROM](super-rom.md) from [IMOQ_Decomp](https://github.com/denoflionsx/IMOQ_Decomp).

| Path | Role |
| --- | --- |
| `game/src/source/` | Gameplay, events, menus and game tables |
| `game/src/system/` | Game heap, scene and stream loaders, graphics and thread helpers |
| `port/ps2/` | PS2 SDK replacements, DMA and VU/GS support |
| `port/host/` and `port/web/` | SDL, headless and browser hosts |
| `port/render/` and `port/vk/` | Scene records and Vulkan renderer |
| `port/assets/` | Disc reads, `base.zip`, mod import and asset conversion |
| `port/net/` and `mmo/` | Client and host networking, dedicated server and lobby |

## Platform boundaries

- Use typed pointers for host objects. Use `uintptr_t` to represent a host address as an integer, and `size_t` or `ptrdiff_t` for native sizes and offsets.
- Preserve the widths and layouts of disc records, saves, network messages and PS2 DMA tags. DMA addresses are encoded from a guest arena below 256 MiB. Use `PcGuestPtr<T>` and `PC_Guest_Address` for that boundary. Host stacks and ordinary host allocations use native pointers.
- EE threads share one scheduler. The runtime switches fibers by priority and keeps the game's execution order.
- The renderer takes scene data from the game and retains the VIF/GIF path for packets the game still sends. The software GS also gives headless tests a deterministic image path.

## Working on the source

Edit `game/` and `port/` directly. `game/units.txt` lists the game's translation units. After editing registered text or voice tables, run `tools/gen_text_registry.py`.

See [Building Aura](building.md), [Testing](testing.md) and [the four-volume data layout](series.md).
