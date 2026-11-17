// Disc access backed by the user's ISO image.
#pragma once

#include <cstdint>
#include <string>

namespace ps2 {

// Opens the disc image. Returns false (and logs) if it is missing or not ISO 9660.
bool cdvd_open(const std::string& iso_path);

// Reads 2048-byte sectors. Returns false past the end of the image.
bool cdvd_read_sectors(uint32_t lsn, uint32_t count, void* dst);

// Looks up "\\DIR\\FILE.EXT;1" style paths (case-insensitive, version optional).
bool cdvd_find(const char* path, uint32_t* lsn, uint32_t* size);

// The disc's boot executable, from SYSTEM.CNF's BOOT2 line ("SLUS_202.67"); empty if none.
std::string cdvd_boot_file();

} // namespace ps2
