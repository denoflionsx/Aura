// The executable's and overlays' text and parameter tables as TEXT/<unit>.json (the decomp's
// tools/assets/text.py and table_units.py): messages, mail, board posts, string arrays, parameter
// records and mixed tables, read by symbol from the disc's executable and DATA/*.PRG, their
// Shift-JIS decoded as Python's cp932 codec does (cp932.inc, generated from it), each string's
// trailing padding worked out as the tool does so packing can reproduce the layout.
#include "assets/ccs.h"
#include "assets/elf.h"
#include "assets/json.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <algorithm>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;

namespace assets {

namespace {

#include "assets/cp932.inc"

using Bytes = std::vector<uint8_t>;
using Str = std::string; // raw bytes (Shift-JIS) or UTF-8, as noted

uint32_t u32(const Bytes& d, size_t at)
{
    if (at + 4 > d.size()) {
        throw std::runtime_error("read past the end");
    }
    return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | static_cast<uint32_t>(d[at + 3]) << 24);
}
int32_t s32(const Bytes& d, size_t at)
{
    return static_cast<int32_t>(u32(d, at));
}
int16_t s16(const Bytes& d, size_t at)
{
    if (at + 2 > d.size()) {
        throw std::runtime_error("read past the end");
    }
    return static_cast<int16_t>(d[at] | d[at + 1] << 8);
}

void put_utf8(std::string& o, uint32_t cp)
{
    if (cp < 0x80) {
        o += static_cast<char>(cp);
    }
    else if (cp < 0x800) {
        o += static_cast<char>(0xC0 | cp >> 6);
        o += static_cast<char>(0x80 | (cp & 0x3F));
    }
    else {
        o += static_cast<char>(0xE0 | cp >> 12);
        o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        o += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// text.decode: Shift-JIS to UTF-8; bytes that don't decode (or don't encode back) as «XX» / «XXXX».
std::string decode(const Str& raw)
{
    std::string out;
    size_t i = 0;
    auto lead = [](uint8_t b) { return (b >= 0x81 && b <= 0x9F) || (b >= 0xE0 && b <= 0xFC); };
    while (i < raw.size()) {
        uint8_t b = static_cast<uint8_t>(raw[i]);
        size_t width = lead(b) && i + 1 < raw.size() ? 2 : 1;
        int cp = -1;
        if (width == 1) {
            cp = kCp932Single[b];
        }
        else {
            int index = (b <= 0x9F ? b - 0x81 : b - 0xE0 + 31) * 256 + static_cast<uint8_t>(raw[i + 1]);
            cp = kCp932Pair[index] ? kCp932Pair[index] : -1;
        }
        if (cp >= 0) {
            put_utf8(out, static_cast<uint32_t>(cp));
        }
        else {
            char buf[16];
            if (width == 1) {
                std::snprintf(buf, sizeof buf, "\xC2\xAB%02X\xC2\xBB", b);
            }
            else {
                std::snprintf(buf, sizeof buf, "\xC2\xAB%02X%02X\xC2\xBB", b, static_cast<uint8_t>(raw[i + 1]));
            }
            out += buf;
        }
        i += width;
    }
    return out;
}

size_t alignment(size_t size)
{
    return size >= 16 ? 16 : 8;
}

size_t ceil_to(size_t v, size_t a)
{
    return (v + a - 1) / a * a;
}

// Literals: string literals by retail address, the size each takes, and what grows with padding.
class Literals {
public:
    void add(uint32_t address, size_t size, std::function<void(size_t)> holder = nullptr)
    {
        auto it = m_entries.find(address);
        if (it == m_entries.end()) {
            it = m_entries.emplace(address, Entry { address, size, {} }).first;
        }
        if (holder) {
            it->second.holders.push_back(std::move(holder));
        }
    }

    // end: (the next object's address, its alignment), or none.
    void place(std::optional<std::pair<size_t, size_t>> end = std::nullopt)
    {
        std::vector<Entry*> ordered;
        for (auto& [a, e] : m_entries) {
            ordered.push_back(&e);
        }
        size_t n = ordered.size();
        std::vector<std::vector<size_t>> feasible(n);
        for (size_t index = n; index-- > 0;) {
            const Entry& e = *ordered[index];
            bool last = index + 1 == n;
            size_t limit = last ? (end ? end->first : e.address + e.size) : ordered[index + 1]->address;
            std::vector<size_t> sizes;
            if (!e.holders.empty()) {
                for (size_t s = e.size; s + e.address <= limit; s++) {
                    sizes.push_back(s);
                }
            }
            else {
                sizes.push_back(e.size);
            }
            for (size_t total : sizes) {
                if (e.address % alignment(total)) {
                    continue;
                }
                bool ok;
                if (last) {
                    ok = !end || ceil_to(e.address + total, end->second) == end->first;
                }
                else {
                    ok = false;
                    for (size_t t : feasible[index + 1]) {
                        if (ceil_to(e.address + total, alignment(t)) == ordered[index + 1]->address) {
                            ok = true;
                            break;
                        }
                    }
                }
                if (ok) {
                    feasible[index].push_back(total);
                }
            }
            if (feasible[index].empty()) {
                throw std::runtime_error("cannot place a string");
            }
        }
        std::optional<std::pair<size_t, size_t>> previous;
        for (size_t index = 0; index < n; index++) {
            Entry& e = *ordered[index];
            std::vector<size_t> options = feasible[index];
            if (previous) {
                std::vector<size_t> kept;
                for (size_t t : options) {
                    if (ceil_to(previous->first + previous->second, alignment(t)) == e.address) {
                        kept.push_back(t);
                    }
                }
                options = kept;
            }
            if (options.empty()) {
                throw std::runtime_error("cannot place a string");
            }
            size_t total = *std::min_element(options.begin(), options.end());
            for (auto& h : e.holders) {
                h(total - e.size);
            }
            previous = std::make_pair(e.address, total);
        }
    }

private:
    struct Entry {
        size_t address, size;
        std::vector<std::function<void(size_t)>> holders;
    };
    std::map<size_t, Entry> m_entries;
};

std::vector<Str> read_lines(const ElfMemory& memory, uint32_t address, int count)
{
    Bytes data = memory.read(address, 4096);
    std::vector<Str> lines;
    size_t position = 0;
    for (int i = 0; i < count; i++) {
        auto end = std::find(data.begin() + static_cast<long>(position), data.end(), 0);
        if (end == data.end()) {
            throw std::runtime_error("an unterminated string");
        }
        lines.emplace_back(data.begin() + static_cast<long>(position), end);
        position = static_cast<size_t>(end - data.begin()) + 1;
    }
    return lines;
}

Json strings_json(const std::vector<Str>& lines)
{
    Json a = Json::array();
    for (const Str& l : lines) {
        a.push(decode(l));
    }
    return a;
}

using JsonPtr = std::shared_ptr<Json>;

// Builds a Json from shared pieces once their padding is known.
Json realize(const Json& j)
{
    return j;
}

// ---- Units ----

struct MessageUnit {
    const char* first;
    const char* after;
    int pointers; // 0 none, 1 detect, 2 by prefix
    const char* prefix;
};

struct StringUnit {
    std::vector<std::pair<const char*, const char*>> ranges;
    std::map<std::string, std::pair<int, int>> shapes;
    std::set<std::string> scalars;
};

struct F {
    std::string name; // empty: padding
    std::string kind; // s i c h f p z b xN aN; empty: nested
    int count = 0;    // > 0: an array of `kind`
    std::vector<F> sub;
};

F fs_(std::string name, std::string kind) { return F { std::move(name), std::move(kind), 0, {} }; }
F fa(std::string name, std::string kind, int n) { return F { std::move(name), std::move(kind), n, {} }; }
F fn(std::string name, std::vector<F> sub) { return F { std::move(name), "", 0, std::move(sub) }; }

std::vector<F> hfields(const std::string& names)
{
    std::vector<F> out;
    size_t p = 0;
    while (p < names.size()) {
        size_t q = names.find(' ', p);
        out.push_back(fs_(names.substr(p, q - p), "h"));
        p = q == std::string::npos ? names.size() : q + 1;
    }
    return out;
}

std::vector<F> elm_fields()
{
    return { fn("battleAbility", hfields("pAtk pDef pHit pEva mAtk mDef mHit mEva")), fn("attribute", hfields("soil water fire wind thunder dark")),
        fn("tolerance", { fs_("spirit", "h"), fs_("body", "h") }) };
}
std::vector<F> beff_fields()
{
    return hfields("drainHP drainSP critical dying invincible");
}
std::vector<F> equipment_fields()
{
    return { fs_("name", "s"), fs_("ccsname", "s"), fs_("auraSW", "h"), fn("elm", elm_fields()), fn("beff", beff_fields()), fs_("code", "c"),
        fs_("level", "h"), fa("skillID", "h", 3), fs_("price", "i"), fs_("str", "s") };
}
std::vector<F> char_base_fields()
{
    return { fs_("name", "s"), fs_("ccsname", "s"), fs_("type", "i"), fs_("id", "h"), fs_("level", "h"), fs_("exp", "h"), fs_("", "x2"),
        fs_("gold", "i"), fs_("height", "f"), fs_("width", "f"), fs_("msg", "p") };
}
std::vector<F> boss_fields()
{
    return { fn("base", char_base_fields()), fs_("maxHP", "h"), fs_("maxSP", "h"), fn("elm", elm_fields()), fn("beff", beff_fields()),
        fs_("maxPP", "h"), fs_("pDefPP", "h"), fs_("mDefPP", "h"), fa("item", "i", 3), fs_("Exdefense", "h"), fs_("", "x2") };
}
std::vector<F> entry_fields()
{
    return { fs_("exist", "i"), fs_("func", "p"), fs_("esize", "i"), fs_("ep", "p"), fs_("ccsc", "p"), fs_("ccsc2", "p"), fs_("anm", "p"),
        fs_("", "z"), fs_("clut", "a30"), fs_("", "x2"), fn("fileList", { fs_("category", "i"), fs_("name", "s") }) };
}
std::vector<F> skill_fields()
{
    return { fs_("name", "s"), fs_("filename", "s"), fs_("atk", "h"), fs_("hit", "h"), fn("attribute", hfields("soil water fire wind thunder dark")),
        fs_("condition", "i"), fs_("triggerRange", "f"), fs_("targetRange", "f"), fs_("targetType", "i"), fs_("cost", "i"), fs_("type", "i"),
        fs_("level", "h"), fs_("dmgRate", "h"), fs_("str", "s") };
}

struct ParamTable {
    std::string table;
    std::vector<F> fields;
};

struct ParamUnit {
    std::vector<ParamTable> tables;
    bool literal_boundary = true;
};

std::vector<F> schema(const std::string& cls)
{
    if (cls == "int") {
        return { fs_("value", "i") };
    }
    if (cls == "char*") {
        return { fs_("value", "s") };
    }
    if (cls == "ccMsgData") {
        return { fs_("emode", "i"), fs_("chain", "p"), fa("str", "s", 4) };
    }
    if (cls == "BOOKITEMDATA") {
        return { fs_("category", "i"), fs_("item", "i") };
    }
    if (cls == "BOOKITEM") {
        return { fs_("cnt", "i"), fs_("category", "i"), fs_("item", "i") };
    }
    if (cls == "WORDPARAM") {
        std::vector<F> f = { fs_("word", "s") };
        for (const char* n : { "ID", "pri", "fieldType", "dungeonSize", "weather", "ground", "object", "areaLevel", "enemyOfs", "itemOfs", "circleOfs" }) {
            f.push_back(fs_(n, "i"));
        }
        return f;
    }
    if (cls == "DUNGEON_INFO") {
        return { fs_("levelMax", "i"), fs_("roomMax", "i") };
    }
    if (cls == "EVENTAREA_INFO") {
        std::vector<F> f = { fs_("code", "i"), fs_("wordA", "s"), fs_("wordB", "s"), fs_("wordC", "s") };
        for (const char* n : { "server", "circle", "enemy", "item", "model", "flag", "type", "bgnum", "dungeonNum" }) {
            f.push_back(fs_(n, "i"));
        }
        f.push_back(fa("protect", "i", 8));
        return f;
    }
    if (cls == "EVENTAREACCS") {
        return { fs_("code", "i"), fs_("ccsname", "s") };
    }
    if (cls == "FIELD_INFO") {
        return { fs_("ccsname", "s"), fs_("backname", "s"), fs_("bgmax", "b"), fs_("", "x3") };
    }
    throw std::runtime_error("no schema " + cls);
}

struct Decl {
    std::string name, cls;
    int count; // -1: a single value
};

// table_units.BOOK and WORLD (declaration order matters for the literal pool).
std::vector<Decl> book_decls()
{
    std::vector<Decl> d;
    int counts[8] = { 6, 9, 6, 3, 3, 9, 9, 3 };
    for (int i = 0; i < 8; i++) {
        char n[32];
        std::snprintf(n, sizeof n, "book%02dCountLimit", i + 1);
        d.push_back({ n, "int", counts[i] });
    }
    const char* strings1[] = { "bookTitle1", "bookAreaMsg", "bookTimeMsg", "bookCnt3", "bookTitle2", "bookMagicCircleMsg", "bookMagicCircleAllOpenMsg",
        "bookMagicCircleAllOpenMsg2", "bookTitle3", "bookCharList", "bookTradeTotal", "bookCharMsg0", "bookCharMsg1", "bookTradeMsg0", "bookTradeMsg1",
        "bookTradeMsg2", "bookTradeMsg3", "bookOnLine", "bookTradeItem", "bookCharMsg2", "bookBackMsg", "bookTitle4", "bookEnemyList", "bookEnemyListMsg0",
        "bookEnemyListMsg1", "bookEnemyListMsg2", "bookEnemySlainMsg0", "bookEnemySlainMsg1", "bookEnemyName", "bookEnemyData", "bookEnemyLevel", "bookEnemyHP",
        "bookEnemySP", "bookEnemySKILL", "bookEnemyItem", "bookNothing", "bookEnemyWeak0", "bookEnemyWeak1", "bookEnemyWeak2", "bookEnemyEncountMsg0" };
    for (const char* n : strings1) {
        d.push_back({ n, "char*", -1 });
    }
    d.push_back({ "bookServer", "char*", 5 });
    const char* strings2[] = { "bookTitle5", "bookPresentTotal", "bookPresentTotal2", "bookPresent2", "bookPlayTime", "bookTime", "bookFriendly",
        "bookFriendly1", "bookGP", "bookTitle6", "bookBoxOpen", "bookBreakCnt", "bookIdolCnt", "bookTitle7", "bookFountain", "bookMush", "bookGranpa",
        "bookSymbl", "bookEncountMsg", "bookEncountMsg2", "bookTitle8", "bookPuchiList", "bookPuchiFoodList", "bookPuchiName", "bookPuchiCnt",
        "puchiFoodTotal", "bookPuchiNum", "puchiFoodTotal2", "bookPuchiFood", "bookPuchiFoodNum", "bookCnt0", "bookCnt1", "bookCnt2" };
    for (const char* n : strings2) {
        d.push_back({ n, "char*", -1 });
    }
    d.push_back({ "countStopMsg", "char*", 3 });
    d.push_back({ "BookCounterStopHelpMsg", "ccMsgData", -1 });
    for (const char* n : { "hiddenName", "bookItemAddMsg", "bookWallPaperAdd", "bookBgmAdd", "bookMovieAdd", "bookMovieNotice" }) {
        d.push_back({ n, "char*", -1 });
    }
    const char* msgs[] = { "BookHelp10", "BookHelp11", "BookHelp20", "BookHelp21", "BookHelp22", "BookHelp50", "BookHelp60", "BookHelp61", "BookHelp62",
        "BookHelp70", "BookHelp71", "BookHelp72", "BookHelp80", "BookHelp81", "BookHelp82", "BookItemMsg1", "BookItemMsg10", "BookItemMsg11",
        "BookItemMsg2", "BookItemMsg20", "BookItemMsg21", "BookItemMsg22", "BookItemMsg3", "BookItemMsg30", "BookItemMsg31", "BookItemMsg30_comp",
        "BookItemMsg31_comp", "BookItemMsg4", "BookItemMsg40", "BookItemMsg40_comp", "BookItemMsg5", "BookItemMsg50", "BookItemMsg6", "BookItemMsg60",
        "BookItemMsg61", "BookItemMsg62", "BookItemMsg7", "BookItemMsg70", "BookItemMsg71", "BookItemMsg72", "BookItemMsg8", "BookItemMsg80",
        "BookItemMsg81", "BookItemMsg81_comp" };
    for (const char* n : msgs) {
        d.push_back({ n, "ccMsgData", -1 });
    }
    d.push_back({ "bookItemList", "BOOKITEMDATA", 189 });
    d.push_back({ "BookOfs", "int", 24 });
    const std::pair<const char*, int> items[] = { { "Book10Item", 22 }, { "Book11Item", 12 }, { "Book20Item", 21 }, { "Book21Item", 9 }, { "Book22Item", 9 },
        { "Book30Item", 7 }, { "Book32Item", 2 }, { "Book31Item", 12 }, { "Book33Item", 2 }, { "Book40Item", 8 }, { "Book41Item", 2 }, { "Book50Item", 10 },
        { "Book60Item", 16 }, { "Book61Item", 16 }, { "Book62Item", 10 }, { "Book70Item", 11 }, { "Book71Item", 11 }, { "Book72Item", 16 },
        { "Book80Item", 2 }, { "Book81Item", 11 }, { "Book82Item", 2 } };
    for (const auto& [n, c] : items) {
        d.push_back({ n, "BOOKITEM", c });
    }
    d.push_back({ "BookHelp30", "ccMsgData", -1 });
    d.push_back({ "BookHelp40", "ccMsgData", -1 });
    return d;
}

std::vector<Decl> world_decls()
{
    std::vector<Decl> d;
    const std::pair<const char*, int> words[] = { { "word_a1", 29 }, { "word_b1", 28 }, { "word_c1", 28 }, { "word_a2", 25 }, { "word_b2", 25 },
        { "word_c2", 26 }, { "word_a3", 22 }, { "word_b3", 24 }, { "word_c3", 23 }, { "word_a4", 24 }, { "word_b4", 26 }, { "word_c4", 25 } };
    for (const auto& [n, c] : words) {
        d.push_back({ n, "WORDPARAM", c });
    }
    d.push_back({ "dungeonData", "DUNGEON_INFO", 11 });
    d.push_back({ "eventAreaInfo", "EVENTAREA_INFO", 126 });
    d.push_back({ "eventAreaCCS", "EVENTAREACCS", 20 });
    d.push_back({ "FIELDINFO", "FIELD_INFO", 11 });
    d.push_back({ "FIELDINFO2", "FIELD_INFO", 11 });
    d.push_back({ "DungeonName", "char*", 20 });
    d.push_back({ "DungeonName2", "char*", 20 });
    d.push_back({ "TownCCS", "char*", 5 });
    d.push_back({ "TownDCCS", "char*", 5 });
    d.push_back({ "tobjName", "char*", 5 });
    return d;
}

// ---- Readers ----

Json unpack_messages(const Elf& elf, const ElfMemory& memory, const MessageUnit& unit)
{
    uint32_t start = elf.symbol(unit.first).value, end = elf.symbol(unit.after).value;
    std::vector<const ElfSymbol*> entries;
    for (const ElfSymbol& s : elf.objects()) {
        if (s.value >= start && s.value < end && s.size) {
            entries.push_back(&s);
        }
    }
    std::map<uint32_t, std::string> names;
    for (const ElfSymbol* e : entries) {
        names[e->value] = e->name;
    }
    Literals literals;
    std::vector<std::pair<std::string, JsonPtr>> tables;
    std::deque<JsonPtr> rows_keep;
    for (const ElfSymbol* e : entries) {
        Bytes raw = memory.read(e->value, e->size);
        bool pointer_table = false;
        if (unit.pointers == 1) {
            pointer_table = raw.size() % 4 == 0;
            for (size_t i = 0; pointer_table && i < raw.size(); i += 4) {
                uint32_t w = u32(raw, i);
                pointer_table = w == 0 || names.count(w);
            }
        }
        else if (unit.pointers == 2) {
            pointer_table = e->name.rfind(unit.prefix, 0) == 0;
        }
        if (pointer_table) {
            Json pj = Json::array();
            for (size_t i = 0; i + 4 <= raw.size(); i += 4) {
                uint32_t p = u32(raw, i);
                pj.push(p ? Json(names.at(p)) : Json());
            }
            auto t = std::make_shared<Json>(Json::object());
            t->set("pointers", pj);
            tables.push_back({ e->name, t });
            continue;
        }
        auto rows = std::make_shared<Json>(Json::array());
        for (size_t i = 0; i + 12 <= raw.size(); i += 12) {
            int32_t mode = s32(raw, i);
            uint32_t speaker = u32(raw, i + 4), text = u32(raw, i + 8);
            auto row = std::make_shared<Json>(Json::object());
            row->set("mode", static_cast<long long>(mode));
            Str label = speaker ? memory.string(speaker) : Str();
            row->set("name", speaker ? Json(decode(label)) : Json());
            std::vector<Str> lines;
            if (text) {
                lines = read_lines(memory, text, 3);
            }
            row->set("lines", text ? strings_json(lines) : Json());
            rows_keep.push_back(row);
            if (speaker) {
                literals.add(speaker, label.size() + 1);
            }
            if (text) {
                size_t size = 1;
                for (const Str& l : lines) {
                    size += l.size() + 1;
                }
                literals.add(text, size, [row](size_t extra) {
                    for (size_t k = 0; k < extra; k++) {
                        row->find("lines")->push("");
                    }
                });
            }
            rows->push(Json()); // (placeholder: filled from rows_keep after placing)
        }
        tables.push_back({ e->name, rows });
    }
    literals.place();
    Json out = Json::object();
    size_t k = 0;
    for (auto& [name, t] : tables) {
        if (t->is_array()) {
            Json rows = Json::array();
            for (size_t i = 0; i < t->size(); i++) {
                rows.push(*rows_keep[k++]);
            }
            out.set(name, rows);
        }
        else {
            out.set(name, *t);
        }
    }
    return out;
}

void body_strings(const ElfMemory& memory, Literals& literals, const JsonPtr& row, uint32_t title, uint32_t sender, int32_t count, uint32_t body,
    const char* sender_field)
{
    Str t = title ? memory.string(title) : Str(), s = sender ? memory.string(sender) : Str();
    row->set("title", title ? Json(decode(t)) : Json());
    row->set(sender_field, sender ? Json(decode(s)) : Json());
    if (title) {
        literals.add(title, t.size() + 1);
    }
    if (sender) {
        literals.add(sender, s.size() + 1);
    }
    if (body) {
        std::vector<Str> lines = read_lines(memory, body, count);
        row->set("lines", strings_json(lines));
        size_t size = 0;
        for (const Str& l : lines) {
            size += l.size() + 1;
        }
        literals.add(body, size, [row](size_t extra) {
            if (extra) {
                row->set("pad", static_cast<long long>(extra));
            }
        });
    }
    else {
        row->set("lines", Json());
    }
}

std::map<int32_t, int32_t> reply_copies(const Elf& elf, const ElfMemory& memory, const std::string& replies_name, const std::string& mails_name, const std::string& sinit)
{
    uint32_t replies = elf.symbol(replies_name).value, mails = elf.symbol(mails_name).value;
    const ElfSymbol& init = elf.symbol(sinit);
    Bytes code = memory.read(init.value, init.size);
    std::map<uint32_t, uint32_t> high;
    std::vector<int64_t> addresses;
    for (size_t i = 0; i + 4 <= code.size(); i += 4) {
        uint32_t word = u32(code, i);
        uint32_t op = word >> 26, rs = (word >> 21) & 31, rt = (word >> 16) & 31, imm = word & 0xFFFF;
        if (op == 0x0F) {
            high[rt] = imm << 16;
        }
        else if (op == 0x09 && rs == rt && high.count(rt)) {
            addresses.push_back(static_cast<int64_t>(high[rt]) + (imm & 0x8000 ? static_cast<int64_t>(imm) - 0x10000 : imm));
            high.erase(rt);
        }
    }
    std::map<int32_t, int32_t> copies;
    for (size_t i = 0; i + 1 < addresses.size(); i += 2) {
        int64_t source = addresses[i], target = addresses[i + 1];
        int64_t q = source - static_cast<int64_t>(replies);
        copies[static_cast<int32_t>(target - static_cast<int64_t>(mails))] = static_cast<int32_t>(q >= 0 ? q / 20 : -((-q + 19) / 20));
    }
    return copies;
}

Json unpack_mail(const Elf& elf, const ElfMemory& memory, const std::string& replies_name, const std::string& mails_name)
{
    Literals literals;
    std::vector<JsonPtr> replies, mails;
    const ElfSymbol& re = elf.symbol(replies_name);
    for (uint32_t i = 0; i + 20 <= re.size; i += 20) {
        Bytes r = memory.read(re.value + i, 20);
        auto row = std::make_shared<Json>(Json::object());
        row->set("mailFlg", static_cast<long long>(s32(r, 0)));
        body_strings(memory, literals, row, u32(r, 4), u32(r, 8), s32(r, 12), u32(r, 16), "from");
        replies.push_back(row);
    }
    std::string sinit = std::string("__sinit_") + (replies_name == "ReMail" ? "mailtbl" : "mailtblp") + ".cpp";
    std::map<int32_t, int32_t> copies = reply_copies(elf, memory, replies_name, mails_name, sinit);
    const ElfSymbol& me = elf.symbol(mails_name);
    for (uint32_t i = 0; i + 0x48 <= me.size; i += 0x48) {
        Bytes raw = memory.read(me.value + i, 0x48);
        auto row = std::make_shared<Json>(Json::object());
        row->set("NO", static_cast<long long>(s32(raw, 0)));
        row->set("reFlg", static_cast<long long>(s32(raw, 4)));
        row->set("mailFlg", static_cast<long long>(s32(raw, 8)));
        body_strings(memory, literals, row, u32(raw, 12), u32(raw, 16), s32(raw, 24), u32(raw, 28), "from");
        row->set("fromNO", static_cast<long long>(s32(raw, 20)));
        Json rp = Json::array();
        int k = 0;
        for (int32_t offset : { 0x20, 0x34 }) {
            auto c = copies.find(static_cast<int32_t>(i) + offset);
            rp.push(c != copies.end() ? Json(static_cast<long long>(c->second)) : Json());
            if (c == copies.end() && !std::all_of(raw.begin() + offset, raw.begin() + offset + 20, [](uint8_t b) { return b == 0; })) {
                throw std::runtime_error(mails_name + ": a reply not copied from " + replies_name);
            }
            k++;
        }
        row->set("replies", rp);
        mails.push_back(row);
    }
    literals.place();
    Json out = Json::object(), rj = Json::array(), mj = Json::array();
    for (auto& r : replies) {
        rj.push(*r);
    }
    for (auto& m : mails) {
        mj.push(*m);
    }
    out.set(replies_name, rj);
    out.set(mails_name, mj);
    return out;
}

Json unpack_board(const Elf& elf, const ElfMemory& memory, const std::string& posts_name, const std::string& threads_name)
{
    Literals literals;
    std::vector<JsonPtr> posts;
    std::vector<Json> threads;
    const ElfSymbol& pe = elf.symbol(posts_name);
    uint32_t start = pe.value;
    for (uint32_t i = 0; i + 20 <= pe.size; i += 20) {
        Bytes r = memory.read(start + i, 20);
        auto row = std::make_shared<Json>(Json::object());
        row->set("dateindex", static_cast<long long>(s32(r, 0)));
        body_strings(memory, literals, row, u32(r, 4), u32(r, 8), s32(r, 12), u32(r, 16), "transname");
        posts.push_back(row);
    }
    const ElfSymbol& te = elf.symbol(threads_name);
    for (uint32_t i = 0; i + 12 <= te.size; i += 12) {
        Bytes r = memory.read(te.value + i, 12);
        uint32_t title = u32(r, 0), first = u32(r, 4);
        int32_t count = s32(r, 8);
        if (first && (first - start) % 20) {
            throw std::runtime_error(threads_name + ": doesn't point at a post");
        }
        Json t = Json::object();
        Str ts = title ? memory.string(title) : Str();
        t.set("title", title ? Json(decode(ts)) : Json());
        t.set("msgList", first ? Json(static_cast<long long>((first - start) / 20)) : Json());
        t.set("msgNum", static_cast<long long>(count));
        threads.push_back(t);
        if (title) {
            literals.add(title, ts.size() + 1);
        }
    }
    literals.place();
    Json out = Json::object(), pj = Json::array(), tj = Json::array();
    for (auto& p : posts) {
        pj.push(*p);
    }
    for (auto& t : threads) {
        tj.push(t);
    }
    out.set(posts_name, pj);
    out.set(threads_name, tj);
    return out;
}

struct Decoded {
    std::vector<std::string> lines; // UTF-8
    size_t pad = 0;
};

Json string_value(const Decoded& d)
{
    Json lines = Json::array();
    for (const std::string& l : d.lines) {
        lines.push(l);
    }
    Json value = d.lines.size() == 1 ? Json(d.lines[0]) : lines;
    if (d.pad) {
        Json o = Json::object();
        o.set("lines", lines);
        o.set("pad", static_cast<long long>(d.pad));
        return o;
    }
    return value;
}

std::vector<std::string> split_lines(const Str& content)
{
    std::vector<std::string> out;
    size_t p = 0;
    for (;;) {
        size_t q = content.find('\0', p);
        out.push_back(decode(content.substr(p, q == Str::npos ? Str::npos : q - p)));
        if (q == Str::npos) {
            break;
        }
        p = q + 1;
    }
    return out;
}

Str rstrip_nul(const Bytes& b)
{
    size_t n = b.size();
    while (n && b[n - 1] == 0) {
        n--;
    }
    return Str(b.begin(), b.begin() + static_cast<long>(n));
}

Json unpack_strings(const Elf& elf, const ElfMemory& memory, const StringUnit& unit)
{
    std::vector<std::deque<const ElfSymbol*>> sections;
    for (const auto& [first, last] : unit.ranges) {
        uint32_t start = elf.symbol(first).value, end = elf.symbol(last).value + elf.symbol(last).size;
        std::deque<const ElfSymbol*> sec;
        for (const ElfSymbol& s : elf.objects()) {
            if (s.value >= start && s.value < end && s.size) {
                sec.push_back(&s);
            }
        }
        sections.push_back(sec);
    }
    std::map<std::string, std::vector<uint32_t>> pointers;
    for (const auto& sec : sections) {
        for (const ElfSymbol* e : sec) {
            Bytes raw = memory.read(e->value, e->size);
            std::vector<uint32_t> v;
            for (size_t i = 0; i + 4 <= raw.size(); i += 4) {
                v.push_back(u32(raw, i));
            }
            pointers[e->name] = v;
        }
    }
    std::set<uint32_t> addr_set;
    for (const auto& [n, v] : pointers) {
        for (uint32_t p : v) {
            if (p) {
                addr_set.insert(p);
            }
        }
    }
    std::vector<uint32_t> addresses(addr_set.begin(), addr_set.end());
    std::map<uint32_t, std::shared_ptr<Decoded>> decoded;
    Literals literals;
    for (size_t i = 0; i < addresses.size(); i++) {
        uint32_t address = addresses[i];
        uint32_t following = i + 1 < addresses.size() ? addresses[i + 1] : static_cast<uint32_t>(address + memory.string(address).size() + 1);
        Str content = rstrip_nul(memory.read(address, following - address));
        auto d = std::make_shared<Decoded>();
        d->lines = split_lines(content);
        decoded[address] = d;
        literals.add(address, content.size() + 1, [d](size_t extra) { d->pad = extra; });
    }
    literals.place();
    // Source order: the next object is the one that first uses the next string in the layout.
    std::vector<const ElfSymbol*> order;
    std::set<uint32_t> emitted;
    std::deque<uint32_t> pending(addresses.begin(), addresses.end());
    auto any_left = [&] {
        for (const auto& q : sections) {
            if (!q.empty()) {
                return true;
            }
        }
        return false;
    };
    while (any_left()) {
        while (!pending.empty() && emitted.count(pending.front())) {
            pending.pop_front();
        }
        auto first_new = [&](const ElfSymbol* e) -> std::optional<uint32_t> {
            for (uint32_t p : pointers[e->name]) {
                if (p && !emitted.count(p)) {
                    return p;
                }
            }
            return std::nullopt;
        };
        std::deque<const ElfSymbol*>* chosen = nullptr;
        for (auto& q : sections) {
            if (!q.empty() && !first_new(q.front())) {
                chosen = &q;
                break;
            }
        }
        if (!chosen) {
            for (auto& q : sections) {
                if (q.empty()) {
                    continue;
                }
                auto f = first_new(q.front());
                if ((pending.empty() && !f) || (!pending.empty() && f && *f == pending.front())) {
                    chosen = &q;
                    break;
                }
            }
        }
        if (!chosen) {
            throw std::runtime_error("no declaration order reproduces the string layout");
        }
        const ElfSymbol* e = chosen->front();
        chosen->pop_front();
        for (uint32_t p : pointers[e->name]) {
            if (p) {
                emitted.insert(p);
            }
        }
        order.push_back(e);
    }
    Json tables = Json::object();
    for (const ElfSymbol* e : order) {
        std::vector<Json> values;
        for (uint32_t p : pointers[e->name]) {
            values.push_back(p ? string_value(*decoded[p]) : Json());
        }
        if (unit.scalars.count(e->name)) {
            Json o = Json::object();
            o.set("string", values[0]);
            tables.set(e->name, o);
        }
        else if (unit.shapes.count(e->name)) {
            auto [rows, columns] = unit.shapes.at(e->name);
            Json t = Json::array();
            for (int r = 0; r < rows; r++) {
                Json row = Json::array();
                for (int c = 0; c < columns; c++) {
                    size_t i = static_cast<size_t>(r * columns + c);
                    if (i < values.size()) {
                        row.push(values[i]);
                    }
                }
                t.push(row);
            }
            tables.set(e->name, t);
        }
        else {
            Json t = Json::array();
            for (Json& v : values) {
                t.push(v);
            }
            tables.set(e->name, t);
        }
    }
    return tables;
}

// A packed value of a record: an int, a float, or bytes (aN).
struct Value {
    char kind; // the field kind's first character
    int64_t i = 0;
    float f = 0;
    Bytes raw;
};

void flatten(const std::vector<F>& fields, std::vector<std::pair<char, int>>& out) // (kind, size), padding as 'x'
{
    for (const F& f : fields) {
        if (f.kind.empty()) {
            flatten(f.sub, out);
        }
        else if (f.count) {
            for (int i = 0; i < f.count; i++) {
                out.push_back({ f.kind[0], f.kind[0] == 'h' ? 2 : f.kind[0] == 'b' ? 1 : 4 });
            }
        }
        else if (f.kind[0] == 'x' || f.kind[0] == 'a') {
            out.push_back({ f.kind[0], std::atoi(f.kind.c_str() + 1) });
        }
        else {
            out.push_back({ f.kind[0], f.kind[0] == 'h' ? 2 : f.kind[0] == 'b' ? 1 : 4 });
        }
    }
}

Json tag(int64_t value)
{
    uint32_t v = static_cast<uint32_t>(value);
    char raw[4] = { static_cast<char>(v >> 24), static_cast<char>(v >> 16), static_cast<char>(v >> 8), static_cast<char>(v) };
    for (char c : raw) {
        unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u >= 0x7F || c == '\'' || c == '\\') {
            return Json(static_cast<long long>(static_cast<int32_t>(v)));
        }
    }
    return Json(std::string(raw, 4));
}

Json unpack_params(const Elf& elf, const ElfMemory& memory, const ParamUnit& unit)
{
    std::vector<std::pair<std::string, std::vector<std::vector<Value>>>> records;
    std::set<uint32_t> string_set;
    for (const ParamTable& t : unit.tables) {
        std::vector<std::pair<char, int>> layout;
        flatten(t.fields, layout);
        size_t record = 0;
        for (const auto& l : layout) {
            record += static_cast<size_t>(l.second);
        }
        const ElfSymbol& e = elf.symbol(t.table);
        Bytes raw = memory.read(e.value, e.size);
        std::vector<std::vector<Value>> rows;
        for (size_t at = 0; at + record <= raw.size(); at += record) {
            std::vector<Value> row;
            size_t p = at;
            for (const auto& [kind, size] : layout) {
                if (kind == 'x') {
                    p += static_cast<size_t>(size);
                    continue;
                }
                Value v;
                v.kind = kind;
                if (kind == 'a') {
                    v.raw.assign(raw.begin() + static_cast<long>(p), raw.begin() + static_cast<long>(p + static_cast<size_t>(size)));
                }
                else if (kind == 'h') {
                    v.i = s16(raw, p);
                }
                else if (kind == 'b') {
                    v.i = static_cast<int8_t>(raw.at(p));
                }
                else if (kind == 'f') {
                    uint32_t w = u32(raw, p);
                    std::memcpy(&v.f, &w, 4);
                }
                else if (kind == 's' || kind == 'p') {
                    v.i = u32(raw, p);
                }
                else {
                    v.i = s32(raw, p);
                }
                if (kind == 's' && v.i) {
                    string_set.insert(static_cast<uint32_t>(v.i));
                }
                row.push_back(v);
                p += static_cast<size_t>(size);
            }
            rows.push_back(row);
        }
        records.push_back({ t.table, rows });
    }
    std::vector<uint32_t> strings(string_set.begin(), string_set.end());
    std::map<uint32_t, std::shared_ptr<Decoded>> decoded;
    Literals literals;
    for (size_t i = 0; i < strings.size(); i++) {
        uint32_t address = strings[i];
        Str raw;
        if (i + 1 < strings.size()) {
            Bytes b = memory.read(address, strings[i + 1] - address);
            raw.assign(b.begin(), b.end());
        }
        else {
            Bytes b = memory.read(address, 4096);
            Str s(b.begin(), b.end());
            size_t dz = s.find(std::string("\0\0", 2));
            raw = (dz == Str::npos ? s : s.substr(0, dz)) + std::string(1, '\0');
        }
        Str stripped = rstrip_nul(Bytes(raw.begin(), raw.end()));
        auto d = std::make_shared<Decoded>();
        d->lines = split_lines(stripped);
        decoded[address] = d;
        literals.add(address, stripped.size() + 1, [d](size_t extra) { d->pad = extra; });
    }
    if (unit.literal_boundary && !strings.empty()) {
        const ElfSymbol* following = nullptr;
        for (const ElfSymbol& s : elf.objects()) {
            if (s.value > strings.back()) {
                following = &s;
                break;
            }
        }
        literals.place(std::make_pair(static_cast<size_t>(following->value), alignment(following->size)));
    }
    else {
        literals.place();
    }
    std::map<uint32_t, std::string> names;
    for (const ElfSymbol& s : elf.symbols()) {
        if ((s.type == 1 || s.type == 2) && s.value) {
            names[s.value] = s.type == 2 ? s.name.substr(0, s.name.find("__F")) : s.name;
        }
    }
    std::function<Json(const std::vector<F>&, std::vector<Value>::const_iterator&)> build = [&](const std::vector<F>& fields, std::vector<Value>::const_iterator& it) {
        Json row = Json::object();
        auto scalar = [&](const std::string& name, const std::string& kind) -> Json {
            const Value& v = *it++;
            char k = kind[0];
            if (k == 's') {
                return v.i ? string_value(*decoded.at(static_cast<uint32_t>(v.i))) : Json();
            }
            if (k == 'c') {
                return tag(v.i);
            }
            if (k == 'f') {
                return Json(f32(static_cast<double>(v.f)));
            }
            if (k == 'p') {
                if (v.i && !names.count(static_cast<uint32_t>(v.i))) {
                    throw std::runtime_error(name + ": not the start of a symbol");
                }
                return v.i ? Json(names.at(static_cast<uint32_t>(v.i))) : Json();
            }
            if (k == 'a') {
                size_t z = std::find(v.raw.begin(), v.raw.end(), 0) - v.raw.begin();
                for (size_t i = z; i < v.raw.size(); i++) {
                    if (v.raw[i]) {
                        throw std::runtime_error(name + ": bytes after its NUL");
                    }
                }
                return Json(decode(Str(v.raw.begin(), v.raw.begin() + static_cast<long>(z))));
            }
            return Json(static_cast<long long>(v.i));
        };
        for (const F& f : fields) {
            if (!f.kind.empty() && f.kind[0] == 'x') {
                continue;
            }
            if (f.kind.empty()) {
                row.set(f.name, build(f.sub, it));
            }
            else if (f.count) {
                Json a = Json::array();
                for (int i = 0; i < f.count; i++) {
                    a.push(scalar(f.name, f.kind));
                }
                row.set(f.name, a);
            }
            else if (f.kind == "z") {
                if ((it++)->i) {
                    throw std::runtime_error("a member over a DWARF gap is not zero");
                }
            }
            else {
                row.set(f.name, scalar(f.name, f.kind));
            }
        }
        return row;
    };
    Json out = Json::object();
    for (size_t t = 0; t < records.size(); t++) {
        Json rows = Json::array();
        for (const auto& r : records[t].second) {
            auto it = r.cbegin();
            rows.push(build(unit.tables[t].fields, it));
        }
        out.set(records[t].first, rows);
    }
    return out;
}

Json unpack_mixed(const Elf& elf, const ElfMemory& memory, const std::vector<Decl>& decls)
{
    ParamUnit unit;
    unit.literal_boundary = false;
    for (const Decl& d : decls) {
        unit.tables.push_back({ d.name, schema(d.cls) });
    }
    Json records = unpack_params(elf, memory, unit);
    Json out = Json::object();
    for (const Decl& d : decls) {
        Json rows = records.at(d.name);
        if (d.cls == "int" || d.cls == "char*") {
            Json values = Json::array();
            for (const Json& r : rows.items()) {
                values.push(r.at("value"));
            }
            rows = values;
        }
        out.set(d.name, d.count >= 0 ? rows : rows[0]);
    }
    return out;
}

std::vector<std::string> words(const char* s)
{
    std::vector<std::string> out;
    std::string w;
    for (const char* p = s;; p++) {
        if (*p == ' ' || !*p) {
            if (!w.empty()) {
                out.push_back(w);
            }
            w.clear();
            if (!*p) {
                break;
            }
        }
        else {
            w += *p;
        }
    }
    return out;
}

// ---- Item lists (item_tables.py) ----

const char* const LETTERS = "123456HAGBRDUXTE";

struct ItemDecl {
    std::string name, kind;
    std::vector<int> shape; // empty: none (a flat list)
    int category = -1;
};

std::vector<std::string> grid(const std::string& prefix, int rows, int columns)
{
    std::vector<std::string> out;
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < columns; c++) {
            out.push_back(prefix + std::to_string(r) + std::to_string(c));
        }
    }
    return out;
}

void add_lists(std::vector<ItemDecl>& out, const std::string& prefix, const std::vector<std::string>& names, const std::string& kind = "item", bool lookup = true)
{
    for (const std::string& n : names) {
        out.push_back({ n, kind, { 130 }, -1 });
    }
    if (lookup) {
        out.push_back({ prefix, "lookup", { static_cast<int>(names.size()) }, -1 });
    }
}

int element_size(const std::string& kind)
{
    if (kind == "equipment" || kind == "short") {
        return 2;
    }
    if (kind == "trade" || kind == "enemylist") {
        return 8;
    }
    return 4;
}

struct Labels {
    std::vector<std::vector<std::string>> items;
    std::vector<std::string> enemies;

    static std::vector<std::string> names(const ElfMemory& memory, const std::string& table, size_t size)
    {
        const ElfSymbol& s = memory.elf.symbol(table);
        Bytes raw = memory.read(s.value, s.size);
        std::vector<std::string> out;
        for (size_t at = 0; at + 4 <= raw.size() && at < raw.size(); at += size) {
            out.push_back(decode(memory.string(u32(raw, at))));
        }
        return out;
    }
    std::string item(int category, int index, std::optional<int> count = std::nullopt) const
    {
        char code[32];
        int c = category < 0 ? 16 + category : category;
        std::snprintf(code, sizeof code, "%c%03d", (c >= 0 && c < 16) ? LETTERS[c] : '?', index);
        std::string s = code;
        if (count) {
            s += " x" + std::to_string(*count);
        }
        if (category >= 0 && static_cast<size_t>(category) < items.size() && index >= 0 && static_cast<size_t>(index) < items[category].size()) {
            return s + " " + items[category][index];
        }
        return s;
    }
    std::string enemy(int index) const
    {
        char code[16];
        std::snprintf(code, sizeof code, "%03d", index);
        return index >= 0 && static_cast<size_t>(index) < enemies.size() ? std::string(code) + " " + enemies[index] : std::string(code);
    }
};

Json nest(std::vector<Json> values, const std::vector<int>& shape)
{
    for (size_t k = shape.size(); k-- > 1;) {
        std::vector<Json> grouped;
        size_t size = static_cast<size_t>(shape[k]);
        for (size_t i = 0; i < values.size(); i += size) {
            Json a = Json::array();
            for (size_t j = i; j < std::min(values.size(), i + size); j++) {
                a.push(values[j]);
            }
            grouped.push_back(a);
        }
        values = grouped;
    }
    Json out = Json::array();
    for (Json& v : values) {
        out.push(v);
    }
    return out;
}

Json stack_label(int index, int category, int count, const Labels& labels)
{
    if (index == -1 && category == -1) {
        if (count) {
            throw std::runtime_error("an empty item stack has a count");
        }
        return Json();
    }
    return Json(labels.item(category, index, count));
}

int unpack_item_tables(const Elf& elf, const ElfMemory& memory, size_t enemy_size, const fs::path& out)
{
    Labels labels;
    for (int i = 1; i <= 6; i++) {
        labels.items.push_back(Labels::names(memory, "equipmentWeapon" + std::to_string(i) + "Tbl", 72));
    }
    for (const char* slot : { "Head", "Body", "Arm", "Leg" }) {
        labels.items.push_back(Labels::names(memory, std::string("equipment") + slot + "Tbl", 72));
    }
    for (char letter : std::string("RDUXTE")) {
        labels.items.push_back(Labels::names(memory, std::string("itemTbl") + letter, 20));
    }
    labels.enemies = Labels::names(memory, "enemyTbl", enemy_size);
    std::vector<std::pair<std::string, std::vector<ItemDecl>>> units;
    {
        std::vector<ItemDecl> d;
        add_lists(d, "areaItemList", grid("areaItemList", 5, 6));
        add_lists(d, "DangerItemBoxList", grid("DangerItemBoxList", 5, 6));
        std::vector<std::string> suka;
        for (int s = 0; s < 5; s++) {
            suka.push_back("SukaItemBoxList" + std::to_string(s));
        }
        add_lists(d, "SukaItemBoxList", suka);
        units.push_back({ "trapitemlist", d });
    }
    {
        std::vector<ItemDecl> d;
        add_lists(d, "ItemBoxList", grid("ItemBoxList", 5, 6));
        add_lists(d, "idolItemList", grid("idolItemList", 5, 6));
        std::vector<std::string> sub;
        for (int s = 0; s < 5; s++) {
            sub.push_back("idolSubItemList" + std::to_string(s));
        }
        add_lists(d, "idolSubItemList", sub);
        units.push_back({ "itemlist", d });
    }
    {
        std::vector<ItemDecl> d;
        add_lists(d, "enemyList", grid("enemyList", 5, 7), "enemy", false);
        d.push_back({ "ccEnemyListInfo", "enemylist", { 5, 7 }, -1 });
        units.push_back({ "enelist", d });
    }
    {
        std::vector<ItemDecl> d;
        const std::pair<const char*, std::vector<int>> shop[] = { { "itemShopItemList", { 24, 24, 24, 24, 24 } },
            { "equipShopItemList", { 24, 24, 24, 24, 24 } }, { "magicShopItemList", { 25, 25, 24, 24, 24 } } };
        for (const auto& [prefix, sizes] : shop) {
            for (size_t i = 0; i < sizes.size(); i++) {
                char n[64];
                std::snprintf(n, sizeof n, "%s_%02zu", prefix, i + 1);
                d.push_back({ n, "item", { sizes[i] }, -1 });
            }
            d.push_back({ prefix, "lookup", { static_cast<int>(sizes.size()) }, -1 });
        }
        units.push_back({ "shoplist", d });
    }
    units.push_back({ "charitem", { { "playerDefaultItemList", "stack", { 24 }, -1 }, { "playerDefaultImportantItemList", "stack", { 24 }, -1 },
                                      { "spcDefaultItemList", "stack", { 18, 10 }, -1 } } });
    units.push_back({ "tradelst", { { "spcTradeRateTbl", "short", { 17, 14 }, -1 }, { "npcTradeRateTbl", "short", { 48, 14 }, -1 },
                                      { "spcDefTradeList", "trade", { 17, 16 }, -1 }, { "npcDefTradeList", "trade", { 48, 16 }, -1 },
                                      { "tpcTradeList", "stack", { 24, 3, 4 }, -1 } } });
    {
        std::vector<ItemDecl> d;
        const std::map<char, int> fe = { { 'H', 6 }, { 'A', 7 }, { 'G', 8 }, { 'B', 9 }, { '1', 0 }, { '2', 1 }, { '3', 2 }, { '4', 3 }, { '5', 4 }, { '6', 5 } };
        for (char k : std::string("HAGB123456")) {
            d.push_back({ std::string("feTbl") + k, "equipment", {}, fe.at(k) });
        }
        d.push_back({ "feTbl", "lookup", { 10 }, -1 });
        units.push_back({ "fetbl", d });
    }
    std::map<uint32_t, std::string> addresses;
    std::map<std::string, size_t> sizes;
    int done = 0;
    for (const auto& [unit, decls] : units) {
        Json tables = Json::object();
        for (const ItemDecl& d : decls) {
            const ElfSymbol& e = elf.symbol(d.name);
            addresses[e.value] = d.name;
            sizes[d.name] = e.size / static_cast<uint32_t>(element_size(d.kind));
            Bytes raw = memory.read(e.value, e.size);
            std::vector<Json> values;
            if (d.kind == "item") {
                for (size_t at = 0; at + 4 <= raw.size(); at += 4) {
                    int32_t v = s32(raw, at);
                    values.push_back(v == -1 ? Json() : Json(labels.item(v >> 16, v & 0xFFFF)));
                }
            }
            else if (d.kind == "equipment") {
                for (size_t at = 0; at + 2 <= raw.size(); at += 2) {
                    values.push_back(labels.item(d.category, s16(raw, at)));
                }
            }
            else if (d.kind == "enemy") {
                for (size_t at = 0; at + 4 <= raw.size(); at += 4) {
                    values.push_back(labels.enemy(s32(raw, at)));
                }
            }
            else if (d.kind == "short") {
                for (size_t at = 0; at + 2 <= raw.size(); at += 2) {
                    values.push_back(static_cast<long long>(s16(raw, at)));
                }
            }
            else if (d.kind == "stack") {
                for (size_t at = 0; at + 4 <= raw.size(); at += 4) {
                    values.push_back(stack_label(s16(raw, at), static_cast<int8_t>(raw[at + 2]), static_cast<int8_t>(raw[at + 3]), labels));
                }
            }
            else if (d.kind == "trade") {
                for (size_t at = 0; at + 8 <= raw.size(); at += 8) {
                    Json item = stack_label(s16(raw, at), static_cast<int8_t>(raw[at + 2]), static_cast<int8_t>(raw[at + 3]), labels);
                    int32_t sw = s32(raw, at + 4);
                    if (item.is_null() && sw) {
                        throw std::runtime_error("an empty trade has a switch");
                    }
                    if (item.is_null()) {
                        values.push_back(Json());
                    }
                    else {
                        Json pair = Json::array();
                        pair.push(item);
                        pair.push(static_cast<long long>(sw));
                        values.push_back(pair);
                    }
                }
            }
            else if (d.kind == "enemylist") {
                for (size_t at = 0; at + 8 <= raw.size(); at += 8) {
                    const std::string& target = addresses.at(u32(raw, at));
                    if (static_cast<size_t>(s32(raw, at + 4)) != sizes.at(target)) {
                        throw std::runtime_error(target + ": its count doesn't match");
                    }
                    values.push_back(target);
                }
            }
            else {
                for (size_t at = 0; at + 4 <= raw.size(); at += 4) {
                    values.push_back(addresses.at(u32(raw, at)));
                }
            }
            tables.set(d.name, nest(values, d.shape.empty() ? std::vector<int> { 0 } : d.shape));
        }
        std::ofstream(out / "TEXT" / (unit + ".json"), std::ios::binary) << dumps(tables);
        done++;
    }
    return done;
}

// ---- Fonts (font.py) ----

std::string py_repr_char(char c)
{
    if (c == '\'') {
        return "\"'\"";
    }
    if (c == '\\') {
        return "'\\\\'";
    }
    return std::string("'") + c + "'";
}

int unpack_fonts(const Elf& elf, const fs::path& out)
{
    struct Font {
        const char* name;
        int w, h, count;
    };
    const Font fonts[] = { { "kf14x16", 14, 16, 3440 }, { "kf20x20", 20, 20, 3440 }, { "kfa20x20", 20, 20, 176 }, { "kfa14x16", 14, 16, 176 },
        { "ef12x20", 12, 20, 112 }, { "ef8x16", 8, 16, 112 } };
    fs::path folder = out / "FONT";
    fs::create_directories(folder);
    std::vector<std::array<uint8_t, 4>> palette;
    for (int level = 0; level < 16; level++) {
        uint8_t v = static_cast<uint8_t>(level * 17);
        palette.push_back({ v, v, v, 255 });
    }
    for (const Font& f : fonts) {
        int width = f.w * 16, height = f.h * f.count / 16;
        Bytes data = elf.read(elf.symbol(f.name).value, static_cast<uint32_t>(width * height / 2));
        Bytes levels;
        for (uint8_t b : data) {
            levels.push_back(b & 15);
            levels.push_back(b >> 4);
        }
        levels.resize(static_cast<size_t>(width) * height, 0);
        write_png_indexed(folder / (std::string(f.name) + ".png"), width, height, levels, palette);
    }
    Json spacing = Json::object();
    for (const auto& [name, table] : { std::pair<const char*, const char*> { "ef8x16", "englishFontOfsS" }, { "ef12x20", "englishFontOfsL" } }) {
        Bytes values = elf.symbol_bytes(table);
        Json t = Json::object();
        for (int cell = 0; cell < 128; cell++) {
            char key[8];
            std::snprintf(key, sizeof key, "%02X ", cell);
            std::string label = cell < 0x5F ? py_repr_char(static_cast<char>(0x20 + cell)) : std::string("%") + "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[cell - 0x5F];
            t.set(std::string(key) + label, static_cast<long long>(s16(values, static_cast<size_t>(cell) * 2)));
        }
        spacing.set(name, t);
    }
    std::ofstream(folder / "spacing.json", std::ios::binary) << dumps(spacing);
    return 1;
}

} // namespace

// text.unpack: TEXT/<unit>.json for every unit. The count written.
int unpack_text(const fs::path& out)
{
    ps2::HostAllocScope host_alloc;
    auto read_disc = [](const std::string& path, Bytes* b) {
        uint32_t lsn = 0, size = 0;
        if (!ps2::cdvd_find(path.c_str(), &lsn, &size)) {
            return false;
        }
        b->assign(static_cast<size_t>((size + 2047) / 2048) * 2048, 0);
        if (!b->empty() && !ps2::cdvd_read_sectors(lsn, static_cast<uint32_t>(b->size() / 2048), b->data())) {
            return false;
        }
        b->resize(size);
        return true;
    };
    Bytes exe;
    Elf elf;
    std::string boot = ps2::cdvd_boot_file();
    if (boot.empty() || !read_disc("\\" + boot + ";1", &exe) || !elf.load(std::move(exe))) {
        ps2_log("[assets] TEXT: the disc's executable doesn't read");
        return 0;
    }
    std::map<std::string, Bytes> overlays;
    auto memory_for = [&](const char* overlay) {
        ElfMemory m { elf, {} };
        if (overlay) {
            if (!overlays.count(overlay)) {
                read_disc(std::string("\\DATA\\") + overlay + ";1", &overlays[overlay]);
            }
            m.image = overlays[overlay];
        }
        return m;
    };
    auto equipment = equipment_fields();
    auto entry_f = entry_fields();
    std::vector<F> npc_fields = { fn("param", { fn("base", char_base_fields()) }), fs_("", "z"), fn("entry", entry_f) };
    std::vector<F> think;
    for (const char* n : { "area", "territory", "viewRange", "atkRangeA", "atkRangeB", "atkRangeC" }) {
        think.push_back(fs_(n, "f"));
    }
    think.push_back(fs_("attackDelay", "i"));
    think.push_back(fs_("maxSpd", "f"));
    think.push_back(fs_("anmSpd", "f"));
    think.push_back(fs_("targetType", "i"));
    std::vector<F> enemy_fields = { fn("param", boss_fields()), fn("entry", entry_f), fn("think", think),
        fn("skill", { fn("atc0", skill_fields()), fn("atc1", skill_fields()), fs_("mag0", "i"), fs_("mag1", "i"), fn("ski0", skill_fields()), fn("ski1", skill_fields()) }) };
    std::vector<F> level_up = { fs_("maxHP", "h"), fs_("maxSP", "h") };
    for (const F& f : elm_fields()) {
        level_up.push_back(f);
    }
    std::vector<F> spc = { fn("base", char_base_fields()), fs_("maxHP", "h"), fs_("maxSP", "h"), fn("elm", elm_fields()),
        fn("equipment", hfields("head body arm leg weapon shield")), fs_("velocity", "f"), fs_("job", "h"), fs_("friendship", "h") };
    std::vector<F> item = { fs_("name", "s"), fs_("code", "c"), fs_("skillID", "i"), fs_("price", "i"), fs_("str", "s") };
    std::vector<F> sr = { fs_("x", "i"), fs_("y", "i"), fs_("str", "s") };
    std::vector<F> sr_group = { fs_("data", "p"), fs_("dataNum", "i"), fs_("bgName", "s") };
    std::vector<F> race = { fs_("func", "p"), fs_("raceNum", "i"), fs_("seCategory", "i") };

    struct Job {
        std::string name;
        std::function<Json()> run;
    };
    std::vector<Job> jobs;
    auto params = [&](std::string name, const char* overlay, std::vector<ParamTable> tables, bool boundary = true) {
        jobs.push_back({ name, [&, overlay, tables, boundary] {
                            ParamUnit u { tables, boundary };
                            return unpack_params(elf, memory_for(overlay), u);
                        } });
    };
    auto tables_of = [](const std::vector<std::string>& names, const std::vector<F>& fields) {
        std::vector<ParamTable> t;
        for (const std::string& n : names) {
            t.push_back({ n, fields });
        }
        return t;
    };
    jobs.push_back({ "book", [&] { return unpack_mixed(elf, memory_for("GCMN.PRG"), book_decls()); } });
    jobs.push_back({ "world_man", [&] { return unpack_mixed(elf, memory_for(nullptr), world_decls()); } });
    jobs.push_back({ "strmsg", [&] { return unpack_messages(elf, memory_for(nullptr), { "strMsg0090", "evStrMsgTbl", 0, "" }); } });
    jobs.push_back({ "evmsg", [&] { return unpack_messages(elf, memory_for(nullptr), { "evMsgM101", "evm101Tbl", 2, "evMsgTbl" }); } });
    jobs.push_back({ "msgtbl", [&] { return unpack_messages(elf, memory_for("GCMN.PRG"), { "weaponMsg_01", "spc0SeData", 1, "" }); } });
    jobs.push_back({ "mailtbl", [&] { return unpack_mail(elf, memory_for("DESKTOP.PRG"), "ReMail", "MailTbl"); } });
    jobs.push_back({ "mailtblp", [&] { return unpack_mail(elf, memory_for("DESKTOP.PRG"), "ReMailp", "MailTblp"); } });
    jobs.push_back({ "menumsg", [&] {
                        StringUnit u { { { "personalMenuHelp", "gateWordListMsg" }, { "resetMenuInfo", "epitaphStr0X" } },
                            { { "dataDrainEvolutionStr", { 11, 4 } }, { "statusMenuHelp", { 5, 15 } } }, {} };
                        for (const std::string& w : words(
                                 "ctrlMenuStr soundMenuStr ctrlMenuStrBtn ctrlMenuStrCam ctrlMenuStrMov dialogDefault dialogOnOff dialogVoice "
                                 "chatMenuStr chatMenuTag skillMenuTag itemMenuTag impItemMenuTag targetMenuInfo targetMenuWarn targetMenuDrainWarn "
                                 "dataDrainWarn statusClassStr gateoutMenuInfo logoutMenuInfo inBattleMenuWarn getItemMenuStr getTrapMenuStr "
                                 "getSkillMenuStr timeIdolMenuStr fountainMenuStr fountainNameStr breederMenuStr breedingMenuStr tradeMenuStr shopStr "
                                 "recordMenuStr gtHackInfo gtMenuInfo gtNewStr0 gtTownMenuStr serverStr gtHackStr gtTownMenuWarn gtListMenuWarn "
                                 "addAreaCodeStr deadInfo showMapInfo statusUpStr trapDischargeStr puccigusoCallWarnStr installWarnStr tpcTalkStr "
                                 "cheatHpStr newMailStr kyviaStatusStr")) {
                            u.scalars.insert(w);
                        }
                        return unpack_strings(elf, memory_for(nullptr), u);
                    } });
    jobs.push_back({ "spcchat", [&] {
                        StringUnit u { { { "chatCmdStandbyAcceptMessages", "walkingTalkMessages" } }, {}, {} };
                        for (const std::string& w : words(
                                 "chatCmdAcceptMessages chatCmdUseAllAttackSkillAcceptMessages enteredFieldMessages victoryMessages neutralMessages "
                                 "bullMessages dashForEnemyMessages timidMessages smallDamagedMessages damagedMessages fatalDamagedMessages "
                                 "attackSmallHitMessages attackHitMessages attackFatalHitMessages reencounterMessages walkingTalkMessages")) {
                            u.shapes[w] = { 19, 3 };
                        }
                        return unpack_strings(elf, memory_for("GCMN.PRG"), u);
                    } });
    jobs.push_back({ "rtownnpc", [&] {
                        StringUnit u { { { "rtpcChatTbl", "rtpc4ChatTbl" } }, {}, {} };
                        return unpack_strings(elf, memory_for("GCMN.PRG"), u);
                    } });
    {
        std::vector<ParamTable> t = { { "ccEntryRaceTbl", race }, { "enemyTbl", enemy_fields } };
        params("enemytbl", "GCMN.PRG", t);
    }
    params("bosstbl", "GCMN.PRG", tables_of({ "bossTbl" }, boss_fields()));
    params("npctbl", "GCMN.PRG", tables_of({ "npcTbl" }, npc_fields));
    params("gimtbl", "GCMN.PRG", tables_of({ "gimmickTbl" }, npc_fields));
    params("skilltbl", "GCMN.PRG", tables_of({ "skillTbl" }, skill_fields()));
    params("BossSkilltbl", "GCMN.PRG", tables_of({ "BossSkillTbl" }, skill_fields()), false);
    params("LvUpPar", "GCMN.PRG", tables_of({ "LevelUpParamTbl" }, level_up));
    params("itemtbl", "GCMN.PRG", tables_of(words("itemTblR itemTblD itemTblU itemTblX itemTblT itemTblE"), item));
    {
        std::vector<std::string> eq = { "equipmentHeadTbl", "equipmentBodyTbl", "equipmentArmTbl", "equipmentLegTbl" };
        for (int i = 1; i <= 6; i++) {
            eq.push_back("equipmentWeapon" + std::to_string(i) + "Tbl");
        }
        params("equiptbl", "GCMN.PRG", tables_of(eq, equipment));
    }
    params("chartbl", "DEMO.PRG", tables_of({ "charTbl" }, spc));
    {
        std::vector<std::string> srt;
        for (const std::string& n : words("CharacterDesign ScriptEditor Scenario RadioActor RadioActor2 RadioActor3 RadioActor4 RadioActor5 JpRec UsRec UsRec2 "
                                          "Move CC_Plan_Graphic CC_Graphic2 CC_Program CC_Sound UsStaff WebDesign GrandDesign Producer Producer2 Manufacture "
                                          "Manufacture2 Player ProjectName TobeContinued")) {
            srt.push_back("g_srData" + n);
        }
        std::vector<ParamTable> t = tables_of(srt, sr);
        t.push_back({ "g_srDataGrp", sr_group });
        params("srdata", "DESKTOP.PRG", t);
    }
    jobs.push_back({ "loaddisp", [&] {
                        StringUnit u { { { "townNameTbl", "serverNameTbl" } }, { { "townNameTbl", { 5, 3 } } }, {} };
                        return unpack_strings(elf, memory_for(nullptr), u);
                    } });
    jobs.push_back({ "bbsmsg", [&] { return unpack_board(elf, memory_for("TOPPAGE.PRG"), "bbsMsgTbl", "bbsThreadTbl"); } });
    jobs.push_back({ "bbsmsgP", [&] { return unpack_board(elf, memory_for("TOPPAGE.PRG"), "bbsMsgTblP", "bbsThreadTblP"); } });

    int done = 0;
    fs::create_directories(out / "TEXT");
    {
        std::vector<std::pair<char, int>> layout;
        flatten(enemy_fields, layout);
        size_t enemy_size = 0;
        for (const auto& l : layout) {
            enemy_size += static_cast<size_t>(l.second);
        }
        jobs.push_back({ "", [&, enemy_size] {
                            done += unpack_item_tables(elf, memory_for("GCMN.PRG"), enemy_size, out);
                            done += unpack_fonts(elf, out);
                            return Json();
                        } });
    }
    for (const Job& j : jobs) {
        try {
            Json tables = j.run();
            if (j.name.empty()) {
                continue; // (the item lists and fonts write their own)
            }
            std::ofstream(out / "TEXT" / (j.name + ".json"), std::ios::binary) << dumps(tables, 2);
            done++;
        }
        catch (const std::exception& e) {
            ps2_log("[assets] TEXT/%s: %s", j.name.c_str(), e.what());
        }
    }
    return done;
}

} // namespace assets
