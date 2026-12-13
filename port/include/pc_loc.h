// The port's own text, translatable (docs/translations.md). Two files, each a JSON object from the
// English text to its translation, in a mod's LANG/ folder:
//   LANG/game.json  what the game draws in its own font (menus, help lines, its message boxes): the
//                   game's Shift-JIS; "\u0000" for each of the game's line ends (a NUL in the source)
//   LANG/ui.json    the ImGui windows and the chat and log lines (UTF-8)
// lang/game.json and lang/ui.json list every string, made by tools/gen_lang.py from the uses of TRG
// and TR below: wrap only string literals in them (the tool reads the source).
#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
// The translation of ENGLISH (LENGTH bytes, NULs included) or ENGLISH itself; kept for good.
const char* PC_LocGame(const char* english, size_t length);
const char* PC_LocUi(const char* english, size_t length);
const char* PC_LocUiText(const char* english);   // (to its NUL)
const char* PC_LocGameText(const char* english); // (to its first NUL)
#ifdef __cplusplus
}
#endif

// ("" s: a literal only, so the tool sees every string)
#define TRG(s) PC_LocGame("" s, sizeof(s) - 1)
#define TR(s) PC_LocUi("" s, sizeof(s) - 1)
// A table's literal, made before the translations are read: marked for the tool here, translated
// where it's used with PC_LocUiText / PC_LocGameText (one line: to its first NUL)
#define TRN(s) ("" s)
#define TRGN(s) ("" s)

#ifdef __cplusplus
#include <initializer_list>
#include <string>

// TEXT with {0}, {1}, ... replaced by ARGS (a translation may put them in another order).
std::string PC_LocFormat(const char* text, std::initializer_list<std::string> args);

// Game text (a TRG translation, Shift-JIS) as UTF-8, for the times an ImGui window shows it too.
std::string PC_LocGameToUi(const std::string& game);
#endif
