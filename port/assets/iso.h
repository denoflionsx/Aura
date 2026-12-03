// A disc image read on its own (ISO 9660, as the PS2 discs are), beside the one the game runs from
// (ps2::cdvd): the first launch takes files from the other volumes' discs into the base archive.
#pragma once

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace assets {

class IsoImage {
public:
    bool open(const std::string& path); // false if it isn't an ISO 9660 image
    // A file by its path ("STREAM/STR1.BIN", any case); false when it isn't there.
    bool find(const std::string& path, uint32_t* lsn, uint32_t* size);
    // `size` bytes from sector `lsn` on; throws when the image doesn't read.
    std::vector<uint8_t> read(uint32_t lsn, uint32_t size);
    std::vector<uint8_t> read_file(const std::string& path); // (throws when it isn't there)
    std::string boot_file(); // SYSTEM.CNF's BOOT2 ("SLUS_205.64"), or empty
    const std::string& path() const { return m_path; }

private:
    bool find_in(uint32_t dir_lsn, uint32_t dir_size, const std::string& name, uint32_t* lsn, uint32_t* size, bool* is_dir);
    // (Not std::ifstream: llvm-mingw's seeks are 32-bit, and past 2 GiB a read failed, so the four
    // volumes' archive was never built on Windows. _fseeki64 there, as port/ps2/cdvd.cpp.)
    struct Closer {
        void operator()(std::FILE* f) const { std::fclose(f); }
    };
    std::unique_ptr<std::FILE, Closer> m_file;
    std::string m_path;
    uint32_t m_root_lsn = 0, m_root_size = 0;
};

// Which volume a disc is, by its executable: 1 Infection ... 4 Quarantine, 0 none of them.
int volume_of_boot_file(const std::string& boot);

} // namespace assets

#include <filesystem>

namespace assets {

struct BaseExtra;

// The four volumes' disc images among `isos` (any order): Quarantine's path, and what the base
// archive takes from the other three (tools/build_iso.py's lists) plus the Japanese Vol. 1/2
// cutscene banks, built into `tree`. False with `why` when one is missing or a build fails.
bool collect_volumes(const std::vector<std::string>& isos, const std::filesystem::path& tree, std::string* quarantine, std::vector<BaseExtra>* extras, std::string* why);

int build_jp_banks(IsoImage& quarantine, IsoImage& infection, IsoImage& mutation, const std::filesystem::path& out);

} // namespace assets
