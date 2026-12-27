// Zip archives for the game's packaged data (docs/modernization.md, milestone 7 packaging): the
// base archive built from the disc on first launch, and mods' archives over it. Read with random
// access: a stored entry is read in place, a deflated one decompressed whole (by the caller, once).
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace ps2 {

class ZipReader {
public:
    struct Entry {
        std::string name; // as stored (UTF-8, '/' separated)
        uint64_t local = 0, compressed = 0, size = 0; // its local header's offset in the archive, its sizes
        mutable uint64_t data = 0; // (the data's offset: worked out from the local header at the first read)
        uint32_t index = 0;
        uint32_t crc = 0; // its CRC-32 (the archive's: what its bytes are, without reading them)
        bool deflated = false;
    };
    ~ZipReader();
    bool open(const std::filesystem::path& path);
    const std::vector<Entry>& entries() const { return m_entries; }
    // An entry by path, any case ("data/town/x.ccs"); null when none.
    const Entry* find(const std::string& lower_path) const;
    // The entries `out` says so of (by path, lower case), left out as if they weren't in it. How many.
    size_t leave_out(const std::function<bool(const std::string& lower_path)>& out);
    // Bytes of a stored entry, in place.
    bool read(const Entry& e, uint64_t from, size_t n, void* dst);
    // A whole entry, decompressed.
    bool extract(const Entry& e, std::vector<uint8_t>* out);
    const std::filesystem::path& path() const { return m_path; }

private:
    std::filesystem::path m_path;
    std::FILE* m_file = nullptr;
    uint64_t m_file_size = 0;
    void* m_zip = nullptr; // mz_zip_archive
    std::vector<Entry> m_entries;
    std::map<std::string, size_t> m_by_path;
    std::mutex m_mutex;
    bool data_offset_locked(const Entry& e);
};

class ZipWriter {
public:
    ~ZipWriter();
    bool open(const std::filesystem::path& path);
    // Raw deflate data (raw_deflate) of `size` bytes with CRC-32 `crc`, or stored bytes.
    bool add_deflated(const std::string& name, const std::vector<uint8_t>& raw_deflate, uint64_t size, uint32_t crc);
    bool add_stored(const std::string& name, const void* data, size_t size);
    // Stored bytes read a piece at a time (read(offset, buffer, n) -> bytes read): a file of
    // gigabytes isn't held whole.
    bool add_stored_stream(const std::string& name, uint64_t size, const std::function<size_t(uint64_t, void*, size_t)>& read);
    bool finish();

private:
    std::FILE* m_file = nullptr;
    void* m_zip = nullptr;
    bool m_open = false;
};

// The output size must match exactly.
bool Inflate(const void* input, size_t bytes, void* output, size_t size, bool zlib_header);

// Deflates bytes (raw deflate, for ZipWriter::add_deflated) and gives their CRC-32.
std::vector<uint8_t> zip_deflate(const std::vector<uint8_t>& data, int level, uint32_t* crc);

// fopen with a UTF-8 path on every platform.
std::FILE* open_file(const std::filesystem::path& path, const char* mode);
// Android's file picker gives addresses (content://...), not paths: open_file reads those through this,
// set by port/android/android.cpp.
extern std::FILE* (*g_open_content)(const char* address);
bool is_content(const std::string& path);
// What such a file is called, from the same place.
extern std::string (*g_content_name)(const char* address);

} // namespace ps2
