// PC shim: all game code is matched C/C++, so assembly fallbacks expand to nothing.
#pragma once
#define INCLUDE_ASM_H
#define INCLUDE_ASM(FOLDER, NAME)
#define INCLUDE_RODATA(FOLDER, NAME)
