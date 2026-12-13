/* What UI mods keep with a save (docs/ui-mods-api.md: savedata): each mod's JSON text, kept in a
   file of the port's beside the save (dhmodNN, the memory card's save folder). The game writes it
   when it writes the save and reads it when it loads one (sdmng.cpp); the mods' runtime puts each
   mod's text in and takes it out. Callable from any thread. */
#ifndef IMOQ_SAVEDATA_H
#define IMOQ_SAVEDATA_H

#ifdef __cplusplus
extern "C" {
#endif

enum { IMOQ_SAVEDATA_MAX = 0x10000 }; /* the file's bytes, at most */

/* Game: the file to write with the save (a JSON object: mod name -> its value); its bytes, or 0
   when there's nothing to keep (no file). */
int imoq_savedata_file(unsigned char* out, int max);
/* Game: a save was loaded, and its file (n bytes; n < 0: it has none). */
void imoq_savedata_loaded(const unsigned char* data, int n);
/* Such a file kept elsewhere (a server's character: port/game/net_saves.cpp), by UTF-8 path: read
   (its bytes into out, at most max; -1 none) and written (folders made; 1 done). */
int imoq_savedata_read_path(const char* path, unsigned char* out, int max);
int imoq_savedata_write_path(const char* path, const unsigned char* data, int n);

#ifdef __cplusplus
}

#include <string>

namespace ps2::savedata {
// The mods' runtime: the loaded save's file as it came, and a count that changes with each load
// (0: none loaded yet this run).
unsigned serial(std::string* loaded);
// A mod's value now (JSON text; "" removes it), kept for the next save.
void put(const std::string& mod, const std::string& json);
// ... and as kept now ("" none).
std::string get(const std::string& mod);
} // namespace ps2::savedata
#endif

#endif
