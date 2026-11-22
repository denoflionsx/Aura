// The rest of the disc as the decomp's tools/assets/assets.py unpacks it: the files it passes through
// unchanged (PASSTHROUGH) and the ISO 9660 image's own layout (iso.py): iso/header.bin (everything
// before the first file), iso/tail.bin (after the last) and iso/layout.json (each file's directory
// record), so a rebuilt disc keeps the retail layout around repacked files.
#include "assets/ccs.h"
#include "assets/json.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <tuple>

namespace fs = std::filesystem;

namespace assets {

namespace {

constexpr size_t SECTOR = 2048;

std::vector<uint8_t> sectors(uint32_t lsn, uint32_t count)
{
    std::vector<uint8_t> b(static_cast<size_t>(count) * SECTOR, 0);
    if (count && !ps2::cdvd_read_sectors(lsn, count, b.data())) {
        throw std::runtime_error("the disc doesn't read");
    }
    return b;
}

uint32_t le32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24);
}

void write(const fs::path& path, const uint8_t* data, size_t size)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
}

bool copy_disc_file(const std::string& rel, const fs::path& to)
{
    std::string disc = "\\" + rel + ";1";
    std::replace(disc.begin(), disc.end(), '/', '\\');
    uint32_t lsn, size;
    if (!ps2::cdvd_find(disc.c_str(), &lsn, &size)) {
        return false;
    }
    std::vector<uint8_t> b = sectors(lsn, static_cast<uint32_t>((size + SECTOR - 1) / SECTOR));
    write(to, b.data(), size);
    return true;
}

} // namespace

// The pass-through files and the image layout into DIR. The count of files written.
int unpack_disc_rest(const fs::path& out)
{
    ps2::status_set("Copying the rest of the disc");
    ps2::HostAllocScope host_alloc;
    int done = 0;
    // PASSTHROUGH: copied as they are.
    for (const char* name : { "SYSTEM.CNF", "IOPRP243.IMG", "OUTSIDE.BIN", "DATA/ICON.BIN" }) {
        done += copy_disc_file(name, out / name) ? 1 : 0;
    }
    for (const char* dir : { "MODULES", "PSS" }) {
        for (const ps2::CdvdEntry& e : ps2::cdvd_list((std::string("\\") + dir).c_str())) {
            if (!e.dir) {
                done += copy_disc_file(std::string(dir) + "/" + e.name, out / dir / e.name) ? 1 : 0;
            }
        }
    }
    if (!ps2::cdvd_iso_open()) {
        ps2_log("[assets] unpacked from the game data archive: iso/ (the disc image's own layout, for building a disc) needs the disc image");
        return done;
    }
    // iso.unpack: the directory records' walk, from the primary volume descriptor's root.
    std::vector<uint8_t> pvd = sectors(16, 1);
    uint32_t root_extent = le32(&pvd[156 + 2]), root_size = le32(&pvd[156 + 10]);
    struct File {
        uint32_t extent;
        std::string path;
        size_t record;
        uint32_t size;
    };
    std::vector<File> files;
    std::function<void(uint32_t, uint32_t, const std::string&)> walk = [&](uint32_t extent, uint32_t size, const std::string& path) {
        std::vector<uint8_t> data = sectors(extent, static_cast<uint32_t>((size + SECTOR - 1) / SECTOR));
        size_t position = 0;
        while (position < size) {
            uint8_t length = data[position];
            if (length == 0) {
                position = (position / SECTOR + 1) * SECTOR;
                continue;
            }
            const uint8_t* rec = &data[position];
            uint32_t start = le32(rec + 2), bytes = le32(rec + 10);
            bool dir = (rec[25] & 2) != 0;
            std::string name(reinterpret_cast<const char*>(rec + 33), rec[32]);
            if (name != std::string(1, '\0') && name != std::string(1, '\1')) {
                name = name.substr(0, name.find(';'));
                std::string full = path.empty() ? name : path + "/" + name;
                if (dir) {
                    walk(start, bytes, full);
                }
                else {
                    files.push_back({ start, full, static_cast<size_t>(extent) * SECTOR + position, bytes });
                }
            }
            position += length;
        }
    };
    walk(root_extent, root_size, "");
    std::sort(files.begin(), files.end(), [](const File& a, const File& b) { return std::tie(a.extent, a.path, a.record, a.size) < std::tie(b.extent, b.path, b.record, b.size); });
    if (files.empty()) {
        return done;
    }
    uint32_t first = files.front().extent;
    uint32_t end = files.back().extent + static_cast<uint32_t>((files.back().size + SECTOR - 1) / SECTOR);
    for (const File& f : files) {
        if (f.record >= static_cast<size_t>(first) * SECTOR) {
            throw std::runtime_error("a directory lies after the first file");
        }
    }
    for (size_t i = 0; i + 1 < files.size(); i++) {
        if (files[i].extent + (files[i].size + SECTOR - 1) / SECTOR != files[i + 1].extent) {
            throw std::runtime_error(files[i].path + ": files are not contiguous");
        }
    }
    std::vector<uint8_t> header = sectors(0, first);
    write(out / "iso" / "header.bin", header.data(), header.size());
    uint32_t total = ps2::cdvd_sector_count();
    std::vector<uint8_t> tail = sectors(end, total > end ? total - end : 0);
    write(out / "iso" / "tail.bin", tail.data(), tail.size());
    Json layout = Json::array();
    for (const File& f : files) {
        Json e = Json::object();
        e.set("path", f.path);
        e.set("record", static_cast<long long>(f.record));
        layout.push(e);
    }
    Json manifest = Json::object();
    manifest.set("files", layout);
    std::ofstream(out / "iso" / "layout.json", std::ios::binary) << dumps(manifest);
    return done + 3;
}

} // namespace assets
