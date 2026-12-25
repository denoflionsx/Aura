// The executable's and overlays' text and parameter tables as TEXT/<unit>.json (the decomp's
// tools/assets/text.py and table_units.py): messages, mail, board posts, string arrays, parameter
// records and mixed tables, read by symbol from the disc's executable and DATA/*.PRG, their
// Shift-JIS decoded as Python's cp932 codec does (cp932.inc, generated from it), each string's
// trailing padding worked out as the tool does so packing can reproduce the layout.
#include "assets/ccs.h"
#include "assets/elf.h"
#include "assets/json.h"
#include "assets/language.h"
#include "include/pc_exec_assets.h"
#include "pc_language.h"

#include "ps2/cdvd.h"
#include "ps2/memory.h"
#include "ps2/ps2_log.h"
#include "ps2/status.h"

#include <cstddef>
#include <algorithm>
#include <regex>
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
int unpack_text_native(const std::filesystem::path& out);
int patch_text_native(const std::string& unit, const Json& tables);
namespace {
bool registry_has_types();
}
}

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
std::string decode(const Str& raw, bool native = false)
{
    std::string out;
    size_t i = 0;
    auto lead = [](uint8_t b) { return (b >= 0x81 && b <= 0x9F) || (b >= 0xE0 && b <= 0xFC); };
    while (i < raw.size()) {
        if (int bytes = native ? PC_Utf8Length(raw.c_str() + i) : 0) {
            out.append(raw, i, bytes);
            i += bytes;
            continue;
        }
        uint8_t b = static_cast<uint8_t>(raw[i]);
        size_t width = lead(b) && i + 1 < raw.size() ? 2 : 1;
        int cp = -1;
        if (width == 1) {
            cp = kCp932Single[b];
        }
        else {
            cp = PC_LegacyPair(raw.c_str() + i);
            if (!cp) {
                cp = -1;
            }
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
        auto end = std::find(data.begin() + static_cast<std::ptrdiff_t>(position), data.end(), 0);
        if (end == data.end()) {
            throw std::runtime_error("an unterminated string");
        }
        lines.emplace_back(data.begin() + static_cast<std::ptrdiff_t>(position), end);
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

std::vector<std::string> words(const char* s);

struct ParamDef {
    std::string unit;
    const char* overlay;
    std::vector<ParamTable> tables;
    bool boundary = true;
};

// text.py's ParamUnits: each unit's tables and their fields.
std::vector<ParamDef> param_defs()
{
    std::vector<ParamDef> defs;
    auto params = [&](std::string name, const char* overlay, std::vector<ParamTable> tables, bool boundary = true) {
        defs.push_back({ name, overlay, tables, boundary });
    };
    auto tables_of = [](const std::vector<std::string>& names, const std::vector<F>& fields) {
        std::vector<ParamTable> t;
        for (const std::string& n : names) {
            t.push_back({ n, fields });
        }
        return t;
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
    return defs;
}

std::vector<F> enemy_schema()
{
    for (const ParamDef& d : param_defs()) {
        for (const ParamTable& t : d.tables) {
            if (t.table == "enemyTbl") {
                return t.fields;
            }
        }
    }
    return {};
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
        for (int32_t offset : { 0x20, 0x34 }) {
            auto c = copies.find(static_cast<int32_t>(i) + offset);
            rp.push(c != copies.end() ? Json(static_cast<long long>(c->second)) : Json());
            if (c == copies.end() && !std::all_of(raw.begin() + offset, raw.begin() + offset + 20, [](uint8_t b) { return b == 0; })) {
                throw std::runtime_error(mails_name + ": a reply not copied from " + replies_name);
            }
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
    return Str(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(n));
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
                    v.raw.assign(raw.begin() + static_cast<std::ptrdiff_t>(p), raw.begin() + static_cast<std::ptrdiff_t>(p + static_cast<size_t>(size)));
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
                return Json(decode(Str(v.raw.begin(), v.raw.begin() + static_cast<std::ptrdiff_t>(z))));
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

// Native text is UTF-8 except for the legacy controller and server symbols.
std::string decode_game_text(const std::string& game)
{
    return decode(game, true);
}

std::string Decode_CP932(const std::string& raw)
{
    return decode(raw);
}

// text.unpack: TEXT/<unit>.json for every unit. The count written.
int unpack_text(const fs::path& out)
{
    // The four-volume tree: the game's own tables, by their registries (unpack_text_native below).
    // What follows reads Infection's executable by symbol.
    if (!registry_has_types()) {
        ps2_log("[assets] TEXT: the registries carry no types (run tools/gen_text_registry.py)");
    }
    else {
        return unpack_text_native(out);
    }
    ps2::status_set("Unpacking text, tables and fonts");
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
    for (const ParamDef& d : param_defs()) {
        params(d.unit, d.overlay, d.tables, d.boundary);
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
        flatten(enemy_schema(), layout);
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

// ---- Patching the game's tables from an edited TEXT/<unit>.json (the asset overlay) ----

#include "pc_text.h"

namespace assets {

namespace {

struct Registry {
    std::map<std::string, std::map<std::string, PcTextTable>> units;
};

Registry& registry()
{
    static Registry r; // (game files register during static initialisation: built on first use)
    return r;
}

// Whether the game's registries carry their tables' types (tools/gen_text_registry.py)
bool registry_has_types()
{
    for (const auto& [unit, tables] : registry().units) {
        for (const auto& [name, t] : tables) {
            if (t.type) {
                return true;
            }
        }
    }
    return false;
}

// A table any text unit registers, by name (a pointer field's target).
void* any_registered_table(const std::string& name)
{
    for (const auto& [unit, tables] : registry().units) {
        if (unit == "font") {
            continue; // (not text: never a field's target)
        }
        auto t = tables.find(name);
        if (t != tables.end()) {
            return t->second.address;
        }
    }
    return nullptr;
}


// Shift-JIS from UTF-8 (text.encode): «XX» / «XXXX» give raw bytes.
const std::map<uint32_t, std::string>& cp932_reverse()
{
    static const std::map<uint32_t, std::string> m = [] {
        std::map<uint32_t, std::string> r;
        for (int b = 0; b < 256; b++) {
            if (kCp932Single[b] >= 0) {
                r.emplace(static_cast<uint32_t>(kCp932Single[b]), std::string(1, static_cast<char>(b)));
            }
        }
        for (int lead = 0; lead < 60; lead++) {
            for (int trail = 0; trail < 256; trail++) {
                unsigned short cp = kCp932Pair[lead * 256 + trail];
                if (cp) {
                    char l = static_cast<char>(lead < 31 ? 0x81 + lead : 0xE0 + lead - 31);
                    r.emplace(cp, std::string { l, static_cast<char>(trail) });
                }
            }
        }
        return r;
    }();
    return m;
}

std::string encode(const std::string& utf8, bool native = false)
{
    std::string out;
    for (size_t i = 0; i < utf8.size();) {
        if (utf8.compare(i, 2, "\xC2\xAB") == 0) {
            size_t close = utf8.find("\xC2\xBB", i + 2);
            std::string hex = close == std::string::npos ? "" : utf8.substr(i + 2, close - i - 2);
            if ((hex.size() == 2 || hex.size() == 4) && hex.find_first_not_of("0123456789ABCDEF") == std::string::npos) {
                for (size_t k = 0; k < hex.size(); k += 2) {
                    out += static_cast<char>(std::stoi(hex.substr(k, 2), nullptr, 16));
                }
                i = close + 2;
                continue;
            }
        }
        if (native) {
            int bytes = static_cast<unsigned char>(utf8[i]) < 0x80 ? 1 : PC_Utf8Length(utf8.c_str() + i);
            if (!bytes) {
                throw std::runtime_error("invalid UTF-8 in game text");
            }
            out.append(utf8, i, bytes);
            i += bytes;
            continue;
        }
        uint8_t c = static_cast<uint8_t>(utf8[i]);
        uint32_t cp;
        int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        cp = n == 1 ? c : n == 2 ? c & 0x1F : n == 3 ? c & 0x0F : c & 0x07;
        for (int k = 1; k < n && i + k < utf8.size(); k++) {
            cp = cp << 6 | (static_cast<uint8_t>(utf8[i + k]) & 0x3F);
        }
        auto it = cp932_reverse().find(cp);
        if (it == cp932_reverse().end()) {
            throw std::runtime_error("a character Shift-JIS can't hold: " + utf8.substr(i, n));
        }
        out += it->second;
        i += n;
    }
    return out;
}

// A string kept for the game: the bytes and the C literal's terminating NUL.
char* keep(const std::string& bytes)
{
    char* p = new char[bytes.size() + 1];
    std::memcpy(p, bytes.data(), bytes.size());
    p[bytes.size()] = 0;
    return p;
}

// string_literal: lines joined by NUL, the padding's NULs after.
char* string_value_bytes(const Json& v)
{
    if (v.is_null()) {
        return nullptr;
    }
    std::vector<std::string> lines;
    size_t pad = 0;
    if (v.is_object()) {
        for (const Json& l : v.at("lines").items()) {
            lines.push_back(l.str());
        }
        pad = v.has("pad") ? static_cast<size_t>(v.at("pad").as_int()) : 0;
    }
    else if (v.is_array()) {
        for (const Json& l : v.items()) {
            lines.push_back(l.str());
        }
    }
    else {
        lines.push_back(v.str());
    }
    std::string bytes;
    for (size_t i = 0; i < lines.size(); i++) {
        if (i) {
            bytes += '\0';
        }
        bytes += encode(lines[i]);
    }
    bytes.append(pad, '\0');
    return keep(bytes);
}

// The C layout of a schema for this build (natural alignment, the port's pointer size).
struct Layout {
    size_t size = 0, align = 1;
};

Layout field_layout(const F& f);

Layout struct_layout(const std::vector<F>& fields)
{
    Layout l;
    for (const F& f : fields) {
        Layout fl = field_layout(f);
        l.size = ceil_to(l.size, fl.align) + fl.size;
        l.align = std::max(l.align, fl.align);
    }
    l.size = ceil_to(l.size, l.align);
    return l;
}

Layout scalar_layout(char k, const std::string& kind)
{
    switch (k) {
    case 's': case 'p': return { sizeof(void*), alignof(void*) };
    case 'h': return { 2, 2 };
    case 'b': return { 1, 1 };
    case 'a': case 'x': return { static_cast<size_t>(std::atoi(kind.c_str() + 1)), 1 };
    case 'z': return { 0, 1 }; // (a gap in the PS2's layout, no member in the port's)
    default: return { 4, 4 };
    }
}

Layout field_layout(const F& f)
{
    if (f.kind.empty()) {
        return struct_layout(f.sub);
    }
    Layout l = scalar_layout(f.kind[0], f.kind);
    if (f.count) {
        l.size *= static_cast<size_t>(f.count);
    }
    return l;
}

void write_int(uint8_t* p, char k, int64_t v)
{
    if (k == 'h') {
        int16_t x = static_cast<int16_t>(v);
        std::memcpy(p, &x, 2);
    }
    else if (k == 'b') {
        *p = static_cast<uint8_t>(v);
    }
    else {
        int32_t x = static_cast<int32_t>(v);
        std::memcpy(p, &x, 4);
    }
}

int64_t tag_value(const Json& v)
{
    if (v.is_string()) {
        const std::string& s = v.str();
        uint32_t x = 0;
        for (size_t i = 0; i < 4 && i < s.size(); i++) {
            x = x << 8 | static_cast<uint8_t>(s[i]);
        }
        return static_cast<int32_t>(x);
    }
    return v.as_int();
}

// A pointer field (kind 'p'): when the JSON names a table the game registers (an NPC's dialogue
// table, "weaponMsg"), it points there; null points nowhere; anything else (a function, an
// animation table: code, not registered data) is left as compiled. True when written.
bool write_pointer(uint8_t* q, const Json& v)
{
    void* target = nullptr;
    if (v.is_string()) {
        target = any_registered_table(v.str());
        if (!target) {
            return false;
        }
    }
    else if (!v.is_null()) {
        return false;
    }
    std::memcpy(q, &target, sizeof target);
    return true;
}

// Writes a record of `fields` from `row` at p (pointer fields by the tables they name, else as they are).
void write_record(uint8_t* p, const std::vector<F>& fields, const Json& row)
{
    size_t offset = 0;
    for (const F& f : fields) {
        Layout fl = field_layout(f);
        offset = ceil_to(offset, fl.align);
        uint8_t* at = p + offset;
        if (f.kind.empty()) {
            write_record(at, f.sub, row.at(f.name));
        }
        else if (f.kind[0] == 'p' && f.count == 0) {
            if (const Json* v = row.find(f.name)) {
                write_pointer(at, *v);
            }
        }
        else if (f.kind[0] == 'p' || f.kind[0] == 'x' || f.kind[0] == 'z') {
            // (an array of symbols, padding, or a PS2-only gap: left as compiled)
        }
        else {
            char k = f.kind[0];
            auto one = [&](uint8_t* q, const Json& v) {
                switch (k) {
                case 's': {
                    char* s = string_value_bytes(v);
                    std::memcpy(q, &s, sizeof s);
                    break;
                }
                case 'p': break; // (a symbol: left as compiled)
                case 'c': write_int(q, 'i', tag_value(v)); break;
                case 'f': {
                    float x = static_cast<float>(v.as_double());
                    std::memcpy(q, &x, 4);
                    break;
                }
                case 'a': {
                    std::string b = encode(v.str());
                    size_t n = static_cast<size_t>(std::atoi(f.kind.c_str() + 1));
                    std::memset(q, 0, n);
                    std::memcpy(q, b.data(), std::min(n, b.size()));
                    break;
                }
                case 'x': break;
                case 'z': write_int(q, 'i', 0); break;
                default: write_int(q, k, v.as_int()); break;
                }
            };
            if (k == 'x' || k == 'z') {
                one(at, Json());
            }
            else if (f.count) {
                Layout el = scalar_layout(k, f.kind);
                const Json& a = row.at(f.name);
                for (int i = 0; i < f.count; i++) {
                    one(at + static_cast<size_t>(i) * el.size, a[static_cast<size_t>(i)]);
                }
            }
            else {
                one(at, row.at(f.name));
            }
        }
        offset += fl.size;
    }
}

struct Patcher {
    const std::map<std::string, PcTextTable>* tables = nullptr;
    std::string unit;
    int patched = 0, skipped = 0;

    // The table's memory if it holds `count` elements of `element` bytes.
    uint8_t* table(const std::string& name, size_t element, size_t count)
    {
        auto it = tables->find(name);
        if (it == tables->end()) {
            ps2_log("[assets] TEXT/%s: %s isn't in the game", unit.c_str(), name.c_str());
            skipped++;
            return nullptr;
        }
        if (!element || count != it->second.bytes / element || it->second.bytes % element) {
            ps2_log("[assets] TEXT/%s: skipping %s (%zu bytes, requested %zu entries of %zu)", unit.c_str(), name.c_str(),
                it->second.bytes, count, element);
            skipped++;
            return nullptr;
        }
        patched++;
        return static_cast<uint8_t*>(it->second.address);
    }
};

void patch_messages(Patcher& pt, const Json& tables)
{
    std::vector<F> f = { fs_("mode", "i"), fs_("name", "s"), fs_("text", "s") };
    Layout l = struct_layout(f);
    for (const auto& [name, rows] : tables.members()) {
        if (rows.is_object()) {
            continue; // (a pointer table: the tables it lists keep their places)
        }
        uint8_t* base = pt.table(name, l.size, rows.size());
        if (!base) {
            continue;
        }
        for (size_t i = 0; i < rows.size(); i++) {
            const Json& row = rows[i];
            Json rec = Json::object();
            rec.set("mode", row.at("mode"));
            rec.set("name", row.at("name"));
            write_record(base + i * l.size, { fs_("mode", "i"), fs_("name", "s") }, rec);
            char* text = nullptr;
            if (!row.at("lines").is_null()) {
                std::string bytes;
                const Json& lines = row.at("lines");
                for (size_t k = 0; k < 3; k++) {
                    bytes += (k < lines.size() ? encode(lines[k].str()) : std::string()) + '\0';
                }
                text = keep(bytes);
            }
            size_t off = ceil_to(ceil_to(4, alignof(void*)) + sizeof(void*), alignof(void*));
            std::memcpy(base + i * l.size + off, &text, sizeof text);
        }
    }
}

// mail_strings' body: the lines' NUL-terminated text, the last NUL the literal's own, then the padding.
char* body_bytes(const Json& row)
{
    if (row.at("lines").is_null()) {
        return nullptr;
    }
    std::string bytes;
    for (const Json& l : row.at("lines").items()) {
        bytes += encode(l.str()) + '\0';
    }
    if (!bytes.empty()) {
        bytes.pop_back();
    }
    bytes.append(row.has("pad") ? static_cast<size_t>(row.at("pad").as_int()) : 0, '\0');
    return keep(bytes);
}

void patch_mail(Patcher& pt, const Json& tables, const std::string& replies_name, const std::string& mails_name)
{
    std::vector<F> reply = { fs_("mailFlg", "i"), fs_("title", "s"), fs_("from", "s"), fs_("count", "i"), fs_("body", "p") };
    std::vector<F> mail = { fs_("NO", "i"), fs_("reFlg", "i"), fs_("mailFlg", "i"), fs_("title", "s"), fs_("from", "s"), fs_("fromNO", "i"), fs_("count", "i"),
        fs_("body", "p"), fn("r0", reply), fn("r1", reply) };
    Layout rl = struct_layout(reply), ml = struct_layout(mail);
    auto body_offset = [](const std::vector<F>& fields) {
        size_t o = 0;
        for (const F& f : fields) {
            Layout l = field_layout(f);
            o = ceil_to(o, l.align);
            if (f.name == "body") {
                return o;
            }
            o += l.size;
        }
        return o;
    };
    const Json& replies = tables.at(replies_name);
    const Json& mails = tables.at(mails_name);
    uint8_t* rbase = pt.table(replies_name, rl.size, replies.size());
    if (rbase) {
        for (size_t i = 0; i < replies.size(); i++) {
            Json rec = replies[i];
            rec.set("count", static_cast<long long>(rec.at("lines").is_null() ? 0 : rec.at("lines").size()));
            write_record(rbase + i * rl.size, reply, rec);
            char* body = body_bytes(replies[i]);
            std::memcpy(rbase + i * rl.size + body_offset(reply), &body, sizeof body);
        }
    }
    uint8_t* mbase = pt.table(mails_name, ml.size, mails.size());
    if (mbase && rbase) {
        size_t r0 = 0;
        for (const F& f : mail) {
            Layout l = field_layout(f);
            r0 = ceil_to(r0, l.align);
            if (f.name == "r0") {
                break;
            }
            r0 += l.size;
        }
        for (size_t i = 0; i < mails.size(); i++) {
            const Json& row = mails[i];
            Json rec = row;
            rec.set("count", static_cast<long long>(row.at("lines").is_null() ? 0 : row.at("lines").size()));
            uint8_t* p = mbase + i * ml.size;
            write_record(p, { fs_("NO", "i"), fs_("reFlg", "i"), fs_("mailFlg", "i"), fs_("title", "s"), fs_("from", "s"), fs_("fromNO", "i"), fs_("count", "i") }, rec);
            char* body = body_bytes(row);
            std::memcpy(p + body_offset(mail), &body, sizeof body);
            // The replies a mail offers: copies of the reply table's (as the static initialiser made them).
            for (int k = 0; k < 2; k++) {
                const Json& index = row.at("replies")[static_cast<size_t>(k)];
                uint8_t* slot = p + r0 + static_cast<size_t>(k) * rl.size;
                if (index.is_null()) {
                    std::memset(slot, 0, rl.size);
                }
                else {
                    if (index.as_int() < 0 || static_cast<size_t>(index.as_int()) >= replies.size()) {
                        throw std::runtime_error(mails_name + ": reply " + std::to_string(index.as_int()) + " isn't one of the " + std::to_string(replies.size()) + " replies");
                    }
                    std::memcpy(slot, rbase + static_cast<size_t>(index.as_int()) * rl.size, rl.size);
                }
            }
        }
    }
}

void patch_board(Patcher& pt, const Json& tables, const std::string& posts_name, const std::string& threads_name)
{
    std::vector<F> post = { fs_("dateindex", "i"), fs_("title", "s"), fs_("transname", "s"), fs_("count", "i"), fs_("body", "p") };
    std::vector<F> thread = { fs_("title", "s"), fs_("first", "p"), fs_("msgNum", "i") };
    Layout pl = struct_layout(post), tl = struct_layout(thread);
    const Json& posts = tables.at(posts_name);
    const Json& threads = tables.at(threads_name);
    uint8_t* pbase = pt.table(posts_name, pl.size, posts.size());
    if (pbase) {
        size_t body_at = ceil_to(ceil_to(ceil_to(4, alignof(void*)) + 2 * sizeof(void*), 4) + 4, alignof(void*));
        for (size_t i = 0; i < posts.size(); i++) {
            Json rec = posts[i];
            rec.set("count", static_cast<long long>(rec.at("lines").is_null() ? 0 : rec.at("lines").size()));
            write_record(pbase + i * pl.size, post, rec);
            char* body = body_bytes(posts[i]);
            std::memcpy(pbase + i * pl.size + body_at, &body, sizeof body);
        }
    }
    uint8_t* tbase = pt.table(threads_name, tl.size, threads.size());
    if (tbase && pbase) {
        for (size_t i = 0; i < threads.size(); i++) {
            write_record(tbase + i * tl.size, thread, threads[i]);
            const Json& first = threads[i].at("msgList");
            if (!first.is_null() && (first.as_int() < 0 || static_cast<size_t>(first.as_int()) >= posts.size())) {
                throw std::runtime_error(threads_name + ": post " + std::to_string(first.as_int()) + " isn't one of the " + std::to_string(posts.size()) + " posts");
            }
            uint8_t* target = first.is_null() ? nullptr : pbase + static_cast<size_t>(first.as_int()) * pl.size;
            std::memcpy(tbase + i * tl.size + sizeof(void*), &target, sizeof target);
        }
    }
}

void patch_strings(Patcher& pt, const Json& tables, const std::set<std::string>& shapes)
{
    for (const auto& [name, value] : tables.members()) {
        std::vector<const Json*> list;
        if (value.is_object() && value.has("string")) {
            list.push_back(&value.at("string"));
        }
        else if (shapes.count(name)) {
            for (const Json& row : value.items()) {
                for (const Json& v : row.items()) {
                    list.push_back(&v);
                }
            }
        }
        else {
            for (const Json& v : value.items()) {
                list.push_back(&v);
            }
        }
        uint8_t* base = pt.table(name, sizeof(char*), list.size());
        if (!base) {
            continue;
        }
        for (size_t i = 0; i < list.size(); i++) {
            char* str = string_value_bytes(*list[i]);
            std::memcpy(base + i * sizeof(char*), &str, sizeof str);
        }
    }
}

void patch_params(Patcher& pt, const Json& tables, const std::vector<ParamTable>& defs)
{
    for (const ParamTable& t : defs) {
        const Json* rows = tables.find(t.table);
        if (!rows) {
            continue;
        }
        Layout l = struct_layout(t.fields);
        uint8_t* base = pt.table(t.table, l.size, rows->size());
        if (!base) {
            continue;
        }
        for (size_t i = 0; i < rows->size(); i++) {
            write_record(base + i * l.size, t.fields, (*rows)[i]);
        }
    }
}

void patch_mixed(Patcher& pt, const Json& tables, const std::vector<Decl>& decls)
{
    for (const Decl& d : decls) {
        const Json* value = tables.find(d.name);
        if (!value) {
            continue;
        }
        std::vector<F> fields = schema(d.cls);
        Layout l = struct_layout(fields);
        std::vector<Json> rows;
        if (d.count >= 0) {
            for (const Json& r : value->items()) {
                rows.push_back(r);
            }
        }
        else {
            rows.push_back(*value);
        }
        if (d.cls == "int" || d.cls == "char*") {
            for (Json& r : rows) {
                Json o = Json::object();
                o.set("value", r);
                r = o;
            }
        }
        uint8_t* base = pt.table(d.name, l.size, rows.size());
        if (!base) {
            continue;
        }
        for (size_t i = 0; i < rows.size(); i++) {
            write_record(base + i * l.size, fields, rows[i]);
        }
    }
}

// item_tables.parse: a label's (category, index).
std::pair<int, int> parse_code(const Json& v)
{
    std::string code = v.str().substr(0, v.str().find(' '));
    const char* letters = "123456HAGBRDUXTE";
    const char* at = code.size() == 4 ? std::strchr(letters, code[0]) : nullptr;
    if (!at || code[1] < '0' || code[1] > '9') {
        throw std::runtime_error(v.str() + " is not an item code");
    }
    return { static_cast<int>(at - letters), std::atoi(code.c_str() + 1) };
}

void patch_items(Patcher& pt, const Json& tables, const std::string& unit)
{
    for (const auto& [name, value] : tables.members()) {
        // Flatten nested lists of entries (each entry: a string, null, a number, or a [label, switch] pair).
        std::vector<const Json*> flat;
        std::function<void(const Json&, bool)> walk = [&](const Json& v, bool top) {
            if (v.is_array() && (top || !(v.size() == 2 && v[0].is_string() && v[1].is_number()))) {
                for (const Json& x : v.items()) {
                    walk(x, false);
                }
            }
            else {
                flat.push_back(&v);
            }
        };
        walk(value, true);
        if (flat.empty()) {
            continue;
        }
        const Json& sample = *flat.front();
        // The kind: from the unit's declarations as item_tables.py names them.
        std::string kind;
        if (unit == "tradelst") {
            kind = name.find("RateTbl") != std::string::npos ? "short" : name.find("tpcTradeList") != std::string::npos ? "stack" : "trade";
        }
        else if (unit == "charitem") {
            kind = "stack";
        }
        else if (unit == "fetbl") {
            kind = name == "feTbl" || name == "vol1_feTbl" ? "lookup" : "equipment";
        }
        else if (unit == "enelist") {
            kind = name == "ccEnemyListInfo" ? "lookup" : "enemy";
        }
        else {
            bool lookup = sample.is_string() && sample.str().find(' ') == std::string::npos && !(sample.str().size() == 4 && std::isdigit(static_cast<unsigned char>(sample.str()[1])));
            kind = lookup ? "lookup" : "item";
        }
        if (kind == "lookup") {
            continue; // (pointers to the lists: as compiled)
        }
        size_t element = kind == "short" || kind == "equipment" ? 2 : kind == "trade" ? 8 : 4;
        uint8_t* base = pt.table(name, element, flat.size());
        if (!base) {
            continue;
        }
        for (size_t i = 0; i < flat.size(); i++) {
            const Json& v = *flat[i];
            uint8_t* p = base + i * element;
            auto stack = [&](const Json& label) {
                int16_t index = -1;
                int8_t category = -1, count = 0;
                if (!label.is_null()) {
                    auto [c, idx] = parse_code(label);
                    std::string s = label.str();
                    size_t x = s.find(" x");
                    count = static_cast<int8_t>(x == std::string::npos ? 0 : std::atoi(s.c_str() + x + 2));
                    category = static_cast<int8_t>(c);
                    index = static_cast<int16_t>(idx);
                }
                std::memcpy(p, &index, 2);
                p[2] = static_cast<uint8_t>(category);
                p[3] = static_cast<uint8_t>(count);
            };
            if (kind == "item") {
                int32_t code = -1;
                if (!v.is_null()) {
                    auto [c, idx] = parse_code(v);
                    code = c << 16 | idx;
                }
                std::memcpy(p, &code, 4);
            }
            else if (kind == "equipment") {
                write_int(p, 'h', parse_code(v).second);
            }
            else if (kind == "enemy") {
                write_int(p, 'i', std::atoi(v.str().c_str()));
            }
            else if (kind == "short") {
                write_int(p, 'h', v.as_int());
            }
            else if (kind == "stack") {
                stack(v);
            }
            else { // trade
                stack(v.is_null() ? Json() : v[0]);
                write_int(p + 4, 'i', v.is_null() ? 0 : v[1].as_int());
            }
        }
    }
}

} // namespace

// Native text uses the same «XX» and «XXXX» byte escapes as TEXT/<unit>.json.
bool encode_game_text(const std::string& utf8, std::string* out)
{
    try {
        *out = encode(utf8, true);
        return true;
    }
    catch (const std::exception&) {
        return false;
    }
}

// The asset overlay's text: every TEXT/<unit>.json of DIR changed since the tree was unpacked, written
// into the game's tables. The count of tables patched.
int patch_text(const fs::path& dir)
{
    std::error_code ec;
    fs::path text = dir / "TEXT";
    if (!fs::is_directory(text, ec)) {
        return 0;
    }
    fs::file_time_type baseline = fs::file_time_type::min();
    for (const fs::path& p : { dir / "DATA" / "DATA.BIN.json", dir / "iso" / "layout.json" }) {
        if (fs::exists(p, ec)) {
            baseline = std::max(baseline, fs::last_write_time(p, ec));
        }
    }
    std::map<std::string, fs::path> units;
    for (const fs::directory_entry& e : fs::directory_iterator(text, ec)) {
        if (e.path().extension() == ".json" && tree_edited(dir, e.path(), baseline)) {
            units[e.path().stem().string()] = e.path();
        }
    }
    return patch_text_with(units);
}

int patch_text_with(const std::map<std::string, fs::path>& units)
{
    int total = 0;
    std::map<std::string, std::vector<ParamTable>> params;
    for (const ParamDef& d : param_defs()) {
        params[d.unit] = d.tables;
    }
    for (const auto& [unit, file] : units) {
        auto reg = registry().units.find(unit);
        if (reg == registry().units.end()) {
            ps2_log("[assets] TEXT/%s.json: no such unit in the game", unit.c_str());
            continue;
        }
        Patcher pt;
        pt.tables = &reg->second;
        pt.unit = unit;
        // The unit's tables as they were: put back whole if its file turns out malformed partway,
        // so a unit is patched entirely or not at all (no half-applied text).
        std::vector<std::pair<PcTextTable, std::vector<uint8_t>>> before;
        for (const auto& [name, t] : reg->second) {
            const uint8_t* p = static_cast<const uint8_t*>(t.address);
            before.push_back({ t, std::vector<uint8_t>(p, p + t.bytes) });
        }
        try {
            std::ifstream f(file, std::ios::binary);
            Json tables = parse(std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()));
            if (registry_has_types()) {
                int n = patch_text_native(unit, tables);
                if (n >= 0) {
                    ps2_log("[assets] TEXT/%s.json: %d values changed", unit.c_str(), n);
                    total += n > 0 ? 1 : 0;
                }
                continue;
            }
            if (unit == "strmsg" || unit == "evmsg" || unit == "msgtbl") {
                patch_messages(pt, tables);
            }
            else if (unit == "mailtbl") {
                patch_mail(pt, tables, "ReMail", "MailTbl");
            }
            else if (unit == "mailtblp") {
                patch_mail(pt, tables, "ReMailp", "MailTblp");
            }
            else if (unit == "bbsmsg") {
                patch_board(pt, tables, "bbsMsgTbl", "bbsThreadTbl");
            }
            else if (unit == "bbsmsgP") {
                patch_board(pt, tables, "bbsMsgTblP", "bbsThreadTblP");
            }
            else if (unit == "menumsg") {
                patch_strings(pt, tables, { "dataDrainEvolutionStr", "statusMenuHelp" });
            }
            else if (unit == "spcchat") {
                std::set<std::string> shapes;
                for (const std::string& w : words("chatCmdAcceptMessages chatCmdUseAllAttackSkillAcceptMessages enteredFieldMessages victoryMessages "
                                                  "neutralMessages bullMessages dashForEnemyMessages timidMessages smallDamagedMessages damagedMessages "
                                                  "fatalDamagedMessages attackSmallHitMessages attackHitMessages attackFatalHitMessages reencounterMessages "
                                                  "walkingTalkMessages")) {
                    shapes.insert(w);
                }
                patch_strings(pt, tables, shapes);
            }
            else if (unit == "rtownnpc") {
                patch_strings(pt, tables, {});
            }
            else if (unit == "loaddisp") {
                patch_strings(pt, tables, { "townNameTbl" });
            }
            else if (unit == "book") {
                patch_mixed(pt, tables, book_decls());
            }
            else if (unit == "world_man") {
                patch_mixed(pt, tables, world_decls());
            }
            else if (params.count(unit)) {
                patch_params(pt, tables, params[unit]);
            }
            else {
                patch_items(pt, tables, unit);
            }
        }
        catch (const std::exception& ex) {
            for (const auto& [t, bytes] : before) {
                std::memcpy(t.address, bytes.data(), bytes.size());
            }
            ps2_log("[assets] TEXT/%s.json: %s (the unit left as it was)", unit.c_str(), ex.what());
            pt.patched = 0;
        }
        ps2_log("[assets] TEXT/%s.json: %d tables patched%s", unit.c_str(), pt.patched, pt.skipped ? " (some skipped: above)" : "");
        total += pt.patched;
    }
    return total;
}

} // namespace assets

namespace assets {
void* registered_table(const std::string& unit, const std::string& name, size_t* bytes)
{
    auto u = registry().units.find(unit);
    if (u == registry().units.end()) {
        return nullptr;
    }
    auto t = u->second.find(name);
    if (t == u->second.end()) {
        return nullptr;
    }
    *bytes = t->second.bytes;
    return t->second.address;
}
std::vector<RegisteredTable> registered_tables(const std::string& unit)
{
    std::vector<RegisteredTable> out;
    auto u = registry().units.find(unit);
    if (u != registry().units.end()) {
        for (const auto& [name, t] : u->second) {
            out.push_back({ name, t.address, t.bytes });
        }
    }
    return out;
}
} // namespace assets


// ---- The game's own tables, by their registries' types (the four-volume tree) ----
//
// tools/gen_text_registry.py registers every text and data table of the game's source with its
// type, the PC layout of the structs it uses, and its string literals' lengths. TEXT/<unit>.json
// (a unit per source file) is read from the tables as the game holds them, and written back the
// same way: a table as a list (of rows: objects by field name), strings as text or, when they hold
// several NUL-separated lines, lists of lines; pointers to other tables (or rows of them) by name
// ("evMsgM101", "rtpcChat[3]").

namespace assets {

namespace {

struct TypeInfo {
    size_t size = 0;
    std::vector<PcTextField> fields;
};

std::map<std::string, TypeInfo>& types()
{
    static std::map<std::string, TypeInfo> t;
    return t;
}

std::map<std::string, std::vector<std::string>>& table_order()
{
    static std::map<std::string, std::vector<std::string>> o; // unit -> tables in source order
    return o;
}

size_t number_size(char k)
{
    switch (k) {
    case 'b':
    case 'B':
        return 1;
    case 'h':
    case 'H':
        return 2;
    case 'q':
    case 'Q':
    case 'd':
        return 8;
    default:
        return 4;
    }
}

// An int field holding four letters ('R000', the items' codes)
bool is_code_field(const PcTextField& f)
{
    return (f.kind == 'i' || f.kind == 'I') && f.name && std::strcmp(f.name, "code") == 0;
}

bool is_number_kind(char k)
{
    return std::strchr("bBhHiIqQfd", k) != nullptr;
}

Json read_number(const uint8_t* p, char k)
{
    switch (k) {
    case 'b': return Json(static_cast<long long>(static_cast<int8_t>(*p)));
    case 'B': return Json(static_cast<long long>(*p));
    case 'h': { int16_t v; std::memcpy(&v, p, 2); return Json(static_cast<long long>(v)); }
    case 'H': { uint16_t v; std::memcpy(&v, p, 2); return Json(static_cast<long long>(v)); }
    case 'I': { uint32_t v; std::memcpy(&v, p, 4); return Json(static_cast<long long>(v)); }
    case 'q': case 'Q': { int64_t v; std::memcpy(&v, p, 8); return Json(static_cast<long long>(v)); }
    case 'f': { float v; std::memcpy(&v, p, 4); return Json(static_cast<double>(v)); }
    case 'd': { double v; std::memcpy(&v, p, 8); return Json(v); }
    default: { int32_t v; std::memcpy(&v, p, 4); return Json(static_cast<long long>(v)); }
    }
}

void write_number(uint8_t* p, char k, const Json& v)
{
    switch (k) {
    case 'b': case 'B': { uint8_t x = static_cast<uint8_t>(v.as_int()); *p = x; break; }
    case 'h': case 'H': { int16_t x = static_cast<int16_t>(v.as_int()); std::memcpy(p, &x, 2); break; }
    case 'q': case 'Q': { int64_t x = v.as_int(); std::memcpy(p, &x, 8); break; }
    case 'f': { float x = static_cast<float>(v.as_double()); std::memcpy(p, &x, 4); break; }
    case 'd': { double x = v.as_double(); std::memcpy(p, &x, 8); break; }
    default: { int32_t x = static_cast<int32_t>(v.as_int()); std::memcpy(p, &x, 4); break; }
    }
}

// The names TEXT/*.json gives some fields (the decomp's tools' and IMOQ Studio's): messages'
std::string field_alias(const std::string& type, const char* name)
{
    if (type == "ccEvMsgData" || type == "ccMsgData") {
        if (!std::strcmp(name, "emode")) {
            return "mode";
        }
        if (!std::strcmp(name, "str")) {
            return "lines";
        }
    }
    return name;
}

// Where tables are, for pointers by name: start -> (end, name, element size)
struct Ref {
    uintptr_t end;
    std::string name;
    size_t elem;
};

size_t element_size(const PcTextTable& t)
{
    if (!t.type) {
        return 1;
    }
    std::string ty = t.type;
    if (ty.rfind("T:", 0) == 0) {
        auto it = types().find(ty.substr(2));
        return it == types().end() || !it->second.size ? 1 : it->second.size;
    }
    if (ty == "s" || ty == "p" || ty.rfind("P:", 0) == 0) {
        return sizeof(void*);
    }
    return ty.size() == 1 && is_number_kind(ty[0]) ? number_size(ty[0]) : 1;
}

std::map<uintptr_t, Ref> ref_index()
{
    std::map<uintptr_t, Ref> r;
    for (const auto& [unit, tables] : registry().units) {
        if (unit == "font") {
            continue;
        }
        for (const auto& [name, t] : tables) {
            uintptr_t a = reinterpret_cast<uintptr_t>(t.address);
            r[a] = { a + t.bytes, name, element_size(t) };
        }
    }
    return r;
}

Json ref_json(const void* p, const std::map<uintptr_t, Ref>& refs)
{
    if (!p) {
        return Json();
    }
    uintptr_t a = reinterpret_cast<uintptr_t>(p);
    auto it = refs.upper_bound(a);
    if (it != refs.begin()) {
        --it;
        if (a < it->second.end) {
            size_t off = a - it->first;
            if (!off) {
                return Json(it->second.name);
            }
            if (off % it->second.elem == 0) {
                return Json(it->second.name + "[" + std::to_string(off / it->second.elem) + "]");
            }
            return Json(it->second.name + "+" + std::to_string(off));
        }
    }
    return Json("?"); // (somewhere no registered table is: kept as it is when written back)
}

const void* ref_address(const Json& v, const std::map<std::string, std::pair<uintptr_t, size_t>>& by_name, bool* known)
{
    *known = true;
    if (v.is_null()) {
        return nullptr;
    }
    std::string s = v.str();
    if (s == "?") {
        *known = false;
        return nullptr;
    }
    size_t cut = s.find_first_of("[+");
    std::string name = s.substr(0, cut);
    auto it = by_name.find(name);
    if (it == by_name.end()) {
        throw std::runtime_error("no table named " + name);
    }
    uintptr_t a = it->second.first;
    if (cut != std::string::npos) {
        long long n = std::stoll(s.substr(cut + 1));
        a += s[cut] == '[' ? static_cast<uintptr_t>(n) * it->second.second : static_cast<uintptr_t>(n);
    }
    return reinterpret_cast<const void*>(a);
}

// Walks a table's values in memory order, as the generator's lengths run
struct Reader {
    const PcTextTable& table;
    const std::map<uintptr_t, Ref>& refs;
    size_t next = 0; // (the next string slot's length)
    bool lengths_ok = true;

    Json string_at(const char* p)
    {
        int len = -1;
        if (lengths_ok && table.lengths && next < static_cast<size_t>(table.lengthCount)) {
            len = table.lengths[next];
        }
        next++;
        if (!p) {
            return Json();
        }
        // The literal's bytes (without the terminating NUL the compiler adds): lines, each ended by
        // a NUL ("a\0\0\0": a and two empty lines), the last one without when it doesn't end in one.
        Str raw = len > 0 ? Str(p, static_cast<size_t>(len - 1)) : Str(p);
        if (raw.find('\0') == Str::npos) {
            return Json(decode_game_text(raw));
        }
        std::vector<std::string> lines;
        size_t start = 0;
        while (start < raw.size()) {
            size_t z = raw.find('\0', start);
            lines.push_back(decode_game_text(raw.substr(start, z == Str::npos ? Str::npos : z - start)));
            if (z == Str::npos) {
                break;
            }
            start = z + 1;
        }
        Json a = Json::array();
        for (std::string& l : lines) {
            a.push(Json(l));
        }
        return a;
    }

    Json field(const uint8_t* p, const PcTextField& f)
    {
        if (f.kind == 'c') {
            const char* c = reinterpret_cast<const char*>(p);
            size_t n = 0;
            while (n < static_cast<size_t>(f.count) && c[n]) {
                n++;
            }
            return Json(decode_game_text(Str(c, n)));
        }
        auto one = [&](const uint8_t* q) -> Json {
            switch (f.kind) {
            case 's': {
                const char* s;
                std::memcpy(&s, q, sizeof s);
                return string_at(s);
            }
            case 'p': {
                const void* v;
                std::memcpy(&v, q, sizeof v);
                return ref_json(v, refs);
            }
            case 't':
                return record(q, f.type);
            default:
                if (is_code_field(f)) {
                    std::string c(reinterpret_cast<const char*>(q), 4);
                    std::reverse(c.begin(), c.end()); // ('R000' as the game's multi-character constant)
                    if (std::all_of(c.begin(), c.end(), [](char ch) { return std::isalnum(static_cast<unsigned char>(ch)) != 0; })) {
                        return Json(c);
                    }
                }
                return read_number(q, f.kind);
            }
        };
        size_t step = f.kind == 's' || f.kind == 'p' ? sizeof(void*) : f.kind == 't' ? types()[f.type].size : number_size(f.kind);
        if (f.count == 1) {
            return one(p);
        }
        Json a = Json::array();
        for (int i = 0; i < f.count; i++) {
            a.push(one(p + i * step));
        }
        return a;
    }

    Json record(const uint8_t* p, const std::string& type)
    {
        Json o = Json::object();
        for (const PcTextField& f : types()[type].fields) {
            if (f.name) {
                o.set(field_alias(type, f.name), field(p + f.offset, f));
            }
        }
        return o;
    }

    Json element(const uint8_t* p)
    {
        std::string ty = table.type;
        if (ty == "s") {
            const char* s;
            std::memcpy(&s, p, sizeof s);
            return string_at(s);
        }
        if (ty == "p" || ty.rfind("P:", 0) == 0) {
            const void* v;
            std::memcpy(&v, p, sizeof v);
            return ref_json(v, refs);
        }
        if (ty.rfind("T:", 0) == 0) {
            return record(p, ty.substr(2));
        }
        return read_number(p, ty[0]);
    }

    Json value()
    {
        size_t elem = element_size(table);
        const uint8_t* base = static_cast<const uint8_t*>(table.address);
        auto list = [&](const uint8_t* p, size_t bytes) {
            Json a = Json::array();
            for (size_t at = 0; at + elem <= bytes; at += elem) {
                a.push(element(p + at));
            }
            return a;
        };
        if (table.rowBytes) {
            Json rows = Json::array();
            for (size_t at = 0; at + table.rowBytes <= table.bytes; at += table.rowBytes) {
                rows.push(list(base + at, table.rowBytes));
            }
            return rows;
        }
        return list(base, table.bytes);
    }
};

// The string slots a table's walk visits (to check the generator's lengths still fit)
size_t string_slots(const std::string& type)
{
    size_t n = 0;
    for (const PcTextField& f : types()[type].fields) {
        if (f.kind == 's') {
            n += static_cast<size_t>(f.count);
        }
        else if (f.kind == 't') {
            n += static_cast<size_t>(f.count) * string_slots(f.type);
        }
    }
    return n;
}

size_t table_string_slots(const PcTextTable& t)
{
    std::string ty = t.type;
    size_t count = t.bytes / element_size(t);
    if (ty == "s") {
        return count;
    }
    if (ty.rfind("T:", 0) == 0) {
        return count * string_slots(ty.substr(2));
    }
    return 0;
}

Json read_table(const PcTextTable& t, const std::map<uintptr_t, Ref>& refs)
{
    Reader r { t, refs };
    if (t.lengths && table_string_slots(t) != static_cast<size_t>(t.lengthCount)) {
        r.lengths_ok = false;
        ps2_log("[assets] TEXT: %s: the registry's string lengths don't fit the table (run tools/gen_text_registry.py): single lines read", t.name);
    }
    return r.value();
}

// ---- Item, equipment and enemy references as people read them ("R000 x5 Health Drink", "219 Mad
// Grass"): the tables that hold them (the decomp's tools' item_tables.py), labelled on the way out
// and read back by their codes ----

const char* const ITEM_LETTERS = "123456HAGBRDUXTE";

enum class LabelKind { None, Item, Equipment, Enemy, Stack, Trade };

LabelKind label_kind(const std::string& volume_table, int* category)
{
    // (a Vol. 1-3 copy, volN_NAME (tools/gen_volume_tables.py), as its main table)
    const std::string table = volume_table.size() > 5 && volume_table.rfind("vol", 0) == 0 && volume_table[4] == '_' ? volume_table.substr(5) : volume_table;
    static const std::regex item("^(areaItemList|DangerItemBoxList|SukaItemBoxList|ItemBoxList|idolItemList|idolSubItemList|itemShopItemList_|equipShopItemList_|magicShopItemList_)[0-9]+$");
    static const std::regex enemy("^enemyList[0-9]+$");
    if (std::regex_match(table, item)) {
        return LabelKind::Item;
    }
    if (std::regex_match(table, enemy)) {
        return LabelKind::Enemy;
    }
    if (table.size() == 6 && table.rfind("feTbl", 0) == 0) {
        const char* at = std::strchr("123456HAGB", table[5]);
        if (at) {
            static const int cats[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
            *category = cats[at - "123456HAGB"];
            return LabelKind::Equipment;
        }
    }
    if (table == "playerDefaultItemListVol" || table == "playerDefaultImportantItemList" || table == "spcDefaultItemListVol" || table == "tpcTradeList") {
        return LabelKind::Stack;
    }
    if (table == "spcDefTradeList" || table == "npcDefTradeList") {
        return LabelKind::Trade;
    }
    return LabelKind::None;
}

struct ItemLabels {
    std::vector<std::vector<std::string>> items; // by category (ITEM_LETTERS)
    std::vector<std::string> enemies;

    static std::string first_line(const Json& v)
    {
        if (v.is_string()) {
            return v.str();
        }
        if (v.is_array()) {
            for (const Json& l : v.items()) {
                if (l.is_string() && !l.str().empty()) {
                    return l.str();
                }
            }
        }
        return std::string();
    }

    static ItemLabels build(const std::map<uintptr_t, Ref>& refs)
    {
        ItemLabels l;
        auto names = [&](const std::string& table, const std::vector<std::string>& path) {
            std::vector<std::string> out;
            for (const auto& [unit, tables] : registry().units) {
                auto t = tables.find(table);
                if (t == tables.end() || !t->second.type) {
                    continue;
                }
                Json rows = read_table(t->second, refs);
                for (const Json& r : rows.items()) {
                    const Json* v = &r;
                    for (const std::string& k : path) {
                        v = v->is_object() && v->has(k) ? &v->at(k) : nullptr;
                        if (!v) {
                            break;
                        }
                    }
                    out.push_back(v ? first_line(*v) : std::string());
                }
                break;
            }
            return out;
        };
        for (int i = 1; i <= 6; i++) {
            l.items.push_back(names("equipmentWeapon" + std::to_string(i) + "Tbl", { "name" }));
        }
        for (const char* slot : { "Head", "Body", "Arm", "Leg" }) {
            l.items.push_back(names(std::string("equipment") + slot + "Tbl", { "name" }));
        }
        for (char letter : std::string("RDUXTE")) {
            l.items.push_back(names(std::string("itemTbl") + letter, { "name" }));
        }
        l.enemies = names("enemyTbl", { "param", "base", "name" });
        return l;
    }

    std::string item(int category, int index, int count = -1) const
    {
        char code[32];
        int c = category < 0 ? 16 + category : category;
        std::snprintf(code, sizeof code, "%c%03d", (c >= 0 && c < 16) ? ITEM_LETTERS[c] : '?', index);
        std::string s = code;
        if (count >= 0) {
            s += " x" + std::to_string(count);
        }
        if (c >= 0 && static_cast<size_t>(c) < items.size() && index >= 0 && static_cast<size_t>(index) < items[c].size() && !items[c][index].empty()) {
            s += " " + items[c][index];
        }
        return s;
    }
};

// "R000 x5 Name" -> (category, index, count or -1); throws when it isn't one
void parse_item_label(const std::string& s, int* category, int* index, int* count)
{
    const char* at = s.empty() ? nullptr : std::strchr(ITEM_LETTERS, s[0]);
    if (!at || s.size() < 4 || !std::isdigit(static_cast<unsigned char>(s[1])) || !std::isdigit(static_cast<unsigned char>(s[2])) || !std::isdigit(static_cast<unsigned char>(s[3]))) {
        throw std::runtime_error("not an item code: " + s);
    }
    *category = static_cast<int>(at - ITEM_LETTERS);
    *index = std::stoi(s.substr(1, 3));
    *count = -1;
    if (s.size() > 6 && s[4] == ' ' && s[5] == 'x') {
        *count = std::stoi(s.substr(6));
    }
}

Json map_leaves(const Json& v, const std::function<Json(const Json&)>& f, bool rows_are_leaves = false)
{
    if (v.is_array() && !(rows_are_leaves && v.items().size() == 2 && v.items()[0].is_string())) {
        Json a = Json::array();
        for (const Json& x : v.items()) {
            a.push(map_leaves(x, f, rows_are_leaves));
        }
        return a;
    }
    return f(v);
}

Json label_table(const std::string& table, const Json& v, const ItemLabels& labels)
{
    int category = -1;
    switch (label_kind(table, &category)) {
    case LabelKind::Item:
        return map_leaves(v, [&](const Json& x) {
            long long n = x.as_int();
            return n == -1 ? Json() : Json(labels.item(static_cast<int>(n >> 16), static_cast<int>(n & 0xFFFF)));
        });
    case LabelKind::Equipment:
        return map_leaves(v, [&](const Json& x) { return Json(labels.item(category, static_cast<int>(x.as_int()))); });
    case LabelKind::Enemy:
        return map_leaves(v, [&](const Json& x) {
            long long n = x.as_int();
            char code[16];
            std::snprintf(code, sizeof code, "%03lld", n);
            return n >= 0 && static_cast<size_t>(n) < labels.enemies.size() && !labels.enemies[n].empty() ? Json(std::string(code) + " " + labels.enemies[n]) : Json(std::string(code));
        });
    case LabelKind::Stack:
    case LabelKind::Trade: {
        bool trade = label_kind(table, &category) == LabelKind::Trade;
        return map_leaves(v, [&](const Json& x) {
            const Json& st = trade ? x.at("lst") : x;
            int id = static_cast<int>(st.at("id").as_int()), cat = static_cast<int>(st.at("category").as_int()), num = static_cast<int>(st.at("num").as_int());
            if (id == -1 && cat == -1) {
                return Json();
            }
            Json label(labels.item(cat, id, num));
            if (!trade) {
                return label;
            }
            Json pair = Json::array();
            pair.push(label);
            pair.push(x.at("sw"));
            return pair;
        });
    }
    default:
        return v;
    }
}

Json unlabel_table(const std::string& table, const Json& v)
{
    int category = -1;
    LabelKind kind = label_kind(table, &category);
    auto stack = [](const Json& x) {
        Json o = Json::object();
        if (x.is_null()) {
            o.set("id", -1LL);
            o.set("category", -1LL);
            o.set("num", 0LL);
            return o;
        }
        int cat, index, count;
        parse_item_label(x.str(), &cat, &index, &count);
        o.set("id", static_cast<long long>(index));
        o.set("category", static_cast<long long>(cat)); // (as the tables hold it: 0-15)
        o.set("num", static_cast<long long>(count < 0 ? 1 : count));
        return o;
    };
    switch (kind) {
    case LabelKind::Item:
        return map_leaves(v, [](const Json& x) {
            if (x.is_null()) {
                return Json(-1LL);
            }
            if (x.is_number()) {
                return x;
            }
            int cat, index, count;
            parse_item_label(x.str(), &cat, &index, &count);
            return Json(static_cast<long long>(cat) << 16 | index);
        });
    case LabelKind::Equipment:
        return map_leaves(v, [](const Json& x) {
            if (x.is_number()) {
                return x;
            }
            int cat, index, count;
            parse_item_label(x.str(), &cat, &index, &count);
            return Json(static_cast<long long>(index));
        });
    case LabelKind::Enemy:
        return map_leaves(v, [](const Json& x) { return x.is_number() ? x : Json(static_cast<long long>(std::stoll(x.str()))); });
    case LabelKind::Stack:
        return map_leaves(v, [&](const Json& x) { return x.is_object() ? x : stack(x); });
    case LabelKind::Trade:
        return map_leaves(
            v,
            [&](const Json& x) {
                if (x.is_object()) {
                    return x;
                }
                Json o = Json::object();
                if (x.is_null()) {
                    o.set("lst", stack(Json()));
                    o.set("sw", 0LL);
                    return o;
                }
                o.set("lst", stack(x.items()[0]));
                o.set("sw", x.items()[1]);
                return o;
            },
            true);
    default:
        return v;
    }
}

// Writing back: what differs from the table as it is
struct Writer {
    const PcTextTable& table;
    const std::map<uintptr_t, Ref>& refs;
    const std::map<std::string, std::pair<uintptr_t, size_t>>& by_name;
    Reader reader;
    int changed = 0;

    void string_slot(uint8_t* q, const Json& v)
    {
        const char* cur;
        std::memcpy(&cur, q, sizeof cur);
        Json now = reader.string_at(cur); // (keeps the lengths' cursor in step)
        if (dumps(now) == dumps(v)) {
            return;
        }
        char* s = nullptr;
        if (v.is_array()) {
            // Lines, each ended by a NUL (the inverse of string_at)
            std::string bytes;
            for (const Json& l : v.items()) {
                bytes += encode(l.str(), true);
                bytes += '\0';
            }
            s = keep(bytes);
        }
        else if (!v.is_null()) {
            s = keep(encode(v.str(), true));
        }
        std::memcpy(q, &s, sizeof s);
        changed++;
    }

    void ref_slot(uint8_t* q, const Json& v)
    {
        bool known;
        const void* a = ref_address(v, by_name, &known);
        if (!known) {
            return;
        }
        const void* cur;
        std::memcpy(&cur, q, sizeof cur);
        if (cur != a) {
            std::memcpy(q, &a, sizeof a);
            changed++;
        }
    }

    void number_slot(uint8_t* q, char k, const Json& v)
    {
        if (v.is_string() && v.str().size() == 4 && (k == 'i' || k == 'I')) {
            // An item code ("R000")
            int32_t x = 0;
            for (char ch : v.str()) {
                x = x << 8 | static_cast<uint8_t>(ch);
            }
            int32_t cur;
            std::memcpy(&cur, q, 4);
            if (cur != x) {
                std::memcpy(q, &x, 4);
                changed++;
            }
            return;
        }
        if (!v.is_number()) {
            throw std::runtime_error("a number expected");
        }
        if (dumps(read_number(q, k)) != dumps(v)) {
            write_number(q, k, v);
            changed++;
        }
    }

    void field(uint8_t* p, const PcTextField& f, const Json& v)
    {
        if (f.kind == 'c') {
            std::string b = encode(v.str(), true);
            if (b.size() >= static_cast<size_t>(f.count)) {
                throw std::runtime_error(std::string(f.name) + ": longer than its " + std::to_string(f.count - 1) + " bytes");
            }
            char* c = reinterpret_cast<char*>(p);
            if (std::string(c, strnlen(c, f.count)) != b) {
                std::memset(c, 0, f.count);
                std::memcpy(c, b.data(), b.size());
                changed++;
            }
            return;
        }
        size_t step = f.kind == 's' || f.kind == 'p' ? sizeof(void*) : f.kind == 't' ? types()[f.type].size : number_size(f.kind);
        for (int i = 0; i < f.count; i++) {
            const Json& one = f.count == 1 ? v : v.items().at(static_cast<size_t>(i));
            uint8_t* q = p + i * step;
            switch (f.kind) {
            case 's': string_slot(q, one); break;
            case 'p': ref_slot(q, one); break;
            case 't': record(q, f.type, one); break;
            default: number_slot(q, f.kind, one); break;
            }
        }
    }

    void record(uint8_t* p, const std::string& type, const Json& v)
    {
        for (const PcTextField& f : types()[type].fields) {
            if (!f.name) {
                continue;
            }
            std::string key = field_alias(type, f.name);
            if (!v.has(key)) {
                key = f.name; // (the C name works too)
            }
            if (!v.has(key)) {
                // (keep the string cursor in step over a field left out)
                if (f.kind == 's' || f.kind == 't') {
                    reader.field(p + f.offset, f);
                }
                continue;
            }
            field(p + f.offset, f, v.at(key));
        }
    }

    void element(uint8_t* p, const Json& v)
    {
        std::string ty = table.type;
        if (ty == "s") {
            string_slot(p, v);
        }
        else if (ty == "p" || ty.rfind("P:", 0) == 0) {
            ref_slot(p, v);
        }
        else if (ty.rfind("T:", 0) == 0) {
            record(p, ty.substr(2), v);
        }
        else {
            number_slot(p, ty[0], v);
        }
    }

    void write(const Json& v)
    {
        size_t elem = element_size(table);
        uint8_t* base = static_cast<uint8_t*>(table.address);
        auto list = [&](uint8_t* p, size_t bytes, const Json& a) {
            size_t n = bytes / elem;
            if (a.items().size() > n) {
                throw std::runtime_error(std::string(table.name) + ": " + std::to_string(a.items().size()) + " entries, the table holds " + std::to_string(n));
            }
            for (size_t i = 0; i < a.items().size(); i++) {
                element(p + i * elem, a.items()[i]);
            }
        };
        if (table.rowBytes) {
            for (size_t r = 0; r < v.items().size(); r++) {
                list(base + r * table.rowBytes, table.rowBytes, v.items()[r]);
            }
            return;
        }
        list(base, table.bytes, v);
    }
};

} // namespace

int unpack_text_native(const fs::path& out)
{
    ps2::status_set("Unpacking text and tables");
    ps2::HostAllocScope host_alloc;
    fs::create_directories(out / "TEXT");
    std::map<uintptr_t, Ref> refs = ref_index();
    ItemLabels labels = ItemLabels::build(refs);
    int done = 0;
    for (const auto& [unit, names] : table_order()) {
        if (unit == "font") {
            continue;
        }
        Json o = Json::object();
        for (const std::string& name : names) {
            const PcTextTable& t = registry().units[unit][name];
            if (!t.type) {
                continue;
            }
            try {
                o.set(name, label_table(name, read_table(t, refs), labels));
            }
            catch (const std::exception& e) {
                ps2_log("[assets] TEXT/%s.json: %s: %s", unit.c_str(), name.c_str(), e.what());
            }
        }
        if (o.members().empty()) {
            continue;
        }
        std::ofstream(out / "TEXT" / (unit + ".json"), std::ios::binary) << dumps(o, 2);
        done++;
    }
    // The English fonts and their spacing (the Japanese sheets aren't the port's to replace)
    {
        fs::path folder = out / "FONT";
        fs::create_directories(folder);
        std::vector<std::array<uint8_t, 4>> palette;
        for (int level = 0; level < 16; level++) {
            uint8_t v = static_cast<uint8_t>(level * 17);
            palette.push_back({ v, v, v, 255 });
        }
        struct Font {
            const char* name;
            const unsigned char* data;
            int w, h;
        };
        const auto& data = PC_Executable_Assets();
        for (const Font& f : { Font { "ef12x20", data.Font12x20, 12, 20 }, Font { "ef8x16", data.Font8x16, 8, 16 } }) {
            int width = f.w * 16, height = f.h * 112 / 16;
            std::vector<uint8_t> levels;
            for (int i = 0; i < width * height / 2; i++) {
                levels.push_back(f.data[i] & 15);
                levels.push_back(f.data[i] >> 4);
            }
            write_png_indexed(folder / (std::string(f.name) + ".png"), width, height, levels, palette);
        }
        Json spacing = Json::object();
        for (const auto& [name, table] : { std::pair<const char*, const char*> { "ef8x16", "englishFontOfsS" }, { "ef12x20", "englishFontOfsL" } }) {
            size_t bytes = 0;
            const int16_t* values = static_cast<const int16_t*>(registered_table("font", table, &bytes));
            if (!values) {
                continue;
            }
            Json t = Json::object();
            for (int cell = 0; cell < 128 && cell * 2u < bytes; cell++) {
                char key[8];
                std::snprintf(key, sizeof key, "%02X ", cell);
                std::string label = cell < 0x5F ? py_repr_char(static_cast<char>(0x20 + cell)) : std::string("%") + "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[cell - 0x5F];
                t.set(std::string(key) + label, static_cast<long long>(values[cell]));
            }
            spacing.set(name, t);
        }
        std::ofstream(folder / "spacing.json", std::ios::binary) << dumps(spacing);
    }
    return done;
}

// TEXT/<unit>.json written back into the game's tables; the count of values changed, -1 if it
// didn't apply (the unit left as it was).
int patch_text_native(const std::string& unit, const Json& tables)
{
    auto reg = registry().units.find(unit);
    if (reg == registry().units.end()) {
        ps2_log("[assets] TEXT/%s.json: no such unit in the game", unit.c_str());
        return -1;
    }
    std::map<uintptr_t, Ref> refs = ref_index();
    std::map<std::string, std::pair<uintptr_t, size_t>> by_name;
    for (const auto& [a, r] : refs) {
        by_name.emplace(r.name, std::make_pair(a, r.elem));
    }
    std::vector<std::pair<PcTextTable, std::vector<uint8_t>>> before;
    for (const auto& [name, t] : reg->second) {
        const uint8_t* p = static_cast<const uint8_t*>(t.address);
        before.push_back({ t, std::vector<uint8_t>(p, p + t.bytes) });
    }
    int changed = 0;
    try {
        for (const auto& [name, v] : tables.members()) {
            auto t = reg->second.find(name);
            if (t == reg->second.end() || !t->second.type) {
                ps2_log("[assets] TEXT/%s.json: %s isn't one of its tables (skipped)", unit.c_str(), name.c_str());
                continue;
            }
            Writer w { t->second, refs, by_name, Reader { t->second, refs } };
            if (t->second.lengths && table_string_slots(t->second) != static_cast<size_t>(t->second.lengthCount)) {
                w.reader.lengths_ok = false;
            }
            w.write(unlabel_table(name, v));
            changed += w.changed;
        }
    }
    catch (const std::exception& ex) {
        for (const auto& [t, bytes] : before) {
            std::memcpy(t.address, bytes.data(), bytes.size());
        }
        ps2_log("[assets] TEXT/%s.json: %s (the unit left as it was)", unit.c_str(), ex.what());
        return -1;
    }
    return changed;
}

} // namespace assets

namespace assets {
const std::vector<PcTextField>& text_fields(const std::string& type)
{
    return types()[type].fields;
}

size_t text_type_size(const std::string& type)
{
    return types()[type].size;
}

void text_tables(const std::function<void(const std::string& unit, const PcTextTable&)>& visit)
{
    for (const auto& [unit, tables] : registry().units) {
        for (const auto& [name, t] : tables) {
            visit(unit, t);
        }
    }
}

std::vector<RegisteredTable> registered_tables_of_type(const std::string& type)
{
    std::vector<RegisteredTable> out;
    for (const auto& [unit, names] : table_order()) {
        for (const std::string& name : names) {
            const PcTextTable& t = registry().units[unit][name];
            if (t.type && type == t.type) {
                out.push_back({ name, t.address, t.bytes });
            }
        }
    }
    return out;
}

} // namespace assets

unsigned PC_LegacyPair(const char* text)
{
    const unsigned lead = static_cast<unsigned char>(text[0]);
    if ((lead < 0x81 || lead > 0x9F) && (lead < 0xE0 || lead > 0xFC)) {
        return 0;
    }
    const unsigned row = lead <= 0x9F ? lead - 0x81 : lead - 0xE0 + 31;
    return assets::kCp932Pair[row * 256 + static_cast<unsigned char>(text[1])];
}

extern "C" void PC_TextRegisterType(const char* type, size_t size, const PcTextField* fields, int count)
{
    auto& t = assets::types()[type];
    if (!t.fields.empty()) {
        return; // (every file using a type registers it: the first)
    }
    t.size = size;
    t.fields.assign(fields, fields + count);
}

extern "C" void PC_TextRegister(const char* unit, const PcTextTable* tables, int count)
{
    auto& m = assets::registry().units[unit];
    auto& order = assets::table_order()[unit];
    for (int i = 0; i < count; i++) {
        if (!m.count(tables[i].name)) {
            order.push_back(tables[i].name);
        }
        m[tables[i].name] = tables[i];
    }
}
