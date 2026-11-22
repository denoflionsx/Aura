// JSON for the asset tree (docs/modernization.md, milestone 7), written exactly as the decomp's
// Python tools write it (tools/assets/jsonfmt.py on its asset-research branch): Python's
// json.dumps text (ensure_ascii off, its separators, float repr) and the layout that keeps a
// container on one line when it fits in 120 columns. Objects keep their members' order.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace assets {

class Json {
public:
    enum Kind { NUL, BOOL, INT, FLOAT, STRING, ARRAY, OBJECT };

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool b) : m_kind(BOOL), m_int(b) {}
    Json(int v) : m_kind(INT), m_int(v) {}
    Json(unsigned v) : m_kind(INT), m_int(v) {}
    Json(long v) : m_kind(INT), m_int(v) {}
    Json(unsigned long v) : m_kind(INT), m_int(static_cast<int64_t>(v)) {}
    Json(long long v) : m_kind(INT), m_int(v) {}
    Json(unsigned long long v) : m_kind(INT), m_int(static_cast<int64_t>(v)) {}
    Json(double v) : m_kind(FLOAT), m_float(v) {}
    Json(const char* s) : m_kind(STRING), m_str(s) {}
    Json(std::string s) : m_kind(STRING), m_str(std::move(s)) {}

    static Json array() { Json j; j.m_kind = ARRAY; return j; }
    static Json object() { Json j; j.m_kind = OBJECT; return j; }

    Kind kind() const { return m_kind; }
    bool is_null() const { return m_kind == NUL; }
    bool is_int() const { return m_kind == INT; }
    bool is_float() const { return m_kind == FLOAT; }
    bool is_number() const { return m_kind == INT || m_kind == FLOAT; }
    bool is_string() const { return m_kind == STRING; }
    bool is_array() const { return m_kind == ARRAY; }
    bool is_object() const { return m_kind == OBJECT; }

    int64_t as_int() const { return m_kind == FLOAT ? static_cast<int64_t>(m_float) : m_int; }
    double as_double() const { return m_kind == FLOAT ? m_float : static_cast<double>(m_int); }
    bool as_bool() const { return m_int != 0; }
    const std::string& str() const { return m_str; }

    // Arrays
    size_t size() const { return m_kind == OBJECT ? m_members.size() : m_items.size(); }
    Json& push(Json v) { m_items.push_back(std::move(v)); return m_items.back(); }
    // (checked: an index past the end, or into an object, throws std::out_of_range; files are edited by hand)
    const Json& operator[](size_t i) const { return m_items.at(i); }
    Json& operator[](size_t i) { return m_items.at(i); }
    const std::vector<Json>& items() const { return m_items; }
    std::vector<Json>& items() { return m_items; }

    // Objects (insertion order kept; setting an existing key replaces it in place)
    Json& set(const std::string& key, Json v);
    bool has(const std::string& key) const { return find(key) != nullptr; }
    const Json* find(const std::string& key) const;
    Json* find(const std::string& key);
    const Json& at(const std::string& key) const; // (throws when missing)
    void erase(const std::string& key);
    const std::vector<std::pair<std::string, Json>>& members() const { return m_members; }

    // Python's json.dumps(value, ensure_ascii=False) with the given separators.
    std::string dump(const char* item_sep = ", ", const char* key_sep = ": ") const;

private:
    Kind m_kind = NUL;
    int64_t m_int = 0;
    double m_float = 0;
    std::string m_str;
    std::vector<Json> m_items;
    std::vector<std::pair<std::string, Json>> m_members;
};

// jsonfmt.dumps: one line per container member unless the container fits (or is `inline_level`
// deep); ends with a newline.
std::string dumps(const Json& value, int inline_level = -1);

// Parses JSON text (UTF-8). Throws std::runtime_error.
Json parse(const std::string& text);

// Python's repr() of a float.
std::string float_repr(double v);

// f32.py: the double with the shortest decimal form that packs to the same float32 as v.
double f32(double v);

// Latin-1 bytes as UTF-8 (the tools decode names as Latin-1 and write UTF-8), and back.
std::string latin1_to_utf8(const std::string& s);
std::string utf8_to_latin1(const std::string& s);

} // namespace assets
