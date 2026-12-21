# Input scenarios

`IMOQ_INPUT` scripts for headless regression runs. Each needs the memory card it was
recorded with (`IMOQ_MEMCARD`); timings are in frames from boot. The two field scripts were recorded
without The World's sign-in, where an offline run stops: add `--host --port 47950` to their commands.

| Script | Card | Reaches |
| --- | --- | --- |
| `camera_tutorial_swaps.txt` | the same | `first_field.txt` keyed by game frame (`IMOQ_INPUT_SWAPS=1`), continuing into Orca's camera tutorial and rotating with R1 while the warp gates are in view (about swap 8190). The performance benchmark window is swaps 7945-8190. |
| `to_desktop.txt` | any card with a save in its first file | From boot: the title's Data Load, the card, its first file, Yes, then the "loaded" message: the desktop is up by about frame 3500 (the Mailer chosen). Most desktop tests start here (docs/testing.md). |
| `first_field.txt` | a save made right after registration (desktop, before The World) | Load the save, open The World, follow the Orca tutorial through the Chaos Gate into "Bursting Passed Over Aqua Field" (about frame 11500). |

```sh
IMOQ_MEMCARD=memcard IMOQ_INPUT="$(cat tools/scenarios/first_field.txt)" \
    IMOQ_DUMP_FRAME=11500 build/linux/imoq --base base.zip --frames 12000
```

Benchmark (game frames 7945-8190, the camera tutorial in the first field):

```sh
IMOQ_MEMCARD=memcard IMOQ_INPUT_SWAPS=1 IMOQ_INPUT="$(cat tools/scenarios/camera_tutorial_swaps.txt)" \
    IMOQ_BENCH_SWAPS=1 IMOQ_BENCH_FROM=7945 IMOQ_BENCH_FRAMES=245 build/linux/imoq --base base.zip --frames 30000
```
