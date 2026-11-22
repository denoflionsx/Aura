#include "assets/json.h"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace assets {

Json& Json::set(const std::string& key, Json v)
{
    m_kind = OBJECT;
    for (auto& [k, val] : m_members) {
        if (k == key) {
            val = std::move(v);
            return val;
        }
    }
    m_members.emplace_back(key, std::move(v));
    return m_members.back().second;
}

const Json* Json::find(const std::string& key) const
{
    for (const auto& [k, v] : m_members) {
        if (k == key) {
            return &v;
        }
    }
    return nullptr;
}

Json* Json::find(const std::string& key)
{
    for (auto& [k, v] : m_members) {
        if (k == key) {
            return &v;
        }
    }
    return nullptr;
}

const Json& Json::at(const std::string& key) const
{
    const Json* v = find(key);
    if (!v) {
        throw std::runtime_error("missing key: " + key);
    }
    return *v;
}

void Json::erase(const std::string& key)
{
    for (auto it = m_members.begin(); it != m_members.end(); ++it) {
        if (it->first == key) {
            m_members.erase(it);
            return;
        }
    }
}

std::string float_repr(double v)
{
    if (std::isnan(v)) {
        return "NaN";
    }
    if (std::isinf(v)) {
        return v < 0 ? "-Infinity" : "Infinity";
    }
    if (v == 0) {
        return std::signbit(v) ? "-0.0" : "0.0";
    }
    // The shortest round-trip digits, then Python's float_repr_style 'short' layout: positional
    // for decimal exponents -4 <= e < 16, else d.ddde+XX.
    char buf[64];
    auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::scientific);
    std::string sci(buf, r.ptr);
    bool neg = sci[0] == '-';
    if (neg) {
        sci.erase(0, 1);
    }
    size_t e = sci.find('e');
    std::string mant = sci.substr(0, e);
    int exp = std::atoi(sci.c_str() + e + 1);
    std::string digits;
    for (char c : mant) {
        if (c != '.') {
            digits += c;
        }
    }
    std::string out;
    if (exp >= -4 && exp < 16) {
        if (exp < 0) {
            out = "0." + std::string(static_cast<size_t>(-exp - 1), '0') + digits;
        }
        else if (static_cast<int>(digits.size()) <= exp + 1) {
            out = digits + std::string(static_cast<size_t>(exp + 1 - static_cast<int>(digits.size())), '0') + ".0";
        }
        else {
            out = digits.substr(0, static_cast<size_t>(exp + 1)) + "." + digits.substr(static_cast<size_t>(exp + 1));
        }
    }
    else {
        out = digits.substr(0, 1);
        if (digits.size() > 1) {
            out += "." + digits.substr(1);
        }
        char eb[16];
        std::snprintf(eb, sizeof eb, "e%c%02d", exp < 0 ? '-' : '+', std::abs(exp));
        out += eb;
    }
    return neg ? "-" + out : out;
}

double f32(double v)
{
    float bits = static_cast<float>(v);
    for (int digits = 1; digits < 10; digits++) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%.*g", digits, v);
        double candidate = std::strtod(buf, nullptr);
        float c = static_cast<float>(candidate);
        if (std::memcmp(&c, &bits, 4) == 0) {
            return candidate;
        }
    }
    return v;
}

namespace {

void put_string(std::string& o, const std::string& s)
{
    o += '"';
    for (unsigned char c : s) {
        switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        case '\b': o += "\\b"; break;
        case '\f': o += "\\f"; break;
        default:
            if (c < 0x20) {
                char b[8];
                std::snprintf(b, sizeof b, "\\u%04x", c);
                o += b;
            }
            else {
                o += static_cast<char>(c);
            }
        }
    }
    o += '"';
}

void dump_to(const Json& j, std::string& o, const char* isep, const char* ksep)
{
    switch (j.kind()) {
    case Json::NUL: o += "null"; break;
    case Json::BOOL: o += j.as_bool() ? "true" : "false"; break;
    case Json::INT: o += std::to_string(j.as_int()); break;
    case Json::FLOAT: o += float_repr(j.as_double()); break;
    case Json::STRING: put_string(o, j.str()); break;
    case Json::ARRAY:
        o += '[';
        for (size_t i = 0; i < j.items().size(); i++) {
            if (i) {
                o += isep;
            }
            dump_to(j.items()[i], o, isep, ksep);
        }
        o += ']';
        break;
    case Json::OBJECT:
        o += '{';
        for (size_t i = 0; i < j.members().size(); i++) {
            if (i) {
                o += isep;
            }
            put_string(o, j.members()[i].first);
            o += ksep;
            dump_to(j.members()[i].second, o, isep, ksep);
        }
        o += '}';
        break;
    }
}

// Characters as Python counts them (code points) for jsonfmt's width.
size_t code_points(const std::string& s)
{
    size_t n = 0;
    for (unsigned char c : s) {
        n += (c & 0xC0) != 0x80;
    }
    return n;
}

std::string emit(const Json& item, int level, int inline_level)
{
    std::string flat = item.dump();
    bool container = item.is_array() || item.is_object();
    if (!container || item.size() == 0 || level == inline_level || static_cast<size_t>(level) + code_points(flat) <= 120) {
        return flat;
    }
    std::string indent(static_cast<size_t>(level + 1), ' ');
    std::string o;
    if (item.is_object()) {
        o = "{\n";
        for (size_t i = 0; i < item.members().size(); i++) {
            if (i) {
                o += ",\n";
            }
            std::string key;
            put_string(key, item.members()[i].first);
            o += indent + key + ": " + emit(item.members()[i].second, level + 1, inline_level);
        }
        return o + "\n" + std::string(static_cast<size_t>(level), ' ') + "}";
    }
    o = "[\n";
    for (size_t i = 0; i < item.items().size(); i++) {
        if (i) {
            o += ",\n";
        }
        o += indent + emit(item.items()[i], level + 1, inline_level);
    }
    return o + "\n" + std::string(static_cast<size_t>(level), ' ') + "]";
}

struct Parser {
    const std::string& t;
    size_t p = 0;
    int depth = 0; // (nesting: a limit, so a hostile file can't overflow the stack)

    [[noreturn]] void fail(const char* what)
    {
        throw std::runtime_error(std::string("JSON: ") + what + " at " + std::to_string(p));
    }
    void ws()
    {
        while (p < t.size() && (t[p] == ' ' || t[p] == '\n' || t[p] == '\r' || t[p] == '\t')) {
            p++;
        }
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
        else if (cp < 0x10000) {
            o += static_cast<char>(0xE0 | cp >> 12);
            o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (cp & 0x3F));
        }
        else {
            o += static_cast<char>(0xF0 | cp >> 18);
            o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    std::string string()
    {
        if (t[p] != '"') {
            fail("expected a string");
        }
        p++;
        std::string o;
        while (p < t.size() && t[p] != '"') {
            char c = t[p++];
            if (c != '\\') {
                o += c;
                continue;
            }
            if (p >= t.size()) {
                fail("bad escape");
            }
            char e = t[p++];
            switch (e) {
            case 'n': o += '\n'; break;
            case 'r': o += '\r'; break;
            case 't': o += '\t'; break;
            case 'b': o += '\b'; break;
            case 'f': o += '\f'; break;
            case 'u': {
                uint32_t cp = static_cast<uint32_t>(std::strtoul(t.substr(p, 4).c_str(), nullptr, 16));
                p += 4;
                if (cp >= 0xD800 && cp < 0xDC00 && p + 6 <= t.size() && t[p] == '\\' && t[p + 1] == 'u') {
                    uint32_t lo = static_cast<uint32_t>(std::strtoul(t.substr(p + 2, 4).c_str(), nullptr, 16));
                    p += 6;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                put_utf8(o, cp);
                break;
            }
            default: o += e; break;
            }
        }
        if (p >= t.size()) {
            fail("unterminated string");
        }
        p++;
        return o;
    }
    Json value()
    {
        struct Depth {
            int& d;
            explicit Depth(int& v) : d(v) { ++d; }
            ~Depth() { --d; }
        } nest(depth);
        if (depth > 256) {
            fail("nested too deeply");
        }
        ws();
        if (p >= t.size()) {
            fail("unexpected end");
        }
        char c = t[p];
        if (c == '{') {
            p++;
            Json o = Json::object();
            ws();
            if (t[p] == '}') {
                p++;
                return o;
            }
            for (;;) {
                ws();
                std::string k = string();
                ws();
                if (t[p] != ':') {
                    fail("expected :");
                }
                p++;
                o.set(k, value());
                ws();
                if (t[p] == ',') {
                    p++;
                    continue;
                }
                if (t[p] == '}') {
                    p++;
                    return o;
                }
                fail("expected , or }");
            }
        }
        if (c == '[') {
            p++;
            Json a = Json::array();
            ws();
            if (t[p] == ']') {
                p++;
                return a;
            }
            for (;;) {
                a.push(value());
                ws();
                if (t[p] == ',') {
                    p++;
                    continue;
                }
                if (t[p] == ']') {
                    p++;
                    return a;
                }
                fail("expected , or ]");
            }
        }
        if (c == '"') {
            return Json(string());
        }
        if (t.compare(p, 4, "true") == 0) {
            p += 4;
            return Json(true);
        }
        if (t.compare(p, 5, "false") == 0) {
            p += 5;
            return Json(false);
        }
        if (t.compare(p, 4, "null") == 0) {
            p += 4;
            return Json();
        }
        size_t s = p;
        bool is_float = false;
        while (p < t.size() && (std::isdigit(static_cast<unsigned char>(t[p])) || t[p] == '-' || t[p] == '+' || t[p] == '.' || t[p] == 'e' || t[p] == 'E')) {
            is_float |= t[p] == '.' || t[p] == 'e' || t[p] == 'E';
            p++;
        }
        if (s == p) {
            fail("unexpected character");
        }
        std::string num = t.substr(s, p - s);
        if (is_float) {
            return Json(std::strtod(num.c_str(), nullptr));
        }
        return Json(static_cast<long long>(std::strtoll(num.c_str(), nullptr, 10)));
    }
};

} // namespace

std::string Json::dump(const char* item_sep, const char* key_sep) const
{
    std::string o;
    dump_to(*this, o, item_sep, key_sep);
    return o;
}

std::string dumps(const Json& value, int inline_level)
{
    return emit(value, 0, inline_level) + "\n";
}

Json parse(const std::string& text)
{
    Parser ps { text };
    Json v = ps.value();
    return v;
}

std::string latin1_to_utf8(const std::string& s)
{
    std::string o;
    for (unsigned char c : s) {
        if (c < 0x80) {
            o += static_cast<char>(c);
        }
        else {
            o += static_cast<char>(0xC0 | c >> 6);
            o += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return o;
}

std::string utf8_to_latin1(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 0xC0 && c < 0xC4 && i + 1 < s.size()) {
            o += static_cast<char>(((c & 0x1F) << 6) | (static_cast<unsigned char>(s[++i]) & 0x3F));
        }
        else {
            o += static_cast<char>(c);
        }
    }
    return o;
}

} // namespace assets
