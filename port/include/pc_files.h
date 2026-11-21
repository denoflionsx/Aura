// The asset overlay (docs/modernization.md, milestone 6), for game code: DATA.BIN's entries read
// from a folder in place of the archive's. C and C++98 compatible: game code includes it.
#ifndef PC_FILES_H
#define PC_FILES_H

#ifdef __cplusplus
extern "C" {
#endif

// An overlay file for entry `name` of the section at `category_path` ("cdrom0:\\DATA\\town.bin":
// the folder DATA/town/): its sectors (read as the disc's), its size and its flag as DATA.BIN's
// tables have it (gzip's decompressed size, 0 when the file is plain). 0 if there's none.
int PC_DataOverride(const char* category_path, const char* name, unsigned int* lsn, unsigned int* size, int* flag);

// Debugging (--extract-data DIR): one DATA.BIN entry written to DIR/DATA/<section>/<name> as the
// disc has it (gzipped where it is), from its sectors and size; 0 on failure.
int PC_ExtractEntry(const char* dir, const char* category_path, const char* name, unsigned int lsn, unsigned int size);

#ifdef __cplusplus
}
#endif

#endif
