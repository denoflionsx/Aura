// See language.h.
#include "assets/language.h"

#include "assets/iso.h"
#include "pc_exec_assets.h"
#include "pc_text.h"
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

std::map<std::string, std::vector<uint8_t>> read_pack(const fs::path& path)
{
    std::map<std::string, std::vector<uint8_t>> files;
    std::error_code ec;
    ps2::ZipReader zip;
    if (!fs::exists(path, ec) || !zip.open(path)) {
        return files;
    }
    for (const auto& e : zip.entries()) {
        std::vector<uint8_t> b;
        if (zip.extract(e, &b)) {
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

// The volumes a pack lacks, from the European disc images in the folders. True when any was found.
bool add_volumes(std::map<std::string, std::vector<uint8_t>>* files, int language, const std::vector<fs::path>& folders)
{
    bool added = false;
    std::set<std::string> seen;
    for (const fs::path& folder : folders) {
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(folder, ec)) {
            std::string ext = e.path().extension().u8string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext != ".iso" || !seen.insert(fs::absolute(e.path(), ec).lexically_normal().u8string()).second) {
                continue;
            }
            IsoImage iso;
            int v = iso.open(e.path().u8string()) ? volume_of_european_disc(iso.boot_file()) : 0;
            if (!v || has_volume(*files, v)) {
                continue;
            }
            try {
                ps2::status_set("Reading " + e.path().filename().u8string());
                const std::string letter(1, kLetters[language]);
                std::map<std::string, std::vector<uint8_t>> found;
                for (int p = 0; p < kProgramCount; p++) {
                    std::string from = p ? "PRG_PR" + letter + "/" + kPrograms[p] + ".PRG" : "HACK.0" + std::to_string(v) + letter;
                    found["v" + std::to_string(v) + "/" + kPrograms[p]] = iso.read_file(from);
                }
                files->insert(found.begin(), found.end());
                added = true;
                ps2_log("[language] %s: Vol. %d's %s text", e.path().filename().u8string().c_str(), v, kNames[language]);
            }
            catch (const std::exception& ex) {
                ps2_log("[language] %s", ex.what());
            }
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

bool language_load(const std::string& name, const fs::path& pack, const std::vector<fs::path>& folders, std::string* why)
{
    ps2::HostAllocScope host_alloc;
    const int language = language_index(name);
    if (language < 0) {
        *why = "\"" + name + "\" isn't one of the languages: french, german, italian, spanish.";
        return false;
    }
    std::map<std::string, std::vector<uint8_t>> files = read_pack(pack);
    bool complete = true;
    for (int v = 1; v <= 4; v++) {
        complete = complete && has_volume(files, v);
    }
    if (!complete && add_volumes(&files, language, folders)) {
        write_pack(pack, files);
    }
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

} // namespace assets
