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

// Loading at the hardware's speed (docs/modernization.md, milestone 7): whether scene files are
// read whole and decoded from memory (1), or passed on through the game's loader threads a block a
// game tick as the disc's were (0: IMOQ_DISC_SPEED=1).
int PC_FastLoad(void);

// A DATA.BIN entry's `size` bytes from sector `lsn`, inflated when `gzip` (a gzip member with its
// header), into `out` (`out_size` bytes: the decompressed size). 0 on failure.
int PC_ReadEntry(unsigned int lsn, unsigned int size, int gzip, void* out, unsigned int out_size);

// Fast preloaded/async cutscene streaming (1 when fast loads are on and not deterministic).
int PC_FastStream(void);

// Read and (if gzip_size != 0) inflate an entire stream entry into a host-heap buffer.
// Caller frees with PC_FreeStreamBuf(). Returns NULL on failure.
void* PC_ReadStreamAlloc(unsigned int lsn, unsigned int size, unsigned int gzip_size, unsigned int* out_size);
void PC_FreeStreamBuf(void* buf);

// Async background prefetcher for a sequence of cutscene stream entries (lsn/size/gzip arrays).
typedef struct PcStreamPrefetchReq {
    unsigned int lsn;
    unsigned int size;
    unsigned int gzip_size;
    int skip; // 1 for on-memory entries (type == -2)
} PcStreamPrefetchReq;

void* PC_StreamPrefetchStart(const PcStreamPrefetchReq* reqs, int count);
void* PC_StreamPrefetchTake(void* handle, int idx, unsigned int* out_size);
void PC_StreamPrefetchDestroy(void* handle);

// Debugging (--extract-data DIR): one DATA.BIN entry written to DIR/DATA/<section>/<name> as the
// disc has it (gzipped where it is), from its sectors and size; 0 on failure.
int PC_ExtractEntry(const char* dir, const char* category_path, const char* name, unsigned int lsn, unsigned int size);

#ifdef __cplusplus
}
#endif

#endif
