// Aura menu translations (docs/translations.md). LANG/<id>/game.json and ui.json use UTF-8.
// Preserve \u0000 line endings in game text. tools/gen_lang.py extracts IDs from literal calls.
#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
// A table's string: its id (none: shown as it is) and its English.
typedef struct PC_LocText {
    const char* id;
    const char* text;
} PC_LocText;

// ID's translation, or ENGLISH (LENGTH bytes, NULs included) when there's none or it doesn't keep
// ENGLISH's line ends, %-codes and {n} places; kept for good.
const char* PC_LocGame(const char* id, const char* english, size_t length);
const char* PC_LocUi(const char* id, const char* english, size_t length);
const char* PC_LocUiText(PC_LocText text);   // (to its NUL)
const char* PC_LocGameText(PC_LocText text); // (to its first NUL)
#ifdef __cplusplus
}
#endif

// ("" id, "" s: literals only, so the tool sees every string)
#define TRG(id, s) PC_LocGame("" id, "" s, sizeof(s) - 1)
#define TR(id, s) PC_LocUi("" id, "" s, sizeof(s) - 1)
// A table's string, made before the translations are read: a PC_LocText, translated where it's
// used with PC_LocUiText / PC_LocGameText (one line: to its first NUL). PC_LOC_AS_IS: never translated.
#define TRN(id, s) (PC_LocText{ "" id, "" s })
#define TRGN(id, s) (PC_LocText{ "" id, "" s })
#define PC_LOC_AS_IS(s) (PC_LocText{ nullptr, "" s })

#ifdef __cplusplus
#include <initializer_list>
#include <string>

// TEXT with {0}, {1}, ... replaced by ARGS (a translation may put them in another order).
std::string PC_LocFormat(const char* text, std::initializer_list<std::string> args);

// Game text as UTF-8, for the times an ImGui window shows it too.
std::string PC_LocGameToUi(const std::string& game);
#endif
