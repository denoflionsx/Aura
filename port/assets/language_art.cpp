#include "assets/language_art.h"

#include "assets/ccs.h"
#include "assets/iso.h"
#include "assets/language_text.h"
#include "host/sha256.h"
#include "pc_artwork.h"
#include "ps2/cdvd.h"
#include "ps2/dynlib.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/tex_replace.h"
#include "ps2/zip.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

namespace {

using Bytes = std::vector<uint8_t>;
using Chunks = std::map<int, Bytes>;
using Streams = std::map<std::string, Chunks, std::less<>>;

struct Piece {
    int key, slot; // Negative keys are palettes. Slot numbers depend on the base disc.
    const char* hash;
    unsigned offset, size, vertex, uv;
    double scale;
};

struct Source {
    const char *name, *language, *file;
    unsigned volume, sector, packed, height, first, count;
};

#include "assets/language_art.inc"

std::string sBase, sActive;
std::map<std::string, const Source*, std::less<>> sNative;
std::map<std::string, int, std::less<>> sHeights;
std::map<const ccStream*, Chunks> sOriginal;
std::unique_ptr<ps2::ZipReader> sArchive;
Streams sArt;

std::string region(const std::string& id)
{
    if (id == "english") {
        return "us";
    }
    if (id == "japanese") {
        return "jp";
    }
    if (id == "korean") {
        return "kr";
    }
    return "pal";
}

const Piece* native_piece(const Source& source, int key)
{
    auto entry = sNative.find(source.name);
    if (entry != sNative.end()) {
        const Source& native = *entry->second;
        for (unsigned index = 0; index < native.count; ++index) {
            const Piece& piece = kPieces[native.first + index];
            if (piece.key == key) {
                return &piece;
            }
        }
    }
    return nullptr;
}

bool needed(const Source& source, const Piece& piece)
{
    const Piece* original = native_piece(source, piece.key);
    return !piece.key || (original && std::strcmp(original->hash, piece.hash) != 0);
}

bool available(const std::string& id)
{
    if (id == sBase) {
        return true;
    }
    if (!sArchive) {
        return false;
    }
    bool found = false;
    for (const Source& source : kSources) {
        if (id != source.language) {
            continue;
        }
        found = true;
        for (unsigned index = 0; index < source.count; ++index) {
            const Piece& piece = kPieces[source.first + index];
            if (needed(source, piece) && !sArchive->find(piece.hash)) {
                return false;
            }
        }
    }
    return found;
}

using Pieces = std::map<std::string, Bytes>;

void collect(const Source& source, assets::IsoImage& disc, Pieces& pieces)
{
    Bytes data;
    for (unsigned index = 0; index < source.count; ++index) {
        const Piece& piece = kPieces[source.first + index];
        if (!needed(source, piece) || pieces.count(piece.hash) || (sArchive && sArchive->find(piece.hash))) {
            continue;
        }
        if (data.empty()) {
            uint32_t lsn, size;
            if (!disc.find(source.file, &lsn, &size) || source.sector * 2048ull + source.packed > size) {
                throw std::runtime_error(source.file);
            }
            data = assets::gunzip_bytes(disc.read(lsn + source.sector, source.packed));
        }
        Bytes bytes;
        auto copy = [&](size_t offset, size_t size) {
            if (offset + size > data.size()) {
                throw std::runtime_error(source.name);
            }
            bytes.insert(bytes.end(), data.begin() + offset, data.begin() + offset + size);
        };
        copy(piece.offset, piece.vertex ? 4 : piece.size);
        if (piece.vertex) {
            copy(piece.vertex, 24);
            copy(piece.uv, 16);
        }
        host::Sha256 hash;
        hash.add(bytes.data(), bytes.size());
        if (hash.hex().compare(0, 16, piece.hash) != 0) {
            throw std::runtime_error(std::string("Unexpected artwork in ") + source.name);
        }
        pieces.emplace(piece.hash, std::move(bytes));
    }
}

void Save_Cache(const fs::path& path, const Pieces& additions)
{
    fs::create_directories(path.parent_path());
    fs::path part = path;
    part += ".part";
    {
        ps2::ZipWriter zip;
        if (!zip.open(part)) {
            throw std::runtime_error("Cannot open artwork cache");
        }
        auto add = [&](const std::string& key, const Bytes& bytes) {
            uint32_t crc;
            const Bytes packed = ps2::zip_deflate(bytes, 6, &crc);
            if (!zip.add_deflated(key, packed, bytes.size(), crc)) {
                throw std::runtime_error("Cannot write artwork cache");
            }
        };
        if (sArchive) {
            for (const auto& entry : sArchive->entries()) {
                Bytes bytes;
                if (!sArchive->extract(entry, &bytes)) {
                    throw std::runtime_error("Cannot read cached artwork");
                }
                add(entry.name, bytes);
            }
        }
        for (const auto& [key, bytes] : additions) {
            add(key, bytes);
        }
        if (!zip.finish()) {
            throw std::runtime_error("Cannot finish artwork cache");
        }
    }
    sArchive.reset();
    fs::rename(part, path);
}

// Convert between four- and eight-bit indexed releases before the GS palette permutation.
void convert(Chunks& pieces, const Source& source)
{
    for (auto& [key, data] : pieces) {
        const Piece* original = native_piece(source, key);
        if (!original) {
            continue;
        }
        if (data.empty() || (key < 0 && data.size() == 64 && original->size == 1024)) {
            data.resize(original->size);
        }
        else if (key > 0 && data.size() * 2 == original->size) {
            Bytes expanded;
            expanded.reserve(original->size);
            for (uint8_t pair : data) {
                expanded.push_back(pair & 15);
                expanded.push_back(pair >> 4);
            }
            data = std::move(expanded);
        }
        else if (key > 0 && data.size() == original->size * 2) {
            auto& palette = pieces.at(1 - key);
            if (palette.size() != 1024) {
                throw std::runtime_error("Invalid credit palette");
            }
            // Credits use either opaque greys or white with varying alpha.
            const bool opaque = std::all_of(data.begin(), data.end(), [&](uint8_t value) { return palette[value * 4 + 3] == 128; });
            auto level = [&](uint8_t value) {
                const auto* color = palette.data() + value * 4;
                return opaque ? (color[0] + 2 * color[1] + color[2] + 34) / 68 : (color[3] * 15 + 64) / 128;
            };
            for (size_t index = 0; index < original->size; ++index) {
                data[index] = static_cast<uint8_t>(level(data[index * 2]) | (level(data[index * 2 + 1]) << 4));
            }
            data.resize(original->size);
            palette.resize(64);
            for (int index = 0; index < 16; ++index) {
                std::fill_n(palette.data() + index * 4, 3, opaque ? index * 17 : 255);
                palette[index * 4 + 3] = static_cast<uint8_t>(opaque ? 128 : (index * 128 + 7) / 15);
            }
        }
        else if (original->vertex && data.size() == 44) {
            float scale;
            std::memcpy(&scale, data.data(), 4);
            for (size_t offset = 4; offset < 28; offset += 2) {
                int16_t coordinate;
                std::memcpy(&coordinate, data.data() + offset, 2);
                coordinate = static_cast<int16_t>(std::nearbyint(coordinate * (scale / original->scale)));
                std::memcpy(data.data() + offset, &coordinate, 2);
            }
        }
    }
}

void set_piece(Chunks& chunks, int slot, bool palette, Bytes bytes)
{
    if (palette && bytes.size() == 1024) {
        for (int offset = 32; offset < 1024; offset += 128) {
            std::swap_ranges(bytes.begin() + offset, bytes.begin() + offset + 32, bytes.begin() + offset + 32);
        }
    }
    chunks[slot] = std::move(bytes);
}

void apply_source(const Source& source)
{
    if (source.height) {
        sHeights[source.name] = source.height;
    }
    Chunks pieces;
    for (unsigned index = 0; index < source.count; ++index) {
        const Piece& piece = kPieces[source.first + index];
        if (!needed(source, piece)) {
            continue;
        }
        auto* entry = sArchive->find(piece.hash);
        if (!entry || entry->size != piece.size || !sArchive->extract(*entry, &pieces[piece.key])) {
            throw std::runtime_error(source.name);
        }
    }
    convert(pieces, source);
    for (auto& [key, data] : pieces) {
        if (!key) {
            if (data.size() < 44) {
                throw std::runtime_error(source.name);
            }
            std::memset(data.data() + 12, 0, 32);
            std::memcpy(data.data() + 12, source.name, std::strlen(source.name));
            sArt[source.name][0] = std::move(data);
        }
        else if (const Piece* original = native_piece(source, key); original && data.size() == original->size) {
            set_piece(sArt[source.name], original->slot, key < 0, std::move(data));
        }
    }
}

// Same CCS files and editable folders used by --unpack. Only texture and palette payloads are applied.
void apply_mod(const fs::path& path)
{
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(path / "textures", error)) {
        const auto& file = entry.path();
        std::string name = file.filename().u8string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return std::tolower(c); });
        if (name.size() <= 4 || name.substr(name.size() - 4) != ".ccs") {
            continue;
        }
        name.resize(name.size() - 4);
        try {
            Bytes bytes;
            if (entry.is_directory()) {
                bytes = assets::ccs_pack(file);
            }
            else {
                std::ifstream input(file, std::ios::binary);
                bytes.assign(std::istreambuf_iterator<char>(input), {});
            }
            if (bytes.size() < 76 || std::memcmp(bytes.data() + 8, "CCSF", 4)) {
                throw std::runtime_error("Expected an uncompressed CCS file");
            }
            auto word = [&](size_t offset) {
                uint32_t value;
                std::memcpy(&value, &bytes.at(offset), sizeof(value));
                return value;
            };
            const unsigned extra = (word(44) & 0xffff) >= 0x92 ? 4 : 0;
            for (const auto& chunk : assets::ccs_chunks(bytes)) {
                const bool palette = chunk.kind == 0x400;
                if (!palette && chunk.kind != 0x300) {
                    continue;
                }
                size_t offset = chunk.offset + (palette ? 24 : 32) + extra;
                if (offset > chunk.end || chunk.end > bytes.size()) {
                    throw std::runtime_error("Invalid texture offset");
                }
                size_t size = static_cast<size_t>(word(offset - 4)) * 4;
                if (size > chunk.end - offset) {
                    throw std::runtime_error("Invalid texture size");
                }
                set_piece(sArt[name], word(chunk.offset + 8), palette, Bytes(bytes.begin() + offset, bytes.begin() + offset + size));
            }
        }
        catch (const std::exception& ex) {
            ps2_log("[language] %s: %s", file.u8string().c_str(), ex.what());
        }
    }
}

} // namespace

namespace assets {

std::string Retail_Catalog(const std::string& id)
{
    const std::string path = "lang/" + id + "/retail.json";
    Bytes data;
    if (ps2::cdvd_read_file(path, &data)) {
        return { data.begin(), data.end() };
    }
    const auto* entry = sArchive ? sArchive->find(path) : nullptr;
    if (entry && sArchive->extract(*entry, &data)) {
        return { data.begin(), data.end() };
    }
    return {};
}

bool Import_Languages(const std::string& base, const std::vector<std::string>& paths)
{
    sBase = base;
    for (const Source& source : kSources) {
        if (base == source.language) {
            sNative[source.name] = &source;
        }
    }
    const fs::path here = fs::u8path(ps2::exe_dir());
    const fs::path cache = here / "languages" / "artwork.zip";
    auto open = [&] {
        auto archive = std::make_unique<ps2::ZipReader>();
        if (archive->open(cache)) {
            sArchive = std::move(archive);
        }
    };
    open();
    std::set<fs::path> folders = { here, here / "isos" };
    std::set<std::string> images;
    std::error_code error;
    for (const auto& path : paths) {
        if (path.empty()) {
            continue;
        }
        if (!ps2::is_content(path)) {
            folders.insert(fs::absolute(fs::u8path(path), error).parent_path());
        }
    }
    for (const auto& folder : folders) {
        for (const auto& entry : fs::directory_iterator(folder, error)) {
            auto ext = entry.path().extension().u8string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
            if (ext == ".iso") {
                images.insert(entry.path().u8string());
            }
        }
    }
    std::map<std::string, std::array<IsoImage, 4>> sets;
    auto add_disc = [&](const std::string& path) {
        IsoImage disc;
        if (disc.open(path)) {
            const std::string boot = disc.boot_file();
            if (int volume = volume_of_boot_file(boot)) {
                sets[region_of_boot_file(boot)][volume - 1] = std::move(disc);
            }
        }
    };
    for (const auto& path : paths) {
        images.erase(path);
    }
    for (const auto& path : images) {
        add_disc(path);
    }
    for (const auto& path : paths) {
        if (!path.empty()) {
            add_disc(path);
        }
    }
    bool success = true;
    Pieces additions;
    for (auto& [key, set] : sets) {
        if (std::any_of(set.begin(), set.end(), [](const auto& image) { return image.path().empty(); })) {
            ps2_log("[language] Incomplete %s disc set, skipping", key.c_str());
            continue;
        }
        try {
            const std::string id = key == "jp" ? "japanese" : key == "kr" ? "korean" : key;
            const std::string path = "lang/" + id + "/retail.json";
            uint32_t sector, size;
            if (key != "us" && !(sArchive && sArchive->find(path)) && !ps2::cdvd_find(path.c_str(), &sector, &size)) {
                for (const auto& [language, text] : Extract_Language_Text(key, set)) {
                    additions.emplace("lang/" + language + "/retail.json", Bytes(text.begin(), text.end()));
                }
            }
            for (const Source& source : kSources) {
                if (key == region(source.language)) {
                    collect(source, set[source.volume - 1], additions);
                }
            }
        }
        catch (const std::exception& ex) {
            ps2_log("[language] %s import failed: %s", key.c_str(), ex.what());
            success = false;
        }
    }
    if (!additions.empty()) {
        try {
            Save_Cache(cache, additions);
            ps2_log("[language] Cached %zu new language files", additions.size());
        }
        catch (const std::exception& ex) {
            ps2_log("[language] %s", ex.what());
            success = false;
            auto part = cache;
            part += ".part";
            fs::remove(part, error);
        }
        open();
    }
    return success;
}

const std::string& select_artwork(const std::string& id, const std::vector<fs::path>& inherited, const std::vector<fs::path>& overrides)
{
    sArt.clear();
    sHeights.clear();
    sActive = available(id) ? id : sBase;
    for (const auto& [name, source] : sNative) {
        if (source->height) {
            sHeights[name] = source->height;
        }
    }
    if (sActive != sBase) {
        try {
            for (const Source& source : kSources) {
                if (sActive == source.language) {
                    apply_source(source);
                }
            }
        }
        catch (const std::exception& ex) {
            ps2_log("[language] Cannot read artwork for %s: %s", sActive.c_str(), ex.what());
            return select_artwork(sBase, inherited, overrides);
        }
    }
    if (inherited != overrides) {
        for (const auto& path : inherited) {
            apply_mod(path);
        }
    }
    for (const auto& path : overrides) {
        apply_mod(path);
    }
    return sActive;
}

const std::string& artwork_language()
{
    return sActive;
}

} // namespace assets

// The Korean title logos, known only by their hashes here: Aura's logo is drawn over them too.
static void note_logo(const char* name, const void* data, size_t size)
{
    if (size != 512 * 256 / 2 || std::strncmp(name, "title", 5)) {
        return;
    }
    ps2::HostAllocScope host;
    host::Sha256 hash;
    hash.add(data, size);
    const std::string hex = hash.hex();
    for (const Source& source : kSources) {
        if (std::strcmp(source.language, "korean") || std::strcmp(source.name, name)) {
            continue;
        }
        for (unsigned index = 0; index < source.count; ++index) {
            const Piece& piece = kPieces[source.first + index];
            if (piece.size == size && !hex.compare(0, 16, piece.hash)) {
                gs::texrep::add_logo(static_cast<const uint8_t*>(data));
            }
        }
    }
}

int PC_ArticleHeight(const char* name, int original)
{
    auto found = sHeights.find(name);
    return found == sHeights.end() ? original : found->second;
}

const unsigned char* PC_ArtFile(const char* name, unsigned* size)
{
    if (sArt.empty()) {
        return nullptr;
    }
    ps2::HostAllocScope host;
    std::string key(name);
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return std::tolower(c); });
    if (auto dot = key.find('.'); dot != std::string::npos) {
        key.resize(dot);
    }
    auto found = sArt.find(key);
    if (found == sArt.end() || !found->second.count(0)) {
        return nullptr;
    }
    const Bytes& file = found->second.at(0);
    *size = static_cast<unsigned>(file.size());
    return file.data();
}

bool PC_ArtActive(const ccStream* stream, const char* name)
{
    return sOriginal.count(stream) || sArt.find(name) != sArt.end() || !std::strncmp(name, "title", 5); // (note_logo)
}

// Only streams that released their transfer buffers need a fresh upload.
const unsigned char* PC_ArtPixels(const ccStream* stream, const char* name, int slot, unsigned& size)
{
    auto original = sOriginal.find(stream);
    if (original == sOriginal.end() || !original->second.count(slot)) {
        return nullptr;
    }
    const Bytes* pixels = &original->second.at(slot);
    auto art = sArt.find(name);
    if (art != sArt.end()) {
        auto patch = art->second.find(slot);
        if (patch != art->second.end() && patch->second.size() == pixels->size()) {
            pixels = &patch->second;
        }
    }
    size = static_cast<unsigned>(pixels->size());
    note_logo(name, pixels->data(), size);
    return pixels->data();
}

void PC_ForgetArtwork(const ccStream* stream)
{
    ps2::HostAllocScope host;
    sOriginal.erase(stream);
}

bool PC_ArtPatch(const ccStream* stream, const char* name, int slot, void* data, unsigned size, bool capture)
{
    if (!data || !size) {
        return false;
    }
    ps2::HostAllocScope host;
    const Bytes* patch = nullptr;
    auto found = sArt.find(name);
    if (found != sArt.end()) {
        auto part = found->second.find(slot);
        if (part != found->second.end() && part->second.size() == size) {
            patch = &part->second;
        }
    }
    if (patch || (capture && sNative.find(name) != sNative.end())) {
        auto* begin = static_cast<const uint8_t*>(data);
        sOriginal[stream].try_emplace(slot, begin, begin + size);
    }
    if (!patch) {
        auto original = sOriginal.find(stream);
        if (original == sOriginal.end() || !original->second.count(slot)) {
            note_logo(name, data, size);
            return false;
        }
        patch = &original->second.at(slot);
    }
    note_logo(name, patch->data(), patch->size());
    if (patch->size() != size || !std::memcmp(data, patch->data(), size)) {
        return false;
    }
    std::memcpy(data, patch->data(), size);
    return true;
}
