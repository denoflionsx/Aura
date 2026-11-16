# IMOQ_Recomp

A native PC port of *.hack//Infection* (PS2, USA SLUS-20267) for 64-bit Windows
and Linux, built from the matching decompilation in
[IMOQ_Decomp](https://github.com/denoflionsx/IMOQ_Decomp) (a submodule). No
emulator: the game's own C/C++ is compiled for x86-64 against a PC
reimplementation of the PS2 SDK and hardware.

**Status:** scaffold. The PS2 replacement layer, host backends, and build run
on both platforms, and the built-in self test passes. The game sources don't
compile for the PC yet; [docs/porting-plan.md](docs/porting-plan.md) lists
what's needed, measured by `tools/probe.py`.

You need your own copy of the game; no game data is included or distributed.

- [Building and running](docs/building.md)
- [Porting plan and architecture](docs/porting-plan.md)
