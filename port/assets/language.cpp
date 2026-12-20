// See language.h.
#include "assets/language.h"

#include "assets/ccs.h"
#include "assets/iso.h"
#include "pc_exec_assets.h"
#include "pc_text.h"
#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"
#include "ps2/zip.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <memory>
#include <set>

namespace fs = std::filesystem;

namespace assets {

namespace {

// Generated (tools/gen_language_tables.py)
struct LanguageTable {
    const char *unit, *name;
    int type;             // of kLanguageRowTypes
    int volume;           // whose disc it's read from, 1-4
    int program, strings; // of kPrograms: the table's, and its strings'
    uint32_t address[4];  // per language
    int rows;
    int map; // into kLanguageRows, -1: row for row
};
struct LanguageRow {
    int size, slots;
    short at[16]; // strings, char buffers and line counts in the registry's order (-1: a file's name, left alone)
};
struct LanguageFont {
    uint32_t large, small, spacing_large, spacing_small;
};
struct LanguagePicture { // (a file with words in its pictures, in the Quarantine disc's DATA.BIN)
    const char* path;
    uint32_t offset[4], size[4];
};
struct LanguageWord {
    const char* key;
    int volume;
    uint8_t program[4];
    uint32_t address[4];
    uint16_t length[4]; // (its lines' NULs inside)
};
#include "assets/language_tables.inc"

constexpr int kLanguages = 4;
const char* const kNames[kLanguages] = { "french", "german", "italian", "spanish" };
const char kLetters[] = "FGIS"; // (the discs' file names)
const char* const kPrograms[] = { "MAIN", "GCMN", "DESKTOP", "TOPPAGE", "DEMO" };
constexpr int kProgramCount = 4; // (DEMO.PRG has no text)

int volume_of_european_disc(const std::string& boot)
{
    static const char* const kBoot[4] = { "SLES_522.37", "SLES_524.67", "SLES_524.69", "SLES_524.68" };
    for (int v = 0; v < 4; v++) {
        if (boot == kBoot[v]) {
            return v + 1;
        }
    }
    return 0;
}

uint32_t le32(const uint8_t* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

// A program as the PS2 loads it
struct Image {
    uint32_t base = 0;
    std::vector<uint8_t> bytes;

    const uint8_t* at(uint32_t address, size_t size) const
    {
        return address >= base && address - base <= bytes.size() && size <= bytes.size() - (address - base) ? bytes.data() + (address - base) : nullptr;
    }
};

// The executable (ELF: its one segment) or an overlay (its header says where it goes, and is loaded too).
bool load_image(const std::vector<uint8_t>& file, bool executable, Image* out)
{
    if (file.size() < 0x40) {
        return false;
    }
    if (!executable) {
        if (std::memcmp(file.data(), "MWo3", 4)) {
            return false;
        }
        out->base = le32(&file[8]);
        out->bytes = file;
        return true;
    }
    uint32_t ph = le32(&file[28]);
    if (std::memcmp(file.data(), "\x7F" "ELF", 4) || ph > file.size() - 32) {
        return false;
    }
    uint32_t offset = le32(&file[ph + 4]), size = le32(&file[ph + 16]);
    if (offset > file.size() || size > file.size() - offset) {
        return false;
    }
    out->base = le32(&file[ph + 8]);
    out->bytes.assign(file.begin() + offset, file.begin() + offset + size);
    return true;
}

// ---- The pack: the programs of the discs found, v<volume>/<program> ----

bool is_picture(const std::string& name)
{
    return name.rfind("DATA/", 0) == 0;
}

bool is_title(const std::string& name)
{
    return name.rfind("DATA/demo/TITLE", 0) == 0;
}

// (its picture files are left empty unless `whole`: the game reads them from the mounted pack. The
// titles aren't: put_title)
std::map<std::string, std::vector<uint8_t>> read_pack(const fs::path& path, bool whole)
{
    std::map<std::string, std::vector<uint8_t>> files;
    std::error_code ec;
    ps2::ZipReader zip;
    if (!fs::exists(path, ec) || !zip.open(path)) {
        return files;
    }
    for (const auto& e : zip.entries()) {
        std::vector<uint8_t> b;
        if ((!whole && is_picture(e.name) && !is_title(e.name)) || zip.extract(e, &b)) {
            files[e.name] = std::move(b);
        }
    }
    return files;
}

bool has_volume(const std::map<std::string, std::vector<uint8_t>>& files, int v)
{
    for (int p = 0; p < kProgramCount; p++) {
        if (!files.count("v" + std::to_string(v) + "/" + kPrograms[p])) {
            return false;
        }
    }
    return true;
}

bool has_pictures(const std::map<std::string, std::vector<uint8_t>>& files)
{
    return files.count(kLanguageScene.path) && std::all_of(std::begin(kLanguagePictures), std::end(kLanguagePictures), [&](const LanguagePicture& p) { return files.count(p.path) != 0; });
}

// A CCS file as the disc has it: unpacked, and without the language's letter after the name inside it
// (`end`: what follows the letter: str0001fe is the French str0001e).
std::vector<uint8_t> plain_ccs(std::vector<uint8_t> b, int language, const std::string& path, const std::string& end = "")
{
    if (b.size() > 2 && b[0] == 0x1F && b[1] == 0x8B) {
        b = gunzip_bytes(b);
    }
    constexpr size_t kName = 12, kNameSize = 32; // (after the first chunk's head and "CCSF")
    if (b.size() < kName + kNameSize || std::memcmp(&b[8], "CCSF", 4)) {
        throw std::runtime_error(path + " isn't a CCS file there");
    }
    const size_t length = strnlen(reinterpret_cast<const char*>(&b[kName]), kNameSize);
    std::string name(reinterpret_cast<const char*>(&b[kName]), length);
    const size_t letter = length - end.size() - 1;
    if (length > end.size() + 1 && !name.compare(letter + 1, end.size(), end) && std::tolower(static_cast<unsigned char>(name[letter])) == std::tolower(static_cast<unsigned char>(kLetters[language]))) {
        name.erase(letter, 1);
        std::fill_n(&b[kName], length, uint8_t(0));
        std::copy(name.begin(), name.end(), &b[kName]);
    }
    return b;
}

// The translated picture files, each under the name of the English one it stands in for (its own
// has the language's letter after it, TITLE1F, inside too: the game finds a file by that one).
void read_pictures(IsoImage& iso, int language, std::map<std::string, std::vector<uint8_t>>* out)
{
    uint32_t lsn = 0, size = 0;
    if (!iso.find("DATA/DATA.BIN", &lsn, &size)) {
        throw std::runtime_error("no DATA.BIN on the disc");
    }
    for (const LanguagePicture& p : kLanguagePictures) {
        std::vector<uint8_t> b = iso.read(lsn + p.offset[language] / 2048, p.size[language]);
        if (p.offset[0] == p.offset[1]) { // (one file for all the languages, already under the game's name)
            (*out)[p.path] = std::move(b);
            continue;
        }
        (*out)[p.path] = plain_ccs(std::move(b), language, p.path);
    }
    if (!iso.find("STREAM/STRPAL.BIN", &lsn, &size)) {
        throw std::runtime_error("no STRPAL.BIN on the disc");
    }
    const LanguagePicture& s = kLanguageScene;
    (*out)[s.path] = plain_ccs(iso.read(lsn + s.offset[language] / 2048, s.size[language]), language, s.path, "e");
}

std::vector<uint8_t> g_scene;     // (kLanguageScene's file)
std::vector<uint8_t> g_titles[4]; // (each volume's title file)

std::vector<uint8_t> gzip(const std::vector<uint8_t>& b)
{
    uint32_t crc = 0;
    const std::vector<uint8_t> z = ps2::zip_deflate(b, 1, &crc);
    std::vector<uint8_t> out = { 0x1F, 0x8B, 8, 8, 0, 0, 0, 0, 0, 3, 's', 't', 'r', 0 };
    out.insert(out.end(), z.begin(), z.end());
    for (uint32_t v : { crc, static_cast<uint32_t>(b.size()) }) {
        for (int i = 0; i < 4; i++) {
            out.push_back(static_cast<uint8_t>(v >> (8 * i)));
        }
    }
    return out;
}

struct StreamRow { // (the game's STREAMDATA: source/strtbl.h)
    const char* name;
    int32_t ofs, size;
    int16_t type, flag;
    uint32_t gzip;
};

StreamRow* stream_rows(const char* table)
{
    size_t bytes = 0;
    StreamRow* rows = static_cast<StreamRow*>(registered_table("strtbl", table, &bytes));
    return bytes >= 2 * sizeof *rows ? rows : nullptr;
}

// The bank of scenes a table is in (ccCd->fpStreamP), where it is and its size; empty for none
std::string stream_bank(const StreamRow* rows, uint32_t* lsn, uint32_t* size)
{
    static const char* const kBanks[] = { "STRCMNE", "STR1E", "STR2E", "STR3E", "STR4E", "STRSUBE", "STR1", "STR2" };
    if (!rows || rows[0].type < 0 || rows[0].type >= static_cast<int>(std::size(kBanks))) {
        return "";
    }
    const std::string name = std::string("STREAM/") + kBanks[rows[0].type] + ".BIN";
    return ps2::cdvd_find(("\\STREAM\\" + name.substr(7) + ";1").c_str(), lsn, size) && *size ? name : "";
}

// A stream's first part (its only one, for a title's) appended to its bank, the table's row pointed
// at it.
void put_stream(const char* table, const std::vector<uint8_t>& file)
{
    uint32_t lsn = 0, size = 0;
    StreamRow* rows = stream_rows(table);
    const std::string bank = stream_bank(rows, &lsn, &size);
    if (file.empty() || bank.empty()) {
        return;
    }
    std::vector<uint8_t> z = gzip(file);
    const uint32_t end = (size + 2047) / 2048 * 2048, length = static_cast<uint32_t>(z.size());
    auto tail = std::make_shared<ps2::CdvdTail>();
    tail->add_bytes(std::move(z));
    tail->pad(0xFF);
    if (ps2::cdvd_overlay_extend(bank, lsn, size, tail)) {
        rows[1].ofs = static_cast<int32_t>(end - static_cast<uint32_t>(rows[0].ofs));
        rows[1].size = static_cast<int32_t>(length);
        rows[1].gzip = static_cast<uint32_t>(file.size());
    }
}

struct Texture { // (where its pixels and its palette's colours are in the file)
    size_t at = 0, size = 0, colours_at = 0, colours_size = 0;
};

// A CCS file's one-level textures by name. The models' chunks don't give their real sizes, so the
// textures' are looked for (tools/ccs_extract.py).
std::map<std::string, Texture> textures(const std::vector<uint8_t>& d)
{
    std::map<std::string, Texture> out;
    if (d.size() < 76) {
        return out;
    }
    const size_t paths = le32(&d[68]), count = le32(&d[72]), names = 76 + paths * 32;
    if (paths > d.size() / 32 || count > d.size() / 32 || names + count * 32 > d.size()) {
        return out;
    }
    const size_t extra = (d[44] | d[45] << 8) >= 0x92 ? 4 : 0; // (the version)
    std::map<uint32_t, std::pair<size_t, size_t>> colours;
    std::map<uint32_t, std::pair<uint32_t, Texture>> found;
    for (size_t p = names + count * 32; p + 64 <= d.size(); p += 4) {
        const uint32_t tag = le32(&d[p]);
        if (tag != 0xCCCC0300 && tag != 0xCCCC0400) {
            continue;
        }
        const uint32_t id = le32(&d[p + 8]);
        if (tag == 0xCCCC0400) {
            const size_t at = p + 12 + extra + 12, n = le32(&d[p + 12 + extra + 8]);
            if (id < count && (n == 16 || n == 256) && at + n * 4 <= d.size()) {
                colours[id] = { at, n * 4 };
            }
            continue;
        }
        const size_t head = p + 16 + extra; // flags, format, levels after the first, ..., then x, y, words
        const size_t at = head + 16, n = le32(&d[head + 12]);
        if (id < count && d[head + 2] == 0 && n <= d.size() / 4 && at + n * 4 <= d.size()) {
            found[id] = { le32(&d[p + 12]), { at, n * 4, 0, 0 } };
        }
    }
    for (auto& [id, t] : found) {
        auto c = colours.find(t.first);
        if (c != colours.end()) {
            t.second.colours_at = c->second.first;
            t.second.colours_size = c->second.second;
            const char* name = reinterpret_cast<const char*>(&d[names + id * 32]);
            out[std::string(name, strnlen(name, 30))] = t.second;
        }
    }
    return out;
}

// A title's opening brings its own copy of the title's pictures: the words of the menu and the
// copyright from the translated title file. (The European streams are for 25 pictures a second.)
void put_title(const char* table, const std::vector<uint8_t>& title)
{
    uint32_t lsn = 0, size = 0;
    const StreamRow* rows = stream_rows(table);
    if (title.empty() || stream_bank(rows, &lsn, &size).empty()) {
        return;
    }
    const uint32_t offset = static_cast<uint32_t>(rows[0].ofs) + static_cast<uint32_t>(rows[1].ofs), length = static_cast<uint32_t>(rows[1].size);
    std::vector<uint8_t> b((static_cast<size_t>(length) + 2047) / 2048 * 2048);
    if (b.empty() || offset % 2048 || offset > size || length > size - offset || !ps2::cdvd_read_sectors(lsn + offset / 2048, static_cast<uint32_t>(b.size() / 2048), b.data())) {
        return;
    }
    b.resize(length);
    try {
        b = gunzip_bytes(b);
    }
    catch (const std::exception& ex) {
        ps2_log("[language] %s: %s", table, ex.what());
        return;
    }
    const std::map<std::string, Texture> from = textures(title), to = textures(b);
    int changed = 0;
    for (const char* name : { "TEX_xgtmen00", "TEX_xgtmen01", "TEX_xgtmen02", "TEX_xgtmen04", "TEX_xgtcop00" }) {
        auto f = from.find(name), t = to.find(name);
        if (f != from.end() && t != to.end() && f->second.size == t->second.size && f->second.colours_size == t->second.colours_size) {
            std::copy_n(&title[f->second.at], f->second.size, &b[t->second.at]);
            std::copy_n(&title[f->second.colours_at], f->second.colours_size, &b[t->second.colours_at]);
            changed++;
        }
    }
    if (changed) {
        put_stream(table, b);
    }
}

// The disc images to look at: the ones chosen, then every .iso in the folders.
std::vector<fs::path> disc_images(const std::vector<fs::path>& folders, const std::vector<std::string>& chosen)
{
    std::vector<fs::path> out;
    std::set<std::string> seen;
    auto add = [&](const fs::path& p) {
        std::error_code ec;
        if (seen.insert(fs::absolute(p, ec).lexically_normal().u8string()).second) {
            out.push_back(p);
        }
    };
    for (const std::string& p : chosen) {
        add(fs::u8path(p));
    }
    for (const fs::path& folder : folders) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(folder, ec)) {
            std::string ext = e.path().extension().u8string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".iso") {
                add(e.path());
            }
        }
    }
    return out;
}

// The volumes a pack lacks, from the European ones of these disc images. True when any was found.
bool add_volumes(std::map<std::string, std::vector<uint8_t>>* files, int language, const std::vector<fs::path>& images)
{
    bool added = false;
    for (const fs::path& image : images) {
        IsoImage iso;
        int v = iso.open(image.u8string()) ? volume_of_european_disc(iso.boot_file()) : 0;
        const bool pictures = v == 4 && !has_pictures(*files);
        if (!v || (has_volume(*files, v) && !pictures)) {
            continue;
        }
        try {
            ps2::status_set("Reading " + image.filename().u8string());
            const std::string letter(1, kLetters[language]);
            std::map<std::string, std::vector<uint8_t>> found;
            for (int p = 0; p < kProgramCount; p++) {
                std::string from = p ? "PRG_PR" + letter + "/" + kPrograms[p] + ".PRG" : "HACK.0" + std::to_string(v) + letter;
                found["v" + std::to_string(v) + "/" + kPrograms[p]] = iso.read_file(from);
            }
            if (pictures) {
                read_pictures(iso, language, &found);
            }
            files->insert(found.begin(), found.end());
            added = true;
            ps2_log("[language] %s: Vol. %d's %s text", image.filename().u8string().c_str(), v, kNames[language]);
        }
        catch (const std::exception& ex) {
            ps2_log("[language] %s", ex.what());
        }
    }
    return added;
}

void write_pack(const fs::path& path, const std::map<std::string, std::vector<uint8_t>>& files)
{
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    fs::path part = fs::u8path(path.u8string() + ".part");
    bool ok;
    {
        ps2::ZipWriter zip;
        ok = zip.open(part);
        for (const auto& [name, b] : files) {
            uint32_t crc = 0;
            std::vector<uint8_t> z = ps2::zip_deflate(b, 6, &crc);
            ok = ok && zip.add_deflated(name, z, b.size(), crc);
        }
        ok = ok && zip.finish();
    }
    if (ok) {
        fs::rename(part, path, ec);
    }
    if (!ok || ec) {
        ps2_log("[language] %s couldn't be written: the discs are read again next time", path.u8string().c_str());
        fs::remove(part, ec);
    }
}

// ---- The text ----

// A string, char buffer or line count of the game's, in the order the generator lists them
struct Slot {
    char kind; // s, c, or n (a line count: the next slot's text has that many lines)
    uint8_t* at;
    int count;   // c: the buffer's size
    int literal; // s: which of the table's string literals it is (PcTextTable::lengths)
};

void list_slots(const std::string& type, uint8_t* p, int* literal, std::vector<Slot>* out)
{
    for (const PcTextField& f : text_fields(type)) {
        uint8_t* at = p + f.offset;
        if (f.kind == 'c') {
            out->push_back({ 'c', at, f.count, 0 });
        }
        else if (f.kind == 's') {
            for (int i = 0; i < f.count; i++) {
                out->push_back({ 's', at + i * sizeof(char*), 0, (*literal)++ });
            }
        }
        else if (f.kind == 'i' && f.name && (!std::strcmp(f.name, "line") || !std::strcmp(f.name, "maxLines"))) {
            out->push_back({ 'n', at, 0, 0 });
        }
        else if (f.kind == 't') {
            for (int i = 0; i < f.count; i++) {
                list_slots(f.type, at + i * text_type_size(f.type), literal, out);
            }
        }
    }
}

// Every row's slots; empty for a table without strings.
std::vector<std::vector<Slot>> table_slots(const PcTextTable& t)
{
    std::vector<std::vector<Slot>> rows;
    const std::string type = t.type ? t.type : "";
    const bool record = type.rfind("T:", 0) == 0;
    const size_t size = record ? text_type_size(type.substr(2)) : type == "s" ? sizeof(char*) : 0;
    int literal = 0;
    for (size_t at = 0; size && at + size <= t.bytes; at += size) {
        uint8_t* p = static_cast<uint8_t*>(t.address) + at;
        rows.emplace_back();
        if (record) {
            list_slots(type.substr(2), p, &literal, &rows.back());
        }
        else {
            rows.back().push_back({ 's', p, 0, literal++ });
        }
    }
    return rows;
}

const char* pointer_at(const uint8_t* p)
{
    const char* s;
    std::memcpy(&s, p, sizeof s);
    return s;
}

// A slot's English text, its lines' NULs inside (its closing ones aside)
std::string english(const PcTextTable& t, const Slot& s)
{
    const char* p = pointer_at(s.at);
    if (!p) {
        return {};
    }
    int length = t.lengths && s.literal < t.lengthCount ? t.lengths[s.literal] : -1;
    std::string text = length > 0 ? std::string(p, static_cast<size_t>(length - 1)) : std::string(p);
    while (!text.empty() && !text.back()) {
        text.pop_back();
    }
    return text;
}

struct Translation {
    const char* text = nullptr;
    int lines = -1;
};

struct Change {
    uint8_t* at;
    std::vector<uint8_t> before, after;
};

std::vector<Change> g_changes;
std::vector<std::unique_ptr<std::string>> g_texts; // (the game's tables point into these)
std::array<std::vector<uint8_t>, 2> g_accents;     // the sheets, 12x20 and 8x16
std::array<std::array<short, 128>, 2> g_accent_ofs;
std::map<std::string, const char*, std::less<>> g_words; // the code's short texts (PC_Tr, PC_Text)
std::map<const char*, int> g_lines;                      // how many lines each of g_texts has
int g_language = -1;
bool g_on = false;

const char* word(const char* key)
{
    auto it = g_words.find(std::string_view(key));
    return it == g_words.end() ? nullptr : it->second;
}

int text_lines(const char* text)
{
    auto it = g_lines.find(text);
    return it == g_lines.end() ? 0 : it->second;
}

// The disc's text as the game's font reads it: its own button codes ("?" and a letter) as the
// others, and the "\0" it ends some lines with as that. (%5 and %6, the cancel and the menu button,
// stay: the European game has triangle and circle the other way round, and so its text's are ours.)
std::string convert(const char* p, size_t n)
{
    std::string out;
    for (size_t i = 0; i < n; i++) {
        const uint8_t c = static_cast<uint8_t>(p[i]), d = i + 1 < n ? static_cast<uint8_t>(p[i + 1]) : 0;
        if (c == '%' && d) {
            out += '%';
            out += static_cast<char>(d);
            i++;
        }
        else if (c == '\\' && d == '0') {
            out += '\0';
            i++;
        }
        else if (c == '?' && (d == 0xA9 || d == 0xB0 || d == 0xB6 || d == 0xA6 || d == 0xB9 || d == 0xA2 || d == 0xE7)) {
            out += '%';
            out += d == 0xA9 ? '1' : d == 0xB0 ? '2' : d == 0xB6 ? '3' : d == 0xA6 ? '4' : d == 0xB9 ? '5' : d == 0xA2 ? '6' : '8';
            i++;
        }
        else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

// The texts of one program, each ending where the next begins
class Strings {
public:
    void want(uint32_t address) { m_starts.insert(address); }
    const char* get(const Image& image, uint32_t address, int lines)
    {
        auto known = m_texts.find(address);
        if (known != m_texts.end()) {
            return known->second;
        }
        const uint8_t* p = image.at(address, 1);
        if (!p) {
            return nullptr;
        }
        const size_t room = image.bytes.size() - (address - image.base);
        size_t n = 0;
        for (int l = 0; l < std::max(lines, 1) && n < room; l++, n++) {
            while (n < room && p[n]) {
                n++;
            }
        }
        auto next = m_starts.upper_bound(address);
        if (next != m_starts.end()) {
            n = std::max<size_t>(n, std::min<size_t>(*next - address, 4096));
        }
        n = std::min(n, room);
        // The lines it really has: a text of another table follows at the next 8 bytes, a line at once.
        int real = 1;
        for (size_t i = 0; i + 1 < n; i++) {
            if (!p[i]) {
                if (!p[i + 1] || ((address + i + 1) % 8 == 0 && real >= lines)) {
                    break;
                }
                real++;
            }
        }
        g_texts.push_back(std::make_unique<std::string>(convert(reinterpret_cast<const char*>(p), n) + std::string(4, '\0')));
        g_lines[g_texts.back()->c_str()] = real;
        return m_texts[address] = g_texts.back()->c_str();
    }

private:
    std::set<uint32_t> m_starts;
    std::map<uint32_t, const char*> m_texts;
};

// The fonts' cells: one-bit and thin on the disc, the game's own shaded (0-15) and drawn a little
// higher. An accented letter is the game's own letter under the disc's accent; what has no such
// letter (ß, œ, «) is the disc's, drawn the game's way.
using Glyph = std::array<std::array<uint8_t, 12>, 20>;

size_t glyph_at(int cell, int x, int y, int w, int h)
{
    return static_cast<size_t>((cell >> 4) * h * w * 8 + (cell & 15) * (w / 2) + y * w * 8 + x / 2);
}

Glyph read_glyph(const uint8_t* sheet, int cell, int w, int h)
{
    Glyph g {};
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            g[y][x] = (sheet[glyph_at(cell, x, y, w, h)] >> (x & 1) * 4) & 15;
        }
    }
    return g;
}

struct Box {
    int left = 99, right = -1, top = 99, bottom = -1;
};

// Around the strokes (the game's own letters: without their shade)
Box box_of(const Glyph& g, int w, int h, int least)
{
    Box b;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            if (g[y][x] >= least) {
                b = { std::min(b.left, x), std::max(b.right, x), std::min(b.top, y), std::max(b.bottom, y) };
            }
        }
    }
    return b;
}

// One-bit strokes into a cell as the game's letters are: shaded round their edge
void draw_strokes(const Glyph& strokes, int dx, int dy, int w, int h, Glyph* out)
{
    auto on = [&](int x, int y) { return x - dx >= 0 && x - dx < w && y - dy >= 0 && y - dy < h && strokes[y - dy][x - dx]; };
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const int side = on(x - 1, y) + on(x + 1, y) + on(x, y - 1) + on(x, y + 1);
            const int corner = on(x - 1, y - 1) + on(x + 1, y - 1) + on(x - 1, y + 1) + on(x + 1, y + 1);
            const int level = on(x, y) ? 15 : side >= 2 ? 9 : side || corner ? 4 : 0;
            (*out)[y][x] = static_cast<uint8_t>(std::max<int>((*out)[y][x], level));
        }
    }
}

// The letter under each accent, by its Windows-1252 byte from 0x80 (a space: it has none)
const char kUnder[] = "          S   Z           s   zY"
                      "                                "
                      "AAAAAA CEEEEIIII NOOOOO OUUUUY  "
                      "aaaaaa ceeeeiiii nooooo ouuuuy y";
static_assert(sizeof kUnder == 129);

std::array<std::vector<uint8_t>, 2> g_disc_sheets; // (the European disc's, until the game's own are loaded)

// Where a letter is in the disc's sheets: they leave out 0xA0 and have 0xB0 on in their places; the
// small one has È and É the other way round.
int disc_cell(int c, int sheet)
{
    const int cell = c >= 0xA1 && c < 0xB0 ? c - 0x21 : c - 0x20;
    return sheet && (c == 0xC8 || c == 0xC9) ? cell ^ 1 : cell;
}

bool read_font(const Image& image, const LanguageFont& f)
{
    const uint8_t* large = image.at(f.large, 12 * 20 / 2 * 240);
    const uint8_t* small = image.at(f.small, 8 * 16 / 2 * 240);
    const uint8_t* spacing[2] = { image.at(f.spacing_large, 512), image.at(f.spacing_small, 512) };
    if (!large || !small || !spacing[0] || !spacing[1]) {
        return false;
    }
    g_disc_sheets[0].assign(large, large + 12 * 20 / 2 * 240);
    g_disc_sheets[1].assign(small, small + 8 * 16 / 2 * 240);
    for (int k = 0; k < 2; k++) {
        for (int c = 0x80; c < 0x100; c++) {
            const int cell = disc_cell(c, k);
            g_accent_ofs[k][c - 0x80] = static_cast<short>(spacing[k][cell * 2] | spacing[k][cell * 2 + 1] << 8);
        }
    }
    return true;
}

// The letters past ASCII, once the game's own font is loaded (a mod's too)
void make_accents(int k, const uint8_t* own, const short* own_spacing, int w, int h)
{
    const uint8_t* disc = g_disc_sheets[k].data();
    g_accents[k].assign(static_cast<size_t>(w * h / 2 * 128), 0);
    const Box own_line = box_of(read_glyph(own, 'x' - 0x20, w, h), w, h, 12), disc_line = box_of(read_glyph(disc, 'x' - 0x20, w, h), w, h, 1);
    const int up = disc_line.bottom - own_line.bottom;
    for (int c = 0x80; c < 0x100; c++) {
        const Glyph letter = read_glyph(disc, disc_cell(c, k), w, h);
        const char under = kUnder[c - 0x80];
        Glyph out {};
        if (under == ' ') {
            const Box b = box_of(letter, w, h, 1);
            draw_strokes(letter, b.left == 0 && b.right < w - 1 ? 1 : 0, -std::min(up, std::max(b.top, 0)), w, h, &out);
        }
        else {
            // The accent: what the disc's letter has above its plain one, or below it
            const Glyph plain = read_glyph(disc, under - 0x20, w, h);
            const bool below = c == 0xC7 || c == 0xE7;
            const bool dotless = (c >= 0xEC && c <= 0xEF); // (ì í î ï: the accent in the dot's place)
            const Box p = box_of(plain, w, h, 1);
            Glyph mark {};
            const Box l = box_of(letter, w, h, 1);
            // (a capital the disc drew lower to make room: its own rows, not the plain one's)
            const int rows = p.bottom - p.top + 1, body_bottom = below ? p.bottom : l.bottom;
            int top = body_bottom - rows + 1;
            if (dotless) {
                const Glyph n = read_glyph(disc, 'n' - 0x20, w, h);
                top = box_of(n, w, h, 1).top;
            }
            for (int y = 0; y < h; y++) {
                if (below ? y > p.bottom : y < top) {
                    mark[y] = letter[y];
                }
            }
            out = read_glyph(own, under - 0x20, w, h);
            const Box o = box_of(out, w, h, 12), m = box_of(mark, w, h, 1);
            if (dotless) { // (the game's own dot away)
                const int x_top = box_of(read_glyph(own, 'n' - 0x20, w, h), w, h, 12).top;
                for (int y = 0; y < x_top - 1; y++) {
                    out[y].fill(0);
                }
            }
            if (m.bottom >= 0) {
                const int own_top = dotless ? box_of(read_glyph(own, 'n' - 0x20, w, h), w, h, 12).top : o.top;
                int dy = below ? o.bottom + 1 - m.top : own_top - 2 - m.bottom;
                dy = std::max(dy, -m.top); // (inside the cell)
                const int dx = (o.left + o.right + 1) / 2 - (m.left + m.right + 1) / 2;
                draw_strokes(mark, dx, dy, w, h, &out);
            }
            g_accent_ofs[k][c - 0x80] = own_spacing[under - 0x20];
        }
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                g_accents[k][glyph_at(c - 0x80, x, y, w, h)] |= static_cast<uint8_t>(out[y][x] << (x & 1) * 4);
            }
        }
    }
}

template <class T>
void change(uint8_t* at, T now)
{
    Change c { at, std::vector<uint8_t>(at, at + sizeof now), std::vector<uint8_t>(sizeof now) };
    std::memcpy(c.after.data(), &now, sizeof now);
    if (c.before != c.after) {
        g_changes.push_back(std::move(c));
    }
}

} // namespace

int language_index(const std::string& name)
{
    for (int l = 0; l < kLanguages; l++) {
        if (name == kNames[l]) {
            return l;
        }
    }
    return -1;
}

bool language_on()
{
    return g_on;
}

int european_volume_of(const std::string& boot)
{
    return volume_of_european_disc(boot);
}

std::array<bool, 4> language_pack_volumes(const fs::path& pack)
{
    std::map<std::string, std::vector<uint8_t>> names; // (only its files' names)
    std::error_code ec;
    ps2::ZipReader zip;
    if (fs::exists(pack, ec) && zip.open(pack)) {
        for (const auto& e : zip.entries()) {
            names[e.name];
        }
    }
    std::array<bool, 4> have;
    for (int v = 0; v < 4; v++) {
        have[v] = has_volume(names, v + 1);
    }
    return have;
}

std::array<std::string, 4> language_find_discs(const std::vector<fs::path>& folders, const std::vector<std::string>& chosen)
{
    std::array<std::string, 4> found;
    for (const fs::path& image : disc_images(folders, chosen)) {
        IsoImage iso;
        int v = iso.open(image.u8string()) ? volume_of_european_disc(iso.boot_file()) : 0;
        if (v && found[v - 1].empty()) {
            found[v - 1] = image.u8string();
        }
    }
    return found;
}

bool language_load(const std::string& name, const fs::path& pack, const std::vector<fs::path>& folders, const std::vector<std::string>& chosen, std::string* why)
{
    ps2::HostAllocScope host_alloc;
    const int language = language_index(name);
    if (language < 0) {
        *why = "\"" + name + "\" isn't one of the languages: french, german, italian, spanish.";
        return false;
    }
    std::map<std::string, std::vector<uint8_t>> files = read_pack(pack, false);
    bool complete = has_pictures(files);
    for (int v = 1; v <= 4; v++) {
        complete = complete && has_volume(files, v);
    }
    if (!complete) {
        files = read_pack(pack, true);
        if (add_volumes(&files, language, disc_images(folders, chosen))) {
            write_pack(pack, files);
        }
    }
    const bool pictures = has_pictures(files);
    Image images[5][kProgramCount];
    bool have[5] = {};
    std::string missing;
    for (int v = 1; v <= 4; v++) {
        have[v] = has_volume(files, v);
        for (int p = 0; have[v] && p < kProgramCount; p++) {
            have[v] = load_image(files["v" + std::to_string(v) + "/" + kPrograms[p]], p == 0, &images[v][p]);
        }
        if (!have[v]) {
            missing += (missing.empty() ? "" : ", ") + std::to_string(v);
        }
    }
    if (pictures) {
        g_scene = std::move(files[kLanguageScene.path]);
        for (int v = 0; v < 4; v++) {
            g_titles[v] = std::move(files["DATA/demo/TITLE" + std::to_string(v + 1) + ".CCS"]);
        }
    }
    files.clear();
    if (!have[4]) {
        *why = "The European disc image of .hack//QUARANTINE (Vol. 4) is needed for this language: most of its text is there. Put it, and those of the other volumes, in the game's folder or beside your other disc images.";
        return false;
    }
    if (!missing.empty()) {
        ps2_log("[language] without the European disc of Vol. %s: that volume's own story stays in English", missing.c_str());
    }
    if (!read_font(images[4][0], kLanguageFonts[3][language])) {
        *why = "The European disc's font couldn't be read.";
        return false;
    }

    std::map<std::pair<std::string, std::string>, const PcTextTable*> tables;
    text_tables([&](const std::string& unit, const PcTextTable& t) { tables[{ unit, t.name }] = &t; });

    // Where the disc's text is, first: each string runs to the next one
    Strings strings[5][kProgramCount];
    struct Row {
        const uint8_t* disc;
        std::vector<Slot> slots;
    };
    struct Work {
        const LanguageTable* from;
        const PcTextTable* table;
        std::vector<Row> rows;
    };
    std::vector<Work> work;
    // (a string may be in the main program though its neighbours aren't: the overlay starts above it)
    auto program_of = [&](const LanguageTable& t, uint32_t address) { return images[t.volume][0].at(address, 1) ? 0 : t.strings; };
    std::set<std::string> units;
    for (const LanguageTable& t : kLanguageTables) {
        units.insert(t.unit);
        auto it = tables.find({ t.unit, t.name });
        if (!have[t.volume] || it == tables.end() || !t.address[language]) { // (0: that language words it its own way)
            continue;
        }
        const LanguageRow& type = kLanguageRowTypes[t.type];
        const uint8_t* disc = images[t.volume][t.program].at(t.address[language], static_cast<size_t>(type.size) * t.rows);
        Work w { &t, it->second, {} };
        std::vector<std::vector<Slot>> rows = table_slots(*it->second);
        const short* map = t.map >= 0 ? &kLanguageRows[t.map] : nullptr;
        if (!disc || rows.size() != static_cast<size_t>(map ? map[0] : t.rows) || rows.empty() || rows[0].size() != static_cast<size_t>(type.slots)) {
            ps2_log("[language] %s/%s isn't the table language_tables.inc was made for (tools/gen_language_tables.py): left in English", t.unit, t.name);
            continue;
        }
        for (size_t i = 0; i < rows.size(); i++) {
            const int r = map ? map[i + 1] : static_cast<int>(i);
            w.rows.push_back({ r < 0 ? nullptr : disc + r * type.size, std::move(rows[i]) });
            for (size_t k = 0; r >= 0 && k < w.rows.back().slots.size(); k++) {
                if (w.rows.back().slots[k].kind == 's' && type.at[k] >= 0) {
                    uint32_t a = le32(w.rows.back().disc + type.at[k]);
                    strings[t.volume][program_of(t, a)].want(a);
                }
            }
        }
        work.push_back(std::move(w));
    }

    // Each table's text; what English it stands for, for the rows the discs haven't
    std::map<std::string, std::map<std::string, Translation>> by_unit;
    std::map<std::string, Translation> anywhere;
    std::set<uint8_t*> done;
    size_t texts = 0;
    for (const Work& w : work) {
        const LanguageTable& t = *w.from;
        const LanguageRow& type = kLanguageRowTypes[t.type];
        for (const Row& row : w.rows) {
            int lines = -1;
            uint8_t* lines_at = nullptr;
            for (size_t k = 0; k < row.slots.size(); k++) {
                const Slot& s = row.slots[k];
                if (type.at[k] < 0) {
                    done.insert(s.at); // (a file's name)
                    continue;
                }
                if (!row.disc) {
                    continue;
                }
                const uint8_t* from = row.disc + type.at[k];
                if (s.kind == 'n') {
                    lines = static_cast<int>(le32(from));
                    lines_at = s.at;
                    continue;
                }
                if (s.kind == 'c') {
                    std::string text = convert(reinterpret_cast<const char*>(from), strnlen(reinterpret_cast<const char*>(from), static_cast<size_t>(s.count)));
                    text.resize(static_cast<size_t>(s.count));
                    text.back() = 0;
                    g_changes.push_back({ s.at, std::vector<uint8_t>(s.at, s.at + s.count), std::vector<uint8_t>(text.begin(), text.end()) });
                    continue;
                }
                const std::string ours = english(*w.table, s);
                const uint32_t a = le32(from);
                if (a && !ours.empty()) {
                    int count = std::max(lines, 1);
                    if (w.table->lengths && s.literal < w.table->lengthCount && w.table->lengths[s.literal] > 0) {
                        const char* p = pointer_at(s.at);
                        count = std::max<int>(count, static_cast<int>(std::count(p, p + w.table->lengths[s.literal], '\0')));
                    }
                    const int program = program_of(t, a);
                    Translation found { strings[t.volume][program].get(images[t.volume][program], a, count), lines };
                    if (found.text && (*found.text || found.text[1])) {
                        change(s.at, found.text);
                        if (lines_at) {
                            change(lines_at, static_cast<int32_t>(lines));
                        }
                        done.insert(s.at);
                        by_unit[t.unit].emplace(ours, found);
                        anywhere.emplace(ours, found);
                        texts++;
                    }
                }
                lines = -1;
                lines_at = nullptr;
            }
        }
    }
    size_t same = 0;
    for (const auto& [key, table] : tables) {
        if (!units.count(key.first)) {
            continue;
        }
        for (const std::vector<Slot>& row : table_slots(*table)) {
            for (size_t k = 0; k < row.size(); k++) {
                if (row[k].kind != 's' || done.count(row[k].at)) {
                    continue;
                }
                const std::string ours = english(*table, row[k]);
                if (ours.size() < 2) {
                    continue;
                }
                const auto& mine = by_unit[key.first];
                auto it = mine.find(ours);
                if (it == mine.end() && (it = anywhere.find(ours)) == anywhere.end()) {
                    continue;
                }
                const bool counted = k > 0 && row[k - 1].kind == 'n';
                if (counted && it->second.lines < 0) {
                    continue;
                }
                change(row[k].at, it->second.text);
                if (counted) {
                    change(row[k - 1].at, static_cast<int32_t>(it->second.lines));
                }
                same++;
            }
        }
    }
    for (const LanguageWord& w : kLanguageWords) {
        const uint8_t* p = have[w.volume] && w.address[language] ? images[w.volume][w.program[language]].at(w.address[language], w.length[language]) : nullptr;
        if (p) {
            g_texts.push_back(std::make_unique<std::string>(convert(reinterpret_cast<const char*>(p), w.length[language]) + std::string(4, '\0')));
            g_words[w.key] = g_texts.back()->c_str();
        }
    }
    g_language = language;
    g_on = true;
    ps2_log("[language] %s: %zu texts from the European discs, %zu more the same as those", name.c_str(), texts, same);
    if (pictures) { // (over the base, under the mods)
        PC_Executable_Assets().Pictures = ps2::cdvd_mount_archive(pack) ? language + 1 : 0;
        put_stream("str_str0001E_31A6D0", g_scene);
        static const char* const kTitles[4][2] = { { "str_title1E_31A650", "str_title1E_31A690" }, { "str_title2E_31AC90", "str_title2E_31ACD0" },
            { "str_title3E_31B550", "str_title3E_31B590" }, { "str_title4E_31BD00", "str_title4E_31BD40" } };
        for (int v = 0; v < 4; v++) {
            put_title(kTitles[v][0], g_titles[v]);
            put_title(kTitles[v][1], g_titles[v]);
        }
    }
    else {
        ps2_log("[language] %s has no pictures: the words in them stay in English until the Quarantine disc is there again", pack.filename().u8string().c_str());
    }
    return true;
}

void language_apply()
{
    if (!g_on) {
        return;
    }
    size_t kept = 0;
    for (const Change& c : g_changes) {
        if (!std::memcmp(c.at, c.before.data(), c.before.size())) {
            std::memcpy(c.at, c.after.data(), c.after.size());
        }
        else {
            kept++;
        }
    }
    if (kept) {
        ps2_log("[language] %zu texts are a mod's: left as the mod has them", kept);
    }
    g_changes.clear();
    ExecutableAssets& a = PC_Executable_Assets();
    a.Language = g_language + 1;
    a.TextLines = text_lines;
    a.Word = word;
}

void language_fonts(const short* spacing_large, const short* spacing_small)
{
    if (!g_on) {
        return;
    }
    ExecutableAssets& a = PC_Executable_Assets();
    make_accents(0, a.Font12x20, spacing_large, 12, 20);
    make_accents(1, a.Font8x16, spacing_small, 8, 16);
    std::copy(g_accents[0].begin(), g_accents[0].end(), a.Accents12x20);
    std::copy(g_accents[1].begin(), g_accents[1].end(), a.Accents8x16);
    std::copy(g_accent_ofs[0].begin(), g_accent_ofs[0].end(), a.AccentsOfsL);
    std::copy(g_accent_ofs[1].begin(), g_accent_ofs[1].end(), a.AccentsOfsS);
    a.HasAccents = true;
}

void language_japanese_scenes()
{
    ps2::HostAllocScope host_alloc;
    put_stream("jpV1_str0001Tbl", g_scene);
    put_title("jpV1_strTitle1_1Tbl", g_titles[0]);
    put_title("jpV1_strTitle1_2Tbl", g_titles[0]);
    put_title("jpV2_strTitle2_1Tbl", g_titles[1]);
    put_title("jpV2_strTitle2_2Tbl", g_titles[1]);
}

} // namespace assets
