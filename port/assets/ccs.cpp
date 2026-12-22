// See ccs.h. Each part follows its Python module closely (names, order, the JSON's member order),
// so a tree written here is the Python tool's.
#include "assets/ccs.h"

#include "ps2/gs_internal.h"
#include "ps2/ps2_log.h"

#include "assets/json.h"

#include <cstddef>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <tuple>

#include <miniz.h>

namespace fs = std::filesystem;

namespace assets {

namespace {

using Bytes = std::vector<uint8_t>;

struct StructError : std::runtime_error {
    using std::runtime_error::runtime_error;
};
struct ValueError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

constexpr uint16_t TAG = 0xCCCC;

// ---- Little-endian reading and writing (struct.unpack_from / pack) ----

void need(const Bytes& d, size_t at, size_t n)
{
    if (at + n > d.size() || at + n < at) {
        throw StructError("read past the end");
    }
}
uint8_t u8(const Bytes& d, size_t at)
{
    need(d, at, 1);
    return d[at];
}
int8_t s8(const Bytes& d, size_t at)
{
    return static_cast<int8_t>(u8(d, at));
}
uint16_t u16(const Bytes& d, size_t at)
{
    need(d, at, 2);
    return static_cast<uint16_t>(d[at] | d[at + 1] << 8);
}
int16_t s16(const Bytes& d, size_t at)
{
    return static_cast<int16_t>(u16(d, at));
}
uint32_t u32(const Bytes& d, size_t at)
{
    need(d, at, 4);
    return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | static_cast<uint32_t>(d[at + 3]) << 24);
}
int32_t s32(const Bytes& d, size_t at)
{
    return static_cast<int32_t>(u32(d, at));
}
float f32at(const Bytes& d, size_t at)
{
    uint32_t w = u32(d, at);
    float f;
    std::memcpy(&f, &w, 4);
    return f;
}

void p8(Bytes& o, unsigned v)
{
    o.push_back(static_cast<uint8_t>(v));
}
void p16(Bytes& o, unsigned v)
{
    o.push_back(static_cast<uint8_t>(v));
    o.push_back(static_cast<uint8_t>(v >> 8));
}
void p32(Bytes& o, uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        o.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
}
void pf(Bytes& o, double v)
{
    float f = static_cast<float>(v);
    uint32_t w;
    std::memcpy(&w, &f, 4);
    p32(o, w);
}
void append(Bytes& o, const Bytes& b)
{
    o.insert(o.end(), b.begin(), b.end());
}
Bytes slice(const Bytes& d, size_t from, size_t to) // (Python's slice: clamped)
{
    from = std::min(from, d.size());
    to = std::min(std::max(to, from), d.size());
    return Bytes(d.begin() + static_cast<std::ptrdiff_t>(from), d.begin() + static_cast<std::ptrdiff_t>(to));
}

std::string hex(const Bytes& b)
{
    static const char* h = "0123456789abcdef";
    std::string s;
    for (uint8_t c : b) {
        s += h[c >> 4];
        s += h[c & 15];
    }
    return s;
}
Bytes unhex(const std::string& s)
{
    if (s.size() % 2) {
        throw ValueError("odd hex");
    }
    Bytes b;
    for (size_t i = 0; i < s.size(); i += 2) {
        b.push_back(static_cast<uint8_t>(std::stoul(s.substr(i, 2), nullptr, 16)));
    }
    return b;
}

size_t pad4(size_t n)
{
    return (n + 3) & ~static_cast<size_t>(3);
}

Json f32j(float v)
{
    return Json(f32(static_cast<double>(v)));
}

bool finite(double v)
{
    return std::isfinite(v);
}

// ---- Files ----

Bytes read_file(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) {
        throw ValueError("can't read " + p.string());
    }
    return Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
void write_file(const fs::path& p, const Bytes& b)
{
    std::ofstream f(p, std::ios::binary);
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}
void write_text(const fs::path& p, const std::string& s)
{
    std::ofstream f(p, std::ios::binary);
    f << s;
}
std::string read_text(const fs::path& p)
{
    Bytes b = read_file(p);
    return std::string(b.begin(), b.end());
}
fs::path upath(const std::string& utf8) // (a UTF-8 relative path, checked: safe_relative)
{
    return assets::safe_relative(utf8);
}

// ---- Chunk names (chunks.py) ----

const std::map<uint16_t, const char*>& chunk_names()
{
    static const std::map<uint16_t, const char*> m = {
        { 0x0001, "Header" }, { 0x0002, "Index" }, { 0x0003, "Setup" }, { 0x0005, "Frame" }, { 0x0100, "Obj" },
        { 0x0102, "Controller" }, { 0x0200, "Material" }, { 0x0300, "Texture" }, { 0x0400, "Clut" },
        { 0x0500, "Camera" }, { 0x0600, "Light" }, { 0x0700, "Anime" }, { 0x0800, "Model" }, { 0x0900, "Clump" },
        { 0x0A00, "ExtObj" }, { 0x0B00, "Hit" }, { 0x0C00, "Bbox" }, { 0x0D00, "Particle" }, { 0x0E00, "Eff" },
        { 0x1000, "BltGrp" }, { 0x1100, "FBRect" }, { 0x1200, "FBPage" }, { 0x1300, "DummyPos" },
        { 0x1400, "DummyPosRot" }, { 0x1700, "Layer" }, { 0x1800, "Shadow" }, { 0x1900, "Morpher" },
        { 0x2000, "Obj2" }, { 0x2200, "Pcm" }, { 0x0202, "MaterialController" },
        { 0x0603, "DistantLightController" }, { 0x0605, "DirectLightController" },
        { 0x0607, "SpotLightController" }, { 0x0609, "OmniLightController" }, { 0xFF01, "F_Top" },
        { 0x0101, "F_Obj" }, { 0x0108, "F_Note" }, { 0x0201, "F_Material" }, { 0x0502, "F_Camera" },
        { 0x0601, "F_Ambient" }, { 0x0602, "F_DistantLight" }, { 0x0604, "F_DirectLight" },
        { 0x0606, "F_SpotLight" }, { 0x0608, "F_OmniLight" }, { 0x0802, "F_ModelVertex" },
        { 0x0803, "F_ModelNormal" }, { 0x1801, "F_Shadow" }, { 0x1901, "F_Morpher" }, { 0x2201, "F_Pcm" },
    };
    return m;
}

std::string chunk_name(uint16_t kind)
{
    auto it = chunk_names().find(kind);
    if (it != chunk_names().end()) {
        return it->second;
    }
    char b[16];
    std::snprintf(b, sizeof b, "0x%04x", kind);
    return b;
}

uint16_t chunk_kind(const std::string& name)
{
    for (const auto& [k, n] : chunk_names()) {
        if (name == n) {
            return k;
        }
    }
    return static_cast<uint16_t>(std::stoul(name, nullptr, 16));
}

size_t texture_end(const Bytes& d, size_t offset)
{
    // '<IIIBBBBBBHII' at offset + 8: mips is the 4th field, the pixel words the last
    uint8_t mips = u8(d, offset + 8 + 14);
    uint32_t words = u32(d, offset + 8 + 24);
    size_t position = offset + 36 + static_cast<size_t>(words) * 4;
    for (int i = 0; i < mips; i++) {
        uint32_t count = u32(d, position + 4);
        position += 8 + static_cast<size_t>(count) * 4;
    }
    return position;
}

size_t model_end(const Bytes& d, size_t offset)
{
    uint16_t kind = u16(d, offset + 8 + 8), parts = u16(d, offset + 8 + 10);
    size_t position = offset + 28;
    kind &= 0xFFFE;
    for (unsigned index = 0; index < parts; index++) {
        if (kind == 0x0 || kind == 0x600) {
            uint32_t count = u32(d, position + 8);
            position += 12 + pad4(static_cast<size_t>(count) * 6) + static_cast<size_t>(count) * (kind == 0x0 ? 12 : 4);
        }
        else if (kind == 0x8) {
            uint32_t count = u32(d, position), indices = u32(d, position + 4);
            position += 8 + pad4(static_cast<size_t>(count) * 6) + static_cast<size_t>(indices) * 4;
        }
        else if (kind == 0x4) {
            uint32_t count = u32(d, position + 4), skinned = u32(d, position + 8);
            if (skinned) { // (as the game reads a part: Decode_Mmat02 on its weight count; the disc's are all its last)
                position += 12 + static_cast<size_t>(skinned) * 12 + static_cast<size_t>(count) * 4;
            }
            else {
                position += 16 + pad4(static_cast<size_t>(count) * 6) + static_cast<size_t>(count) * 8;
            }
        }
        else {
            throw ValueError("unknown model kind");
        }
    }
    return position;
}

struct ChunkAt {
    size_t offset;
    uint16_t kind;
    uint32_t words;
    size_t end;
};

std::vector<ChunkAt> walk(const Bytes& d)
{
    std::vector<ChunkAt> out;
    size_t position = 0;
    while (position + 8 <= d.size()) {
        uint16_t kind = u16(d, position);
        uint32_t words = u32(d, position + 4);
        size_t end;
        if (kind == 0x0300) {
            end = texture_end(d, position);
        }
        else if (kind == 0x0800) {
            end = model_end(d, position);
        }
        else {
            end = position + 8 + static_cast<size_t>(words) * 4;
        }
        out.push_back({ position, kind, words, end });
        position = end;
    }
    return out;
}

// ---- Record fields (setup_chunks.read_fields / write_fields) ----

struct Field {
    const char* name;
    const char* form; // 'I' 'h' 'H' 'B' 'f' '3f' '3s'
};

size_t form_size(const char* form)
{
    int count = 1;
    const char* f = form;
    if (std::isdigit(static_cast<unsigned char>(*f))) {
        count = std::atoi(f);
        while (std::isdigit(static_cast<unsigned char>(*f))) {
            f++;
        }
    }
    switch (*f) {
    case 'I': case 'i': case 'f': return 4u * count;
    case 'H': case 'h': return 2u * count;
    default: return 1u * count; // B, b, s
    }
}

Json read_fields(const std::vector<Field>& fields, const Bytes& p, size_t& offset, Json result = Json::object())
{
    for (const Field& fd : fields) {
        const char* f = fd.form;
        int count = 1;
        if (std::isdigit(static_cast<unsigned char>(*f))) {
            count = std::atoi(f);
            while (std::isdigit(static_cast<unsigned char>(*f))) {
                f++;
            }
        }
        size_t size = form_size(fd.form);
        need(p, offset, size);
        if (*f == 's') {
            result.set(fd.name, hex(slice(p, offset, offset + size)));
        }
        else {
            std::vector<Json> values;
            for (int i = 0; i < count; i++) {
                size_t at = offset + static_cast<size_t>(i) * (size / count);
                switch (*f) {
                case 'I': values.emplace_back(static_cast<long long>(u32(p, at))); break;
                case 'i': values.emplace_back(static_cast<long long>(s32(p, at))); break;
                case 'H': values.emplace_back(static_cast<long long>(u16(p, at))); break;
                case 'h': values.emplace_back(static_cast<long long>(s16(p, at))); break;
                case 'B': values.emplace_back(static_cast<long long>(u8(p, at))); break;
                case 'b': values.emplace_back(static_cast<long long>(s8(p, at))); break;
                case 'f': {
                    float v = f32at(p, at);
                    if (!finite(v)) {
                        throw ValueError("non-finite setup value");
                    }
                    values.push_back(f32j(v));
                    break;
                }
                default: throw ValueError("bad form");
                }
            }
            if (count == 1) {
                result.set(fd.name, values[0]);
            }
            else {
                Json a = Json::array();
                for (Json& v : values) {
                    a.push(v);
                }
                result.set(fd.name, a);
            }
        }
        offset += size;
    }
    return result;
}

void pack_value(Bytes& o, char form, const Json& v)
{
    switch (form) {
    case 'I': case 'i': p32(o, static_cast<uint32_t>(v.as_int())); break;
    case 'H': case 'h': p16(o, static_cast<unsigned>(v.as_int())); break;
    case 'B': case 'b': p8(o, static_cast<unsigned>(v.as_int())); break;
    case 'f':
        if (!finite(v.as_double())) {
            throw ValueError("non-finite setup value");
        }
        pf(o, v.as_double());
        break;
    default: throw ValueError("bad form");
    }
}

Bytes write_fields(const std::vector<Field>& fields, const Json& values)
{
    Bytes o;
    for (const Field& fd : fields) {
        const Json& v = values.at(fd.name);
        const char* f = fd.form;
        int count = 1;
        if (std::isdigit(static_cast<unsigned char>(*f))) {
            count = std::atoi(f);
            while (std::isdigit(static_cast<unsigned char>(*f))) {
                f++;
            }
        }
        if (*f == 's') {
            Bytes b = unhex(v.str());
            if (b.size() != form_size(fd.form)) {
                throw ValueError("incorrect padding length");
            }
            append(o, b);
        }
        else if (v.is_array()) {
            if (static_cast<int>(v.size()) != count) {
                throw StructError("wrong count");
            }
            for (const Json& x : v.items()) {
                pack_value(o, *f, x);
            }
        }
        else {
            if (count != 1) {
                throw StructError("wrong count");
            }
            pack_value(o, *f, v);
        }
    }
    return o;
}

// ---- Setup records (setup_chunks.py) ----

const std::map<uint16_t, std::vector<Field>>& setup_fields()
{
    static const std::map<uint16_t, std::vector<Field>> m = {
        { 0x0500, { { "camera", "I" } } },
        { 0x0600, { { "light", "I" }, { "kind", "h" }, { "padding", "H" } } },
        { 0x0A00, { { "object", "I" }, { "parent", "I" }, { "linked_object", "I" } } },
        { 0x0C00, { { "bbox", "I" }, { "model", "I" }, { "minimum", "3f" }, { "maximum", "3f" } } },
        { 0x0D00, { { "particle", "I" }, { "parent", "I" }, { "kind", "H" }, { "padding", "H" } } },
        { 0x1100, { { "framebuffer", "I" }, { "kind", "B" }, { "padding", "3s" }, { "x", "H" }, { "y", "H" }, { "width", "H" }, { "height", "H" } } },
        { 0x1800, { { "shadow", "I" }, { "buffer_x", "H" }, { "buffer_y", "H" }, { "buffer_width", "H" }, { "buffer_height", "H" },
                      { "depth_x", "H" }, { "depth_y", "H" }, { "multi", "B" }, { "shift", "B" }, { "padding", "H" }, { "length", "f" } } },
        { 0x1900, { { "morpher", "I" }, { "model", "I" } } },
        { 0x2000, { { "object", "I" }, { "succession", "I" }, { "modifier", "I" }, { "layer", "I" }, { "shadow_layer", "I" } } },
    };
    return m;
}
const std::vector<Field> EFFECT = { { "effect", "I" }, { "texture", "I" }, { "flags", "H" }, { "depth_offset", "h" },
    { "alpha_reference", "B" }, { "padding", "B" }, { "pattern_count", "H" }, { "x0", "f" }, { "y0", "f" }, { "x1", "f" },
    { "y1", "f" }, { "width", "H" }, { "height", "H" } };
const std::vector<Field> PATTERN = { { "u", "H" }, { "v", "H" }, { "transparency", "H" }, { "padding", "H" } };
const std::vector<Field> PAGE = { { "x", "B" }, { "y", "B" }, { "width", "B" }, { "height", "B" }, { "kind", "B" }, { "padding", "3s" } };
const std::vector<Field> LAYER = { { "kind", "B" }, { "padding", "3s" }, { "object", "I" } };

bool setup_kind(uint16_t k)
{
    return setup_fields().count(k) || k == 0x0E00 || k == 0x1000 || k == 0x1200 || k == 0x1700;
}

Json setup_decode(uint16_t kind, const Bytes& p)
{
    Json result;
    size_t offset = 0;
    auto fs_it = setup_fields().find(kind);
    if (fs_it != setup_fields().end()) {
        result = read_fields(fs_it->second, p, offset);
    }
    else if (kind == 0x0E00) {
        result = read_fields(EFFECT, p, offset);
        int64_t count = result.at("pattern_count").as_int();
        result.erase("pattern_count");
        Json patterns = Json::array();
        for (int64_t i = 0; i < count; i++) {
            patterns.push(read_fields(PATTERN, p, offset));
        }
        result.set("patterns", patterns);
    }
    else if (kind == 0x1000) {
        uint32_t index = u32(p, 0), count = u32(p, 4);
        result = Json::object();
        result.set("blit_group", static_cast<long long>(index));
        Json t = Json::array();
        for (uint32_t i = 0; i < count; i++) {
            t.push(static_cast<long long>(u32(p, 8 + i * 4u)));
        }
        result.set("textures", t);
        offset = 8 + static_cast<size_t>(count) * 4;
    }
    else {
        const std::vector<Field>* schema;
        const char* field;
        size_t count;
        result = Json::object();
        if (kind == 0x1200) {
            uint32_t index = u32(p, 0);
            count = u32(p, 4);
            result.set("framebuffer", static_cast<long long>(index));
            offset = 8;
            field = "pages";
            schema = &PAGE;
        }
        else if (kind == 0x1700) {
            count = u16(p, 0);
            uint16_t padding = u16(p, 2);
            result.set("padding", static_cast<long long>(padding));
            offset = 4;
            field = "layers";
            schema = &LAYER;
        }
        else {
            throw ValueError("unknown setup record");
        }
        Json list = Json::array();
        for (size_t i = 0; i < count; i++) {
            list.push(read_fields(*schema, p, offset));
        }
        result.set(field, list);
    }
    if (offset != p.size()) {
        throw ValueError("setup payload size mismatch");
    }
    return result;
}

Bytes setup_encode(uint16_t kind, const Json& e)
{
    auto fs_it = setup_fields().find(kind);
    if (fs_it != setup_fields().end()) {
        return write_fields(fs_it->second, e);
    }
    Bytes o;
    if (kind == 0x0E00) {
        Json head = e;
        head.set("pattern_count", static_cast<long long>(e.at("patterns").size()));
        o = write_fields(EFFECT, head);
        for (const Json& it : e.at("patterns").items()) {
            append(o, write_fields(PATTERN, it));
        }
        return o;
    }
    if (kind == 0x1000) {
        p32(o, static_cast<uint32_t>(e.at("blit_group").as_int()));
        p32(o, static_cast<uint32_t>(e.at("textures").size()));
        for (const Json& t : e.at("textures").items()) {
            p32(o, static_cast<uint32_t>(t.as_int()));
        }
        return o;
    }
    if (kind == 0x1200) {
        p32(o, static_cast<uint32_t>(e.at("framebuffer").as_int()));
        p32(o, static_cast<uint32_t>(e.at("pages").size()));
        for (const Json& it : e.at("pages").items()) {
            append(o, write_fields(PAGE, it));
        }
        return o;
    }
    if (kind == 0x1700) {
        p16(o, static_cast<unsigned>(e.at("layers").size()));
        p16(o, static_cast<unsigned>(e.at("padding").as_int()));
        for (const Json& it : e.at("layers").items()) {
            append(o, write_fields(LAYER, it));
        }
        return o;
    }
    throw ValueError("unknown setup record");
}

// ---- Model positions (model.positions) ----

Json positions(const Bytes& d, size_t offset, size_t count, Bytes& padding, size_t& next)
{
    Json rows = Json::array();
    for (size_t i = 0; i < count; i++) {
        Json r = Json::array();
        for (int k = 0; k < 3; k++) {
            r.push(static_cast<long long>(s16(d, offset + i * 6 + k * 2)));
        }
        rows.push(r);
    }
    padding = slice(d, offset + count * 6, offset + pad4(count * 6));
    next = offset + pad4(count * 6);
    return rows;
}

// ---- Frame records (frame_chunks.py) ----

const std::map<uint16_t, std::vector<Field>>& frame_fixed()
{
    static const std::map<uint16_t, std::vector<Field>> m = [] {
        std::map<uint16_t, std::vector<Field>> f = {
            { 0x0005, { { "frame_count", "I" } } },
            { 0x0108, { { "object", "I" }, { "event", "I" }, { "parameter", "I" } } },
            { 0x0601, { { "color", "I" } } },
            { 0x0604, { { "object", "I" }, { "flags", "I" }, { "position", "3f" }, { "rotation", "3f" }, { "color", "I" },
                          { "intensity", "f" }, { "hot_spot", "f" }, { "fall_off", "f" }, { "far_down_start", "f" }, { "far_down_end", "f" } } },
            { 0x0608, { { "object", "I" }, { "flags", "I" }, { "position", "3f" }, { "color", "I" }, { "intensity", "f" },
                          { "far_down_start", "f" }, { "far_down_end", "f" } } },
            { 0x1801, { { "object", "I" }, { "rotation", "3f" }, { "transparency", "f" } } },
        };
        f[0x0606] = f[0x0604];
        return f;
    }();
    return m;
}

struct OptField {
    const char* name;
    uint32_t mask;
    const char* form;
};

const std::map<uint16_t, std::vector<OptField>>& frame_optional()
{
    static const std::map<uint16_t, std::vector<OptField>> m = [] {
        static const char* names[] = { "x", "y", "z", "rx", "ry", "rz", "sx", "sy", "sz", "transparency", "display" };
        std::vector<OptField> object;
        for (int i = 0; i < 11; i++) {
            object.push_back({ names[i], 1u << (i + 1), std::strcmp(names[i], "display") == 0 ? "I" : "f" });
        }
        std::vector<OptField> camera(object.begin(), object.begin() + 6);
        camera.push_back({ "rotation_w", 0x80, "f" });
        camera.push_back({ "view_range", 0x100, "f" });
        return std::map<uint16_t, std::vector<OptField>> {
            { 0x0101, object }, { 0x0502, camera }, { 0x0201, { { "u", 1, "f" }, { "v", 2, "f" } } } };
    }();
    return m;
}

bool frame_kind(uint16_t k)
{
    return frame_fixed().count(k) || frame_optional().count(k) || k == 0x0602 || k == 0x0802 || k == 0x0803 || k == 0x1901;
}

Json frame_decode(uint16_t kind, const Bytes& p)
{
    Json result;
    size_t offset = 0;
    if (frame_fixed().count(kind)) {
        result = read_fields(frame_fixed().at(kind), p, offset);
    }
    else if (frame_optional().count(kind)) {
        uint32_t index = u32(p, 0), flags = u32(p, 4);
        result = Json::object();
        result.set("object", static_cast<long long>(index));
        result.set("flags", static_cast<long long>(flags));
        offset = 8;
        for (const OptField& o : frame_optional().at(kind)) {
            if (!(flags & o.mask)) {
                result = read_fields({ { o.name, o.form } }, p, offset, result);
            }
        }
    }
    else if (kind == 0x0602) {
        std::vector<Field> schema = { { "object", "I" }, { "flags", "I" }, { "rotation", "3f" }, { "color", "I" } };
        result = read_fields(schema, p, offset);
        if (result.at("flags").as_int() & 0x20) {
            result = read_fields({ { "intensity", "f" } }, p, offset, result);
        }
    }
    else if (kind == 0x1901) {
        uint32_t index = u32(p, 0);
        uint16_t count = u16(p, 4), padding = u16(p, 6);
        result = Json::object();
        result.set("object", static_cast<long long>(index));
        result.set("padding", static_cast<long long>(padding));
        offset = 8;
        Json targets = Json::array();
        for (unsigned i = 0; i < count; i++) {
            targets.push(read_fields({ { "model", "I" }, { "weight", "f" } }, p, offset));
        }
        result.set("targets", targets);
    }
    else {
        uint32_t index = u32(p, 0), count = u32(p, 4);
        result = Json::object();
        result.set("object", static_cast<long long>(index));
        offset = 8;
        Json meshes = Json::array();
        for (uint32_t i = 0; i < count; i++) {
            uint32_t n = u32(p, offset);
            offset += 4;
            Json mesh = Json::object();
            if (kind == 0x0802) {
                if (offset + pad4(static_cast<size_t>(n) * 6) > p.size()) {
                    throw ValueError("truncated vertex frame");
                }
                Bytes padding;
                size_t next;
                Json v = positions(p, offset, n, padding, next);
                offset = next;
                mesh.set("vertices", v);
                mesh.set("padding", hex(padding));
            }
            else {
                Json normals = Json::array();
                for (uint32_t k = 0; k < n; k++) {
                    normals.push(static_cast<long long>(u32(p, offset + k * 4u)));
                }
                offset += static_cast<size_t>(n) * 4;
                mesh.set("normals", normals);
            }
            meshes.push(mesh);
        }
        result.set("meshes", meshes);
    }
    if (offset != p.size()) {
        throw ValueError("frame payload size mismatch");
    }
    return result;
}

Bytes frame_encode(uint16_t kind, const Json& e)
{
    if (frame_fixed().count(kind)) {
        return write_fields(frame_fixed().at(kind), e);
    }
    Bytes o;
    if (frame_optional().count(kind)) {
        uint32_t flags = static_cast<uint32_t>(e.at("flags").as_int());
        for (const OptField& f : frame_optional().at(kind)) {
            flags = e.has(f.name) ? flags & ~f.mask : flags | f.mask;
        }
        p32(o, static_cast<uint32_t>(e.at("object").as_int()));
        p32(o, flags);
        for (const OptField& f : frame_optional().at(kind)) {
            if (e.has(f.name)) {
                append(o, write_fields({ { f.name, f.form } }, e));
            }
        }
        return o;
    }
    if (kind == 0x0602) {
        Json v = e;
        uint32_t flags = static_cast<uint32_t>(e.at("flags").as_int());
        flags = e.has("intensity") ? flags | 0x20 : flags & ~0x20u;
        v.set("flags", static_cast<long long>(flags));
        std::vector<Field> schema = { { "object", "I" }, { "flags", "I" }, { "rotation", "3f" }, { "color", "I" } };
        if (e.has("intensity")) {
            schema.push_back({ "intensity", "f" });
        }
        return write_fields(schema, v);
    }
    if (kind == 0x1901) {
        p32(o, static_cast<uint32_t>(e.at("object").as_int()));
        p16(o, static_cast<unsigned>(e.at("targets").size()));
        p16(o, static_cast<unsigned>(e.at("padding").as_int()));
        for (const Json& t : e.at("targets").items()) {
            append(o, write_fields({ { "model", "I" }, { "weight", "f" } }, t));
        }
        return o;
    }
    if (kind != 0x0802 && kind != 0x0803) {
        throw ValueError("unknown frame kind");
    }
    p32(o, static_cast<uint32_t>(e.at("object").as_int()));
    p32(o, static_cast<uint32_t>(e.at("meshes").size()));
    for (const Json& mesh : e.at("meshes").items()) {
        if (kind == 0x0803) {
            p32(o, static_cast<uint32_t>(mesh.at("normals").size()));
            for (const Json& n : mesh.at("normals").items()) {
                p32(o, static_cast<uint32_t>(n.as_int()));
            }
        }
        else {
            const Json& vertices = mesh.at("vertices");
            Bytes data;
            for (const Json& row : vertices.items()) {
                for (int k = 0; k < 3; k++) {
                    p16(data, static_cast<unsigned>(row[static_cast<size_t>(k)].as_int()));
                }
            }
            Bytes padding = unhex(mesh.at("padding").str());
            size_t required = pad4(data.size()) - data.size();
            if (padding.size() != required) {
                if (std::any_of(padding.begin(), padding.end(), [](uint8_t b) { return b != 0; })) {
                    throw ValueError("vertex count changed: update nonzero frame padding");
                }
                padding.assign(required, 0);
            }
            p32(o, static_cast<uint32_t>(vertices.size()));
            append(o, data);
            append(o, padding);
        }
    }
    return o;
}

// ---- Frame streams and their audio (frames.py) ----

constexpr int BLOCK = 256;

Json word_value(uint32_t word)
{
    float v;
    std::memcpy(&v, &word, 4);
    double a = std::fabs(static_cast<double>(v));
    if (word && std::isfinite(v) && a >= 1e-30 && a <= 1e30) {
        return f32j(v);
    }
    return Json(static_cast<long long>(word));
}

uint32_t value_word(const Json& v)
{
    if (v.is_float()) {
        float f = static_cast<float>(v.as_double());
        uint32_t w;
        std::memcpy(&w, &f, 4);
        return w;
    }
    return static_cast<uint32_t>(v.as_int());
}

Bytes blocks_to_frames(const Bytes& data, size_t start, size_t blocks)
{
    Bytes out;
    out.reserve(blocks * BLOCK * 4);
    std::vector<int16_t> left, right;
    for (size_t b = 0; b < blocks; b++) {
        for (int i = 0; i < BLOCK; i++) {
            left.push_back(s16(data, start + ((2 * b) * BLOCK + i) * 2));
        }
        for (int i = 0; i < BLOCK; i++) {
            right.push_back(s16(data, start + ((2 * b + 1) * BLOCK + i) * 2));
        }
    }
    for (size_t i = 0; i < left.size(); i++) {
        p16(out, static_cast<uint16_t>(left[i]));
        p16(out, static_cast<uint16_t>(right[i]));
    }
    return out;
}

Bytes frames_to_blocks(const Bytes& data)
{
    size_t n = data.size() / 2;
    Bytes out;
    size_t frames = n / 2;
    for (size_t b = 0; b < frames / BLOCK; b++) {
        for (int i = 0; i < BLOCK; i++) {
            p16(out, u16(data, ((b * BLOCK + i) * 2) * 2));
        }
        for (int i = 0; i < BLOCK; i++) {
            p16(out, u16(data, ((b * BLOCK + i) * 2 + 1) * 2));
        }
    }
    return out;
}

// decode_pcm: (blocks, interleaved stereo) for a Pcm (pcm = true) or F_Pcm payload.
bool decode_pcm(const Bytes& p, bool pcm, uint32_t* blocks_out, Bytes* audio)
{
    uint32_t blocks, size;
    size_t start;
    bool ok;
    if (pcm) {
        if (p.size() < 16) {
            return false;
        }
        uint32_t w0 = u32(p, 0), w1 = u32(p, 4);
        blocks = u32(p, 8);
        size = u32(p, 12);
        start = 16;
        ok = w0 == 0 && w1 == 0x11000;
    }
    else {
        if (p.size() < 12) {
            return false;
        }
        uint32_t w0 = u32(p, 0), w1 = u32(p, 4);
        size = u32(p, 8);
        blocks = w1 & 0xFFFF;
        start = 12;
        ok = w0 == 0 && (w1 >> 16) == 18;
    }
    if (!ok || size != BLOCK || p.size() != start + static_cast<size_t>(blocks) * 2 * BLOCK * 2) {
        return false;
    }
    *blocks_out = blocks;
    *audio = blocks_to_frames(p, start, blocks);
    return true;
}

Bytes encode_pcm(uint32_t blocks, Bytes audio, bool pcm)
{
    audio.resize(std::max<size_t>(audio.size(), static_cast<size_t>(blocks) * BLOCK * 4), 0);
    Bytes data = frames_to_blocks(audio);
    Bytes o;
    if (pcm) {
        p32(o, 0);
        p32(o, 0x11000);
        p32(o, blocks);
        p32(o, BLOCK);
    }
    else {
        p32(o, 0);
        p32(o, 18u << 16 | blocks);
        p32(o, BLOCK);
    }
    append(o, data);
    return o;
}

struct StreamChunk {
    uint16_t kind, tag;
    Bytes payload;
};

Json decode_frame_line(const StreamChunk& c, Bytes& audio)
{
    Json entry;
    bool have = false;
    if (c.kind == 0xFF01 && c.payload.size() == 4) {
        entry = Json::object();
        entry.set("frame", static_cast<long long>(u32(c.payload, 0)));
        have = true;
    }
    else if (c.kind == 0x2201) {
        uint32_t blocks;
        Bytes samples;
        if (decode_pcm(c.payload, false, &blocks, &samples)) {
            entry = Json::object();
            entry.set("pcm", static_cast<long long>(blocks));
            append(audio, samples);
            have = true;
        }
    }
    if (!have && frame_kind(c.kind)) {
        try {
            Json fields = frame_decode(c.kind, c.payload);
            if (frame_encode(c.kind, fields) == c.payload) {
                entry = Json::object();
                entry.set("type", chunk_name(c.kind));
                entry.set("fields", fields);
                have = true;
            }
        }
        catch (const std::runtime_error&) {
        }
    }
    if (!have) {
        entry = Json::object();
        entry.set("type", chunk_name(c.kind));
        Json v = Json::array();
        for (size_t i = 0; i + 4 <= c.payload.size(); i += 4) {
            v.push(word_value(u32(c.payload, i)));
        }
        entry.set("v", v);
        if (c.payload.size() % 4) {
            entry.set("tail", hex(slice(c.payload, c.payload.size() / 4 * 4, c.payload.size())));
        }
    }
    if (c.tag != TAG) {
        entry.set("tag", static_cast<long long>(c.tag));
    }
    return entry;
}

Bytes encode_frame_line(const Json& e, const Bytes& audio, size_t& position)
{
    uint16_t kind;
    Bytes payload;
    if (e.has("frame")) {
        kind = 0xFF01;
        p32(payload, static_cast<uint32_t>(e.at("frame").as_int()));
    }
    else if (e.has("pcm")) {
        size_t size = static_cast<size_t>(e.at("pcm").as_int()) * BLOCK * 4;
        kind = 0x2201;
        payload = encode_pcm(static_cast<uint32_t>(e.at("pcm").as_int()), slice(audio, position, position + size), false);
        position += size;
    }
    else if (e.has("fields")) {
        kind = chunk_kind(e.at("type").str());
        payload = frame_encode(kind, e.at("fields"));
    }
    else {
        kind = chunk_kind(e.at("type").str());
        for (const Json& w : e.at("v").items()) {
            p32(payload, value_word(w));
        }
        if (const Json* t = e.find("tail")) {
            append(payload, unhex(t->str()));
        }
    }
    Bytes o;
    p16(o, kind);
    p16(o, static_cast<unsigned>(e.has("tag") ? e.at("tag").as_int() : TAG));
    p32(o, static_cast<uint32_t>(payload.size() / 4));
    append(o, payload);
    return o;
}

// ---- Models (model.py) ----

Json model_decode(const Bytes& p)
{
    uint32_t model = u32(p, 0);
    float scale = f32at(p, 4);
    uint16_t kind = u16(p, 8), parts = u16(p, 10), flags = u16(p, 12);
    int16_t depth = s16(p, 14);
    uint32_t reserved = u32(p, 16);
    Json out = Json::object();
    out.set("model", static_cast<long long>(model));
    out.set("scale", f32j(scale));
    out.set("kind", static_cast<long long>(kind));
    out.set("flags", static_cast<long long>(flags));
    out.set("depth_offset", static_cast<long long>(depth));
    out.set("reserved", static_cast<long long>(reserved));
    Json parts_j = Json::array();
    size_t position = 20;
    uint16_t base = kind & 0xFFFE;
    auto quads = [&](size_t count, const char* fmt) {
        Json rows = Json::array();
        for (size_t i = 0; i < count; i++) {
            Json r = Json::array();
            size_t at = position + i * 4;
            if (!std::strcmp(fmt, "3bB")) {
                for (int k = 0; k < 3; k++) {
                    r.push(static_cast<long long>(s8(p, at + k)));
                }
                r.push(static_cast<long long>(u8(p, at + 3)));
            }
            else if (!std::strcmp(fmt, "4B")) {
                for (int k = 0; k < 4; k++) {
                    r.push(static_cast<long long>(u8(p, at + k)));
                }
            }
            else { // 2h
                r.push(static_cast<long long>(s16(p, at)));
                r.push(static_cast<long long>(s16(p, at + 2)));
            }
            rows.push(r);
        }
        position += count * 4;
        return rows;
    };
    auto zip_rows = [](const std::vector<const Json*>& cols) {
        Json rows = Json::array();
        size_t n = cols[0]->size();
        for (const Json* c : cols) {
            n = std::min(n, c->size());
        }
        for (size_t i = 0; i < n; i++) {
            Json r = Json::array();
            for (const Json* c : cols) {
                for (const Json& v : (*c)[i].items()) {
                    r.push(v);
                }
            }
            rows.push(r);
        }
        return rows;
    };
    for (unsigned index = 0; index < parts; index++) {
        Json part = Json::object();
        Bytes padding;
        if (base == 0x0 || base == 0x600) {
            part.set("parent", static_cast<long long>(u32(p, position)));
            part.set("material", static_cast<long long>(u32(p, position + 4)));
            uint32_t count = u32(p, position + 8);
            size_t next;
            Json xyz = positions(p, position + 12, count, padding, next);
            position = next;
            Json normals = quads(count, "3bB");
            std::vector<const Json*> cols = { &xyz, &normals };
            Json colours, uvs;
            if (base == 0x0) {
                colours = quads(count, "4B");
                uvs = quads(count, "2h");
                cols.push_back(&colours);
                cols.push_back(&uvs);
            }
            part.set("vertices", zip_rows(cols));
        }
        else if (base == 0x8) {
            uint32_t count = u32(p, position), indices = u32(p, position + 4);
            size_t next;
            part.set("positions", positions(p, position + 8, count, padding, next));
            position = next;
            Json idx = Json::array();
            for (uint32_t i = 0; i < indices; i++) {
                idx.push(static_cast<long long>(u32(p, position + i * 4u)));
            }
            part.set("indices", idx);
            position += static_cast<size_t>(indices) * 4;
        }
        else if (base == 0x4) {
            uint32_t material = u32(p, position), count = u32(p, position + 4), skinned = u32(p, position + 8);
            if (skinned) { // (as the game reads a part: Decode_Mmat02 on its weight count; the disc's are all its last)
                part.set("material", static_cast<long long>(material));
                Json weights = Json::array();
                for (uint32_t i = 0; i < skinned; i++) {
                    size_t at = position + 12 + i * 8u;
                    Json w = Json::array();
                    for (int k = 0; k < 3; k++) {
                        w.push(static_cast<long long>(s16(p, at + k * 2)));
                    }
                    w.push(static_cast<long long>(u16(p, at + 6)));
                    weights.push(w);
                }
                position += 12 + static_cast<size_t>(skinned) * 8;
                Json normals = quads(skinned, "3bB");
                Json wn = Json::array();
                for (size_t i = 0; i < std::min(weights.size(), normals.size()); i++) {
                    Json r = weights[i];
                    for (const Json& v : normals[i].items()) {
                        r.push(v);
                    }
                    wn.push(r);
                }
                part.set("weights", wn);
                part.set("uvs", quads(count, "2h"));
            }
            else {
                part.set("material", static_cast<long long>(u32(p, position)));
                part.set("unknown", static_cast<long long>(u32(p, position + 8)));
                part.set("parent", static_cast<long long>(u32(p, position + 12)));
                size_t next;
                Json xyz = positions(p, position + 16, count, padding, next);
                position = next;
                Json normals = quads(count, "3bB");
                Json uvs = quads(count, "2h");
                part.set("vertices", zip_rows({ &xyz, &normals, &uvs }));
            }
        }
        else {
            throw ValueError("unknown model kind");
        }
        if (std::any_of(padding.begin(), padding.end(), [](uint8_t b) { return b != 0; })) {
            part.set("padding", hex(padding));
        }
        parts_j.push(part);
    }
    out.set("parts", parts_j);
    if (position != p.size()) {
        throw ValueError("model payload has trailing data");
    }
    return out;
}

Bytes model_encode(const Json& m)
{
    const Json& parts = m.at("parts");
    uint16_t base = static_cast<uint16_t>(m.at("kind").as_int()) & 0xFFFE;
    // A skinned model's part with no vertices (one Blender emptied, its faces all given a new
    // material) is left out: the game can't decode one, and the JSON keeps it so parts keep the
    // indices the glTF's material names use.
    bool skinned = base != 0x0 && base != 0x600 && base != 0x8;
    auto empty_part = [&](const Json& part) {
        const Json* rows = part.find(part.has("weights") ? "weights" : "vertices");
        return skinned && rows && rows->size() == 0;
    };
    size_t part_count = 0;
    for (const Json& part : parts.items()) {
        part_count += empty_part(part) ? 0 : 1;
    }
    Bytes o;
    p32(o, static_cast<uint32_t>(m.at("model").as_int()));
    pf(o, m.at("scale").as_double());
    p16(o, static_cast<unsigned>(m.at("kind").as_int()));
    p16(o, static_cast<unsigned>(part_count));
    p16(o, static_cast<unsigned>(m.at("flags").as_int()));
    p16(o, static_cast<unsigned>(m.at("depth_offset").as_int()));
    p32(o, static_cast<uint32_t>(m.at("reserved").as_int()));
    auto put_positions = [&](const Json& rows, const Json* padding) {
        Bytes data;
        for (const Json& r : rows.items()) {
            for (int k = 0; k < 3; k++) {
                p16(data, static_cast<unsigned>(r[static_cast<size_t>(k)].as_int()));
            }
        }
        append(o, data);
        if (padding) {
            append(o, unhex(padding->str()));
        }
        else {
            o.resize(o.size() + pad4(data.size()) - data.size(), 0);
        }
    };
    auto put_cols = [&](const Json& rows, size_t from, const char* fmt) {
        for (const Json& r : rows.items()) {
            if (!std::strcmp(fmt, "3bB") || !std::strcmp(fmt, "4B")) {
                for (size_t k = 0; k < 4; k++) {
                    p8(o, static_cast<unsigned>(r[from + k].as_int()));
                }
            }
            else {
                p16(o, static_cast<unsigned>(r[from].as_int()));
                p16(o, static_cast<unsigned>(r[from + 1].as_int()));
            }
        }
    };
    for (const Json& part : parts.items()) {
        if (empty_part(part)) {
            continue;
        }
        const Json* padding = part.find("padding");
        if (base == 0x0 || base == 0x600) {
            const Json& rows = part.at("vertices");
            p32(o, static_cast<uint32_t>(part.at("parent").as_int()));
            p32(o, static_cast<uint32_t>(part.at("material").as_int()));
            p32(o, static_cast<uint32_t>(rows.size()));
            put_positions(rows, padding);
            put_cols(rows, 3, "3bB");
            if (base == 0x0) {
                put_cols(rows, 7, "4B");
                put_cols(rows, 11, "2h");
            }
        }
        else if (base == 0x8) {
            p32(o, static_cast<uint32_t>(part.at("positions").size()));
            p32(o, static_cast<uint32_t>(part.at("indices").size()));
            put_positions(part.at("positions"), padding);
            for (const Json& i : part.at("indices").items()) {
                p32(o, static_cast<uint32_t>(i.as_int()));
            }
        }
        else if (part.has("weights")) {
            const Json& weights = part.at("weights");
            p32(o, static_cast<uint32_t>(part.at("material").as_int()));
            p32(o, static_cast<uint32_t>(part.at("uvs").size()));
            p32(o, static_cast<uint32_t>(weights.size()));
            for (const Json& r : weights.items()) {
                for (size_t k = 0; k < 3; k++) {
                    p16(o, static_cast<unsigned>(r[k].as_int()));
                }
                p16(o, static_cast<unsigned>(r[3].as_int()));
            }
            put_cols(weights, 4, "3bB");
            for (const Json& uv : part.at("uvs").items()) {
                p16(o, static_cast<unsigned>(uv[0].as_int()));
                p16(o, static_cast<unsigned>(uv[1].as_int()));
            }
        }
        else {
            const Json& rows = part.at("vertices");
            p32(o, static_cast<uint32_t>(part.at("material").as_int()));
            p32(o, static_cast<uint32_t>(rows.size()));
            p32(o, static_cast<uint32_t>(part.at("unknown").as_int()));
            p32(o, static_cast<uint32_t>(part.at("parent").as_int()));
            put_positions(rows, padding);
            put_cols(rows, 3, "3bB");
            put_cols(rows, 7, "2h");
        }
    }
    return o;
}

// ---- Collision (collision.py) ----

Json collision_decode(const Bytes& p)
{
    uint32_t hit = u32(p, 0), parent = u32(p, 4);
    uint16_t group_count = u16(p, 8), padding = u16(p, 10);
    uint32_t total = u32(p, 12);
    Json result = Json::object();
    result.set("hit", static_cast<long long>(hit));
    result.set("parent", static_cast<long long>(parent));
    result.set("padding", static_cast<long long>(padding));
    Json groups = Json::array();
    size_t cursor = 16, vertices = 0;
    for (unsigned g = 0; g < group_count; g++) {
        uint32_t count = u32(p, cursor), attribute = u32(p, cursor + 4);
        cursor += 8;
        if (count % 3 || cursor + static_cast<size_t>(count) * 24 > p.size()) {
            throw ValueError("invalid collision vertex count");
        }
        Json triangles = Json::array();
        for (uint32_t off = 0; off < count; off += 3) {
            float a[9], b[9];
            for (int k = 0; k < 9; k++) {
                a[k] = f32at(p, cursor + off * 12u + k * 4u);
                b[k] = f32at(p, cursor + count * 12u + off * 12u + k * 4u);
                if (!finite(a[k]) || !finite(b[k])) {
                    throw ValueError("non-finite collision vertex");
                }
            }
            auto tri = [&](const float* v) {
                Json t = Json::array();
                for (int i = 0; i < 9; i += 3) {
                    Json vx = Json::array();
                    for (int k = 0; k < 3; k++) {
                        vx.push(f32j(v[i + k]));
                    }
                    t.push(vx);
                }
                return t;
            };
            Json t = Json::object();
            t.set("vertices", tri(a));
            t.set("extra", tri(b));
            triangles.push(t);
        }
        Json grp = Json::object();
        grp.set("attribute", static_cast<long long>(attribute));
        grp.set("triangles", triangles);
        groups.push(grp);
        cursor += static_cast<size_t>(count) * 24;
        vertices += count;
    }
    result.set("groups", groups);
    if (vertices != total || cursor != p.size()) {
        throw ValueError("collision header or payload size mismatch");
    }
    return result;
}

Bytes collision_encode(const Json& c)
{
    const Json& groups = c.at("groups");
    size_t total = 0;
    for (const Json& g : groups.items()) {
        total += g.at("triangles").size() * 3;
    }
    Bytes o;
    p32(o, static_cast<uint32_t>(c.at("hit").as_int()));
    p32(o, static_cast<uint32_t>(c.at("parent").as_int()));
    p16(o, static_cast<unsigned>(groups.size()));
    p16(o, static_cast<unsigned>(c.at("padding").as_int()));
    p32(o, static_cast<uint32_t>(total));
    auto tri = [&](const Json& t) {
        if (t.size() != 3) {
            throw ValueError("a collision triangle must have three XYZ vertices");
        }
        for (const Json& v : t.items()) {
            if (v.size() != 3) {
                throw ValueError("a collision triangle must have three XYZ vertices");
            }
            for (const Json& x : v.items()) {
                if (!finite(x.as_double())) {
                    throw ValueError("non-finite collision vertex");
                }
                pf(o, x.as_double());
            }
        }
    };
    for (const Json& g : groups.items()) {
        const Json& ts = g.at("triangles");
        p32(o, static_cast<uint32_t>(ts.size() * 3));
        p32(o, static_cast<uint32_t>(g.at("attribute").as_int()));
        for (const Json& t : ts.items()) {
            tri(t.at("vertices"));
        }
        for (const Json& t : ts.items()) {
            tri(t.at("extra"));
        }
    }
    return o;
}

// ---- Animation (animation.py) ----

struct Track {
    const char* name;
    int slot;
    const char* form; // "3f", "f", "I", "1f"
};

const std::map<uint16_t, std::vector<Track>>& controllers()
{
    static const std::map<uint16_t, std::vector<Track>> m = [] {
        std::vector<Track> light = { { "position", 0, "3f" }, { "rotation", 1, "3f" }, { "color", 2, "I" }, { "intensity", 3, "f" },
            { "far_down_start", 4, "f" }, { "far_down_end", 5, "f" }, { "hot_spot", 6, "f" }, { "fall_off", 7, "f" } };
        auto pick = [&](std::initializer_list<int> slots) {
            std::vector<Track> t;
            for (const Track& x : light) {
                if (std::find(slots.begin(), slots.end(), x.slot) != slots.end()) {
                    t.push_back(x);
                }
            }
            return t;
        };
        return std::map<uint16_t, std::vector<Track>> {
            { 0x0102, { { "position", 0, "3f" }, { "rotation", 1, "3f" }, { "scale", 2, "3f" }, { "alpha", 3, "1f" } } },
            { 0x0202, { { "u", 0, "f" }, { "v", 1, "f" } } },
            { 0x0603, pick({ 1, 2, 3 }) },
            { 0x0605, light },
            { 0x0607, light },
            { 0x0609, pick({ 0, 2, 3, 4, 5 }) },
        };
    }();
    return m;
}

std::optional<Json> controller_decode(const Bytes& p, uint16_t kind)
{
    try {
        uint32_t target = u32(p, 0), modes = u32(p, 4);
        size_t cursor = 8;
        Json tracks = Json::object();
        for (const Track& t : controllers().at(kind)) {
            uint32_t mode = (modes >> (t.slot * 3)) & 7;
            size_t width = form_size(t.form);
            bool is_float = t.form[std::strlen(t.form) - 1] == 'f';
            int count = std::isdigit(static_cast<unsigned char>(t.form[0])) ? std::atoi(t.form) : 1;
            auto values = [&](size_t at, Json into) {
                for (int i = 0; i < count; i++) {
                    if (is_float) {
                        float v = f32at(p, at + i * 4u);
                        if (!finite(v)) {
                            throw ValueError("non-finite controller value");
                        }
                        into.push(f32j(v));
                    }
                    else {
                        into.push(static_cast<long long>(u32(p, at + i * 4u)));
                    }
                }
                return into;
            };
            if (mode == 1) {
                tracks.set(t.name, values(cursor, Json::array()));
                cursor += width;
            }
            else if (mode == 2) {
                uint32_t n = u32(p, cursor);
                cursor += 4;
                if (!n || cursor + n * (4 + width) > p.size()) {
                    return std::nullopt;
                }
                Json keys = Json::array();
                for (uint32_t k = 0; k < n; k++) {
                    Json key = Json::array();
                    key.push(static_cast<long long>(u32(p, cursor)));
                    keys.push(values(cursor + 4, key));
                    cursor += 4 + width;
                }
                Json kt = Json::object();
                kt.set("keys", keys);
                tracks.set(t.name, kt);
            }
            else if (mode) {
                return std::nullopt;
            }
        }
        if (cursor != p.size()) {
            return std::nullopt;
        }
        Json r = Json::object();
        r.set("object", static_cast<long long>(target));
        r.set("flags", static_cast<long long>(modes));
        r.set("tracks", tracks);
        return r;
    }
    catch (const std::runtime_error&) {
        return std::nullopt;
    }
}

Bytes controller_encode(const Json& e, uint16_t kind)
{
    uint32_t modes = e.has("flags") ? static_cast<uint32_t>(e.at("flags").as_int()) : 0;
    const auto& schema = controllers().at(kind);
    for (const auto& [name, v] : e.at("tracks").members()) {
        bool known = false;
        for (const Track& t : schema) {
            known |= name == t.name;
        }
        if (!known) {
            throw ValueError("unknown controller track");
        }
    }
    Bytes body;
    for (const Track& t : schema) {
        modes &= ~(7u << (t.slot * 3));
        const Json* track = e.at("tracks").find(t.name);
        bool is_float = t.form[std::strlen(t.form) - 1] == 'f';
        auto packed = [&](const Json& vals, size_t from) {
            for (size_t i = from; i < vals.size(); i++) {
                if (is_float) {
                    if (!finite(vals[i].as_double())) {
                        throw ValueError("non-finite controller value");
                    }
                    pf(body, vals[i].as_double());
                }
                else {
                    p32(body, static_cast<uint32_t>(vals[i].as_int()));
                }
            }
        };
        if (track && track->is_array()) {
            modes |= 1u << (t.slot * 3);
            packed(*track, 0);
        }
        else if (track && !track->is_null()) {
            const Json& keys = track->at("keys");
            if (!keys.size()) {
                throw ValueError("a keyed track must contain a key");
            }
            modes |= 2u << (t.slot * 3);
            p32(body, static_cast<uint32_t>(keys.size()));
            for (const Json& k : keys.items()) {
                p32(body, static_cast<uint32_t>(k[0].as_int()));
                packed(k, 1);
            }
        }
    }
    Bytes o;
    p32(o, static_cast<uint32_t>(e.at("object").as_int()));
    p32(o, modes);
    append(o, body);
    return o;
}

Json animation_decode(const Bytes& p)
{
    uint32_t animation = u32(p, 0), frames = u32(p, 4), words = u32(p, 8);
    size_t position = 12, stop = 12 + static_cast<size_t>(words) * 4;
    Json entries = Json::array();
    while (position < stop) {
        uint16_t kind = u16(p, position), tag = u16(p, position + 2);
        uint32_t size = u32(p, position + 4);
        Bytes body = slice(p, position + 8, position + 8 + static_cast<size_t>(size) * 4);
        std::optional<Json> entry;
        if (controllers().count(kind)) {
            if (auto c = controller_decode(body, kind)) {
                Json e = Json::object();
                e.set("type", chunk_name(kind));
                for (const auto& [k, v] : c->members()) {
                    e.set(k, v);
                }
                entry = e;
            }
        }
        else if (kind == 0xFF01 && size == 1) {
            Json e = Json::object();
            e.set("frame", static_cast<long long>(u32(body, 0)));
            entry = e;
        }
        if (!entry && frame_kind(kind)) {
            try {
                Json fields = frame_decode(kind, body);
                if (frame_encode(kind, fields) == body) {
                    Json e = Json::object();
                    e.set("type", chunk_name(kind));
                    e.set("fields", fields);
                    entry = e;
                }
            }
            catch (const std::runtime_error&) {
            }
        }
        if (!entry) {
            Json e = Json::object();
            e.set("type", chunk_name(kind));
            e.set("data", hex(body));
            entry = e;
        }
        if (tag != TAG) {
            entry->set("tag", static_cast<long long>(tag));
        }
        entries.push(*entry);
        position += 8 + static_cast<size_t>(size) * 4;
    }
    if (position != p.size()) {
        throw ValueError("animation payload has trailing data");
    }
    Json out = Json::object();
    out.set("animation", static_cast<long long>(animation));
    out.set("frames", static_cast<long long>(frames));
    out.set("chunks", entries);
    return out;
}

Bytes animation_encode(const Json& a)
{
    Bytes body;
    for (const Json& e : a.at("chunks").items()) {
        uint16_t kind;
        Bytes data;
        if (e.has("frame")) {
            kind = 0xFF01;
            p32(data, static_cast<uint32_t>(e.at("frame").as_int()));
        }
        else if (e.has("tracks")) {
            kind = chunk_kind(e.at("type").str());
            data = controller_encode(e, kind);
        }
        else if (e.has("fields")) {
            kind = chunk_kind(e.at("type").str());
            data = frame_encode(kind, e.at("fields"));
        }
        else {
            kind = chunk_kind(e.at("type").str());
            data = unhex(e.at("data").str());
        }
        p16(body, kind);
        p16(body, static_cast<unsigned>(e.has("tag") ? e.at("tag").as_int() : TAG));
        p32(body, static_cast<uint32_t>(data.size() / 4));
        append(body, data);
    }
    Bytes o;
    p32(o, static_cast<uint32_t>(a.at("animation").as_int()));
    p32(o, static_cast<uint32_t>(a.at("frames").as_int()));
    p32(o, static_cast<uint32_t>(body.size() / 4));
    append(o, body);
    return o;
}

// ---- PNG (png.py) ----

void be32(Bytes& o, uint32_t v)
{
    for (int i = 3; i >= 0; i--) {
        o.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
}

void png_chunk(Bytes& o, const char* tag, const Bytes& payload)
{
    be32(o, static_cast<uint32_t>(payload.size()));
    size_t at = o.size();
    o.insert(o.end(), tag, tag + 4);
    append(o, payload);
    be32(o, static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, &o[at], payload.size() + 4)));
}

Bytes zcompress(const Bytes& raw)
{
    mz_ulong len = mz_compressBound(static_cast<mz_ulong>(raw.size()));
    Bytes z(len);
    if (mz_compress2(z.data(), &len, raw.data(), static_cast<mz_ulong>(raw.size()), 9) != MZ_OK) {
        throw ValueError("compression failed");
    }
    z.resize(len);
    return z;
}

const uint8_t SIG[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };

void png_write_indexed(const fs::path& path, int w, int h, const Bytes& indices, const std::vector<std::array<uint8_t, 4>>& palette)
{
    Bytes rows;
    for (int y = 0; y < h; y++) {
        rows.push_back(0);
        rows.insert(rows.end(), indices.begin() + static_cast<std::ptrdiff_t>(y) * w, indices.begin() + static_cast<std::ptrdiff_t>(y + 1) * w);
    }
    Bytes o(SIG, SIG + 8), hdr, plte, trns;
    be32(hdr, static_cast<uint32_t>(w));
    be32(hdr, static_cast<uint32_t>(h));
    hdr.insert(hdr.end(), { 8, 3, 0, 0, 0 });
    for (const auto& c : palette) {
        plte.insert(plte.end(), { c[0], c[1], c[2] });
        trns.push_back(c[3]);
    }
    png_chunk(o, "IHDR", hdr);
    png_chunk(o, "PLTE", plte);
    png_chunk(o, "tRNS", trns);
    png_chunk(o, "IDAT", zcompress(rows));
    png_chunk(o, "IEND", {});
    write_file(path, o);
}

void png_write_rgba(const fs::path& path, int w, int h, const Bytes& rgba)
{
    Bytes rows;
    for (int y = 0; y < h; y++) {
        rows.push_back(0);
        rows.insert(rows.end(), rgba.begin() + static_cast<std::ptrdiff_t>(y) * w * 4, rgba.begin() + static_cast<std::ptrdiff_t>(y + 1) * w * 4);
    }
    Bytes o(SIG, SIG + 8), hdr;
    be32(hdr, static_cast<uint32_t>(w));
    be32(hdr, static_cast<uint32_t>(h));
    hdr.insert(hdr.end(), { 8, 6, 0, 0, 0 });
    png_chunk(o, "IHDR", hdr);
    png_chunk(o, "IDAT", zcompress(rows));
    png_chunk(o, "IEND", {});
    write_file(path, o);
}

struct PngImage {
    int w = 0, h = 0;
    Bytes pixels;                                  // indices, or RGBA
    std::vector<std::array<uint8_t, 4>> palette;   // indexed only
    bool indexed = false;
};

uint32_t rbe32(const Bytes& d, size_t at)
{
    need(d, at, 4);
    return static_cast<uint32_t>(d[at]) << 24 | d[at + 1] << 16 | d[at + 2] << 8 | d[at + 3];
}

PngImage png_parse(const Bytes& data, const fs::path& path)
{
    if (data.size() < 8 || std::memcmp(data.data(), SIG, 8) != 0) {
        throw ValueError(path.string() + ": not a PNG");
    }
    size_t position = 8;
    Bytes idat, plte, alpha;
    int width = 0, height = 0, depth = 0, colour = 0, interlace = 0;
    bool header = false;
    while (position + 12 <= data.size()) {
        uint32_t length = rbe32(data, position);
        if (length > data.size() - position - 12) {
            throw ValueError(path.string() + ": a chunk runs past the file's end");
        }
        std::string tag(reinterpret_cast<const char*>(&data[position + 4]), 4);
        Bytes payload = slice(data, position + 8, position + 8 + length);
        if (tag == "IHDR") {
            if (payload.size() < 13) {
                throw ValueError(path.string() + ": a short IHDR");
            }
            uint32_t w = rbe32(payload, 0), h = rbe32(payload, 4);
            if (w == 0 || h == 0 || w > 16384 || h > 16384) {
                throw ValueError(path.string() + ": " + std::to_string(w) + "x" + std::to_string(h) + " isn't a size a texture can be");
            }
            width = static_cast<int>(w);
            height = static_cast<int>(h);
            depth = payload[8];
            colour = payload[9];
            interlace = payload[12];
            header = true;
        }
        else if (tag == "PLTE") {
            plte = payload;
        }
        else if (tag == "tRNS") {
            alpha = payload;
        }
        else if (tag == "IDAT") {
            append(idat, payload);
        }
        position += 12 + length;
    }
    if (!header) {
        throw ValueError(path.string() + ": no IHDR");
    }
    if (interlace) {
        throw ValueError(path.string() + ": interlaced PNGs are not supported");
    }
    // The bit depths each colour type allows (the PNG specification's table).
    static const std::map<int, std::set<int>> depths = { { 0, { 1, 2, 4, 8, 16 } }, { 2, { 8, 16 } }, { 3, { 1, 2, 4, 8 } }, { 4, { 8, 16 } }, { 6, { 8, 16 } } };
    auto allowed = depths.find(colour);
    if (allowed == depths.end() || !allowed->second.count(depth)) {
        throw ValueError(path.string() + ": colour type " + std::to_string(colour) + " with " + std::to_string(depth) + "-bit samples isn't a PNG");
    }
    static const std::map<int, int> ch = { { 0, 1 }, { 2, 3 }, { 3, 1 }, { 4, 2 }, { 6, 4 } };
    int channels = ch.at(colour);
    int bits = depth * channels;
    size_t stride = (static_cast<size_t>(width) * bits + 7) / 8;
    size_t step = std::max(1, bits / 8);
    Bytes raw((stride + 1) * static_cast<size_t>(height));
    mz_ulong rawlen = static_cast<mz_ulong>(raw.size());
    if (mz_uncompress(raw.data(), &rawlen, idat.data(), static_cast<mz_ulong>(idat.size())) != MZ_OK || rawlen != raw.size()) {
        throw ValueError(path.string() + ": bad image data");
    }
    std::vector<Bytes> rows;
    Bytes previous(stride, 0);
    for (int y = 0; y < height; y++) {
        uint8_t kind = raw[y * (stride + 1)];
        Bytes row(raw.begin() + static_cast<std::ptrdiff_t>(y * (stride + 1) + 1), raw.begin() + static_cast<std::ptrdiff_t>((y + 1) * (stride + 1)));
        for (size_t x = 0; x < stride; x++) {
            int left = x >= step ? row[x - step] : 0, up = previous[x], corner = x >= step ? previous[x - step] : 0;
            int add = 0;
            switch (kind) {
            case 1: add = left; break;
            case 2: add = up; break;
            case 3: add = (left + up) / 2; break;
            case 4: {
                int pp = left + up - corner, pa = std::abs(pp - left), pb = std::abs(pp - up), pc = std::abs(pp - corner);
                add = pa <= pb && pa <= pc ? left : pb <= pc ? up : corner;
                break;
            }
            default: break;
            }
            row[x] = static_cast<uint8_t>(row[x] + add);
        }
        rows.push_back(row);
        previous = row;
    }
    size_t count = static_cast<size_t>(width) * channels;
    int mask = (1 << std::min(depth, 8)) - 1;
    auto samples = [&](const Bytes& row) {
        Bytes s;
        if (depth >= 8) {
            for (size_t i = 0; i < row.size() && s.size() < count; i += static_cast<size_t>(depth / 8)) {
                s.push_back(row[i]);
            }
            return s;
        }
        int per_byte = 8 / depth;
        for (size_t i = 0; i < count; i++) {
            s.push_back(static_cast<uint8_t>((row[i / per_byte] >> (8 - depth * (static_cast<int>(i % per_byte) + 1))) & mask));
        }
        return s;
    };
    PngImage img;
    img.w = width;
    img.h = height;
    if (colour == 3) {
        img.indexed = true;
        for (const Bytes& r : rows) {
            append(img.pixels, samples(r));
        }
        for (size_t i = 0; i + 2 < plte.size() + 0 || (i < plte.size() && i + 3 <= plte.size()); i += 3) {
            if (i + 3 > plte.size()) {
                break;
            }
            img.palette.push_back({ plte[i], plte[i + 1], plte[i + 2], static_cast<uint8_t>(i / 3 < alpha.size() ? alpha[i / 3] : 255) });
        }
        return img;
    }
    for (const Bytes& r : rows) {
        Bytes values = samples(r);
        if (depth < 8) {
            for (uint8_t& v : values) {
                v = static_cast<uint8_t>(v * 255 / mask);
            }
        }
        for (int x = 0; x < width; x++) {
            const uint8_t* px = &values[static_cast<size_t>(x) * channels];
            if (colour == 0) {
                img.pixels.insert(img.pixels.end(), { px[0], px[0], px[0], 255 });
            }
            else if (colour == 2) {
                img.pixels.insert(img.pixels.end(), { px[0], px[1], px[2], 255 });
            }
            else if (colour == 4) {
                img.pixels.insert(img.pixels.end(), { px[0], px[0], px[0], px[1] });
            }
            else {
                img.pixels.insert(img.pixels.end(), { px[0], px[1], px[2], px[3] });
            }
        }
    }
    return img;
}

PngImage png_read(const fs::path& path)
{
    return png_parse(read_file(path), path);
}

// ---- WAV (wav.py; Python's wave module's header) ----

void wav_write(const fs::path& path, const Bytes& samples, int channels, int rate = 48000)
{
    Bytes o;
    o.insert(o.end(), { 'R', 'I', 'F', 'F' });
    p32(o, static_cast<uint32_t>(36 + samples.size()));
    o.insert(o.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
    p32(o, 16);
    p16(o, 1);
    p16(o, static_cast<unsigned>(channels));
    p32(o, static_cast<uint32_t>(rate));
    p32(o, static_cast<uint32_t>(rate * channels * 2));
    p16(o, static_cast<unsigned>(channels * 2));
    p16(o, 16);
    o.insert(o.end(), { 'd', 'a', 't', 'a' });
    p32(o, static_cast<uint32_t>(samples.size()));
    append(o, samples);
    if (samples.size() & 1) {
        o.push_back(0);
    }
    write_file(path, o);
}

Bytes wav_read(const fs::path& path, int channels, int rate = 48000)
{
    Bytes d = read_file(path);
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(&d[8], "WAVE", 4)) {
        throw ValueError(path.string() + ": not a WAV file");
    }
    size_t position = 12;
    Bytes data;
    int got_channels = 0, got_rate = 0, bits = 0;
    while (position + 8 <= d.size()) {
        std::string name(reinterpret_cast<const char*>(&d[position]), 4);
        uint32_t size = u32(d, position + 4);
        if (name == "fmt ") {
            got_channels = u16(d, position + 10);
            got_rate = static_cast<int>(u32(d, position + 12));
            bits = u16(d, position + 22);
        }
        else if (name == "data") {
            data = slice(d, position + 8, position + 8 + size);
        }
        position += 8 + size + (size & 1);
    }
    if (bits != 16 || got_channels != channels || got_rate != rate) {
        throw ValueError(path.string() + ": expected 16-bit PCM, " + std::to_string(channels) + " channel(s) at " + std::to_string(rate) + " Hz");
    }
    return data;
}

// ---- CCS (ccs.py) ----

int alpha_to_png(int a)
{
    return (a * 255 + 64) / 128;
}
int alpha_from_png(int a)
{
    return (a * 128 + 127) / 255;
}

std::string latin1(const Bytes& b)
{
    return std::string(b.begin(), b.end());
}

// name_field: a 32-byte Index name (Latin-1 text; object names end with a 16-bit source index).
Json name_field(const Bytes& field)
{
    size_t z = std::find(field.begin(), field.end(), 0) - field.begin();
    std::string text = latin1(slice(field, 0, z));
    Bytes padded(text.begin(), text.end());
    padded.resize(32, 0);
    if (field == padded) {
        return Json(latin1_to_utf8(text));
    }
    uint16_t source = u16(field, 30);
    Bytes with(text.begin(), text.end());
    with.resize(30, 0);
    p16(with, source);
    Json o = Json::object();
    o.set("name", latin1_to_utf8(text));
    if (field == with) {
        o.set("file", static_cast<long long>(source));
    }
    else {
        o.set("raw", hex(field));
    }
    return o;
}

Bytes name_bytes(const Json& v)
{
    if (v.is_string()) {
        std::string s = utf8_to_latin1(v.str());
        Bytes b(s.begin(), s.end());
        b.resize(32, 0);
        return b;
    }
    if (const Json* raw = v.find("raw")) {
        return unhex(raw->str());
    }
    std::string s = utf8_to_latin1(v.at("name").str());
    Bytes b(s.begin(), s.end());
    b.resize(30, 0);
    p16(b, static_cast<unsigned>(v.at("file").as_int()));
    return b;
}

std::optional<Json> header_fields(const Bytes& p)
{
    if (p.size() < 48 || std::memcmp(p.data(), "CCSF", 4) != 0) {
        return std::nullopt;
    }
    uint16_t version = u16(p, 36), padding = u16(p, 38);
    uint32_t frame_max = u32(p, 40), scenes = u32(p, 44);
    if (p.size() != 48 + static_cast<size_t>(scenes) * 4) {
        return std::nullopt;
    }
    Json f = Json::object();
    f.set("name", name_field(slice(p, 4, 36)));
    f.set("version", static_cast<long long>(version));
    f.set("frames", static_cast<long long>(frame_max));
    Json sc = Json::array();
    for (uint32_t i = 0; i < scenes; i++) {
        sc.push(static_cast<long long>(u32(p, 48 + i * 4u)));
    }
    f.set("scenes", sc);
    if (padding) {
        f.set("padding", static_cast<long long>(padding));
    }
    if (name_bytes(f.at("name")) != slice(p, 4, 36)) {
        return std::nullopt;
    }
    return f;
}

// floats(): float32 values f32'ed, or none when a value is NaN.
std::optional<Json> floats(const Bytes& raw)
{
    Json a = Json::array();
    for (size_t i = 0; i + 4 <= raw.size(); i += 4) {
        float v = f32at(raw, i);
        if (std::isnan(v)) {
            return std::nullopt;
        }
        a.push(f32j(v));
    }
    return a;
}

bool py_isalnum(unsigned char c)
{
    static const char* table =
        "0000000000000000000000000000000000000000000000001111111111000000011111111111111111111111111000000111111111111111111111111110000000000000000000000000000000000000000000000010000000110100011011101111111111111111111111101111111111111111111111111111111011111111";
    return table[c] == '1';
}

std::string py_lower(const std::string& s)
{
    std::string o = s;
    for (char& ch : o) {
        unsigned char c = static_cast<unsigned char>(ch);
        if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) {
            ch = static_cast<char>(c + 0x20);
        }
    }
    return o;
}

// safe_name over Latin-1 text: kept characters, '_' for the rest, ~n for repeats (case-blind).
std::string safe_name(const std::string& name, std::set<std::string>& used)
{
    std::string stem;
    for (unsigned char c : name) {
        stem += py_isalnum(c) || c == '_' || c == '-' || c == '.' ? static_cast<char>(c) : '_';
    }
    if (stem.empty()) {
        stem = "unnamed";
    }
    std::string candidate = stem;
    int n = 1;
    while (used.count(py_lower(candidate))) {
        n++;
        candidate = stem + "~" + std::to_string(n);
    }
    used.insert(py_lower(candidate));
    return candidate;
}

std::vector<std::array<uint8_t, 4>> palette_colours(const Bytes& d, size_t offset, uint32_t* count_out)
{
    uint32_t count = u32(d, offset + 24);
    std::vector<std::array<uint8_t, 4>> c;
    for (uint32_t i = 0; i < count; i++) {
        size_t at = offset + 28 + i * 4u;
        need(d, at, 4);
        c.push_back({ d[at], d[at + 1], d[at + 2], static_cast<uint8_t>(alpha_to_png(d[at + 3])) });
    }
    *count_out = count;
    return c;
}

// TEXTURE_HEADER '<IIIBBBBBBHHHI' and CLUT_HEADER '<IIBBBBHHI'
Bytes texture_header(const Json& e, int mipmap, int tw, int th, uint32_t words)
{
    Bytes o;
    p32(o, static_cast<uint32_t>(e.at("texture").as_int()));
    p32(o, static_cast<uint32_t>(e.at("clut").as_int()));
    p32(o, static_cast<uint32_t>(e.at("blit").as_int()));
    p8(o, static_cast<unsigned>(e.at("flag").as_int()));
    p8(o, static_cast<unsigned>(e.at("psm").as_int()));
    p8(o, static_cast<unsigned>(mipmap));
    p8(o, static_cast<unsigned>(e.at("aref").as_int()));
    p8(o, static_cast<unsigned>(tw));
    p8(o, static_cast<unsigned>(th));
    p16(o, static_cast<unsigned>(e.has("fill") ? e.at("fill").as_int() : 0xCDCD));
    p16(o, static_cast<unsigned>(e.at("x").as_int()));
    p16(o, static_cast<unsigned>(e.at("y").as_int()));
    p32(o, words);
    return o;
}

Json texture_fields(const Bytes& h)
{
    Json f = Json::object();
    f.set("clut", static_cast<long long>(u32(h, 4)));
    f.set("blit", static_cast<long long>(u32(h, 8)));
    f.set("flag", static_cast<long long>(h[12]));
    f.set("psm", static_cast<long long>(h[13]));
    f.set("aref", static_cast<long long>(h[15]));
    f.set("x", static_cast<long long>(u16(h, 20)));
    f.set("y", static_cast<long long>(u16(h, 22)));
    uint16_t fill = u16(h, 18);
    if (fill != 0xCDCD) {
        f.set("fill", static_cast<long long>(fill));
    }
    return f;
}

Bytes clut_header(const Json& e, uint32_t count)
{
    Bytes o;
    p32(o, static_cast<uint32_t>(e.at("clut").as_int()));
    p32(o, static_cast<uint32_t>(e.at("blit").as_int()));
    p8(o, static_cast<unsigned>(e.at("flag").as_int()));
    p8(o, static_cast<unsigned>(e.at("cpsm").as_int()));
    unsigned pad0 = 0, pad1 = 0;
    if (const Json* p = e.find("padding")) {
        pad0 = static_cast<unsigned>((*p)[0].as_int());
        pad1 = static_cast<unsigned>((*p)[1].as_int());
    }
    p8(o, pad0);
    p8(o, pad1);
    p16(o, static_cast<unsigned>(e.at("x").as_int()));
    p16(o, static_cast<unsigned>(e.at("y").as_int()));
    p32(o, count);
    return o;
}

Json clut_fields(const Bytes& h)
{
    Json f = Json::object();
    f.set("blit", static_cast<long long>(u32(h, 4)));
    f.set("flag", static_cast<long long>(h[8]));
    f.set("cpsm", static_cast<long long>(h[9]));
    f.set("x", static_cast<long long>(u16(h, 12)));
    f.set("y", static_cast<long long>(u16(h, 14)));
    if (h[10] || h[11]) {
        Json pad = Json::array();
        pad.push(static_cast<long long>(h[10]));
        pad.push(static_cast<long long>(h[11]));
        f.set("padding", pad);
    }
    return f;
}

struct Level {
    int w, h;
    Bytes image;
    std::optional<uint32_t> position;
};

// decode_texture: the levels (rows top first) and the 28-byte header, or none.
std::optional<std::pair<std::vector<Level>, Bytes>> decode_texture(const Bytes& p)
{
    uint8_t psm = u8(p, 13), mips = u8(p, 14), wlog = u8(p, 16), hlog = u8(p, 17);
    uint32_t words = u32(p, 24);
    int width = 1 << wlog, height = 1 << hlog, bits = psm == 0x13 ? 8 : psm == 0x14 ? 4 : psm == 0x00 ? 32 : 0;
    if (!bits) {
        return std::nullopt;
    }
    std::vector<Level> levels;
    size_t position = 28;
    for (int level = 0; level <= mips; level++) {
        std::optional<uint32_t> position_word;
        if (level) {
            position_word = u32(p, position);
            words = u32(p, position + 4);
            position += 8;
        }
        Bytes pixels = slice(p, position, position + static_cast<size_t>(words) * 4);
        position += static_cast<size_t>(words) * 4;
        int w = std::max(width >> level, 1), h = std::max(height >> level, 1);
        if (pixels.size() != (static_cast<size_t>(w) * h * bits + 7) / 8) {
            return std::nullopt;
        }
        std::vector<Bytes> rows;
        for (int y = 0; y < h; y++) {
            Bytes r;
            for (int x = 0; x < w; x++) {
                size_t i = static_cast<size_t>(y) * w + x;
                if (bits == 32) { // (RGBA, the GS's alpha 0-128 as a PNG's 0-255)
                    r.insert(r.end(), { pixels[i * 4], pixels[i * 4 + 1], pixels[i * 4 + 2], static_cast<uint8_t>(std::min(alpha_to_png(pixels[i * 4 + 3]), 255)) });
                    continue;
                }
                r.push_back(bits == 8 ? pixels[i] : static_cast<uint8_t>((pixels[i >> 1] >> (4 * (x & 1))) & 0xF));
            }
            rows.push_back(r);
        }
        Bytes image;
        for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
            append(image, *it);
        }
        levels.push_back({ w, h, image, position_word });
    }
    if (position != p.size()) {
        return std::nullopt;
    }
    return std::make_pair(levels, slice(p, 0, 28));
}

Bytes encode_pixels(const Bytes& image, int w, int h, int bits)
{
    long row = bits == 32 ? w * 4L : w;
    std::vector<Bytes> rows;
    for (int y = 0; y < h; y++) {
        rows.emplace_back(image.begin() + y * row, image.begin() + (y + 1) * row);
    }
    Bytes flat;
    for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
        append(flat, *it);
    }
    if (bits == 32) {
        for (size_t i = 3; i < flat.size(); i += 4) {
            flat[i] = static_cast<uint8_t>(alpha_from_png(flat[i]));
        }
        return flat;
    }
    if (bits == 8) {
        return flat;
    }
    Bytes o;
    for (size_t i = 0; i + 1 < flat.size(); i += 2) {
        o.push_back(static_cast<uint8_t>(flat[i] | flat[i + 1] << 4));
    }
    return o;
}

std::string posix(const fs::path& rel)
{
    return rel.generic_u8string();
}

} // namespace

Bytes animation_bytes(const Json& animation)
{
    return animation_encode(animation);
}

bool png_rgba(const std::vector<uint8_t>& data, int* w, int* h, std::vector<uint8_t>* rgba, std::string* error)
{
    try {
        PngImage img = png_parse(Bytes(data.begin(), data.end()), fs::path("image"));
        *w = img.w;
        *h = img.h;
        rgba->clear();
        if (!img.indexed) {
            rgba->assign(img.pixels.begin(), img.pixels.end());
            return true;
        }
        for (uint8_t i : img.pixels) {
            std::array<uint8_t, 4> c = i < img.palette.size() ? img.palette[i] : std::array<uint8_t, 4> { 0, 0, 0, 0 };
            rgba->insert(rgba->end(), c.begin(), c.end());
        }
        return true;
    }
    catch (const std::exception& e) {
        if (error) {
            *error = e.what();
        }
        return false;
    }
}

std::set<int> png_alpha_values(const fs::path& path)
{
    PngImage img = png_read(path);
    std::set<int> out;
    if (img.indexed) {
        std::set<uint8_t> used(img.pixels.begin(), img.pixels.end());
        for (uint8_t i : used) {
            out.insert(img.palette.at(i)[3]);
        }
    }
    else {
        for (size_t i = 3; i < img.pixels.size(); i += 4) {
            out.insert(img.pixels[i]);
        }
    }
    return out;
}

fs::path safe_relative(const std::string& utf8)
{
    // Separators either way round ('\\' too: zips written on Windows); no part may be empty
    // (except a trailing one), "." or "..", nor hold ':' (a drive, or an NTFS stream); not absolute.
    std::string s = utf8;
    std::replace(s.begin(), s.end(), '\\', '/');
    if (s.empty() || s[0] == '/') {
        throw std::runtime_error("unsafe path '" + utf8 + "': absolute");
    }
    size_t start = 0;
    while (start <= s.size()) {
        size_t end = s.find('/', start);
        std::string part = s.substr(start, end == std::string::npos ? std::string::npos : end - start);
        bool last = end == std::string::npos;
        if ((part.empty() && !last) || part == "." || part == ".." || part.find(':') != std::string::npos) {
            throw std::runtime_error("unsafe path '" + utf8 + "': it could leave its folder");
        }
        if (last) {
            break;
        }
        start = end + 1;
    }
    fs::path p = fs::u8path(s);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) {
        throw std::runtime_error("unsafe path '" + utf8 + "': absolute");
    }
    return p;
}

void write_png_indexed(const fs::path& path, int w, int h, const Bytes& indices, const std::vector<std::array<uint8_t, 4>>& palette)
{
    png_write_indexed(path, w, h, indices, palette);
}

void write_png_rgba(const fs::path& path, int w, int h, const Bytes& rgba)
{
    png_write_rgba(path, w, h, rgba);
}

void ccs_unpack(const Bytes& data, const fs::path& directory)
{
    fs::create_directories(directory);
    std::vector<ChunkAt> found = walk(data);
    std::vector<std::string> names; // Latin-1
    std::map<uint32_t, size_t> palettes;
    for (const ChunkAt& c : found) {
        if (c.kind == 0x0002) {
            uint32_t files = u32(data, c.offset + 8), objects = u32(data, c.offset + 12);
            size_t base = c.offset + 16 + static_cast<size_t>(files) * 32;
            for (uint32_t i = 0; i < objects; i++) {
                Bytes slot = slice(data, base + i * 32u, base + i * 32u + 32);
                size_t z = std::find(slot.begin(), slot.end(), 0) - slot.begin();
                names.push_back(latin1(slice(slot, 0, z)));
            }
        }
        else if (c.kind == 0x0400) {
            palettes[u32(data, c.offset + 8)] = c.offset;
        }
    }
    std::set<uint32_t> texture_cluts;
    for (const ChunkAt& c : found) {
        if (c.kind == 0x0300) {
            texture_cluts.insert(u32(data, c.offset + 12));
        }
    }
    auto label = [&](uint32_t index) { return index < names.size() ? names[index] : "#" + std::to_string(index); };
    std::map<std::string, std::set<std::string>> used;
    Bytes other;
    Json entries = Json::array();
    auto raw = [&](size_t offset, size_t end) {
        end = std::min(end, data.size());
        if (entries.size()) {
            Json& last = entries[entries.size() - 1];
            if (const Json* r = last.find("raw")) {
                if (static_cast<size_t>((*r)[0].as_int() + (*r)[1].as_int()) == other.size()) {
                    Json nr = Json::array();
                    nr.push((*r)[0]);
                    nr.push(static_cast<long long>((*r)[1].as_int() + static_cast<long long>(end - offset)));
                    last.set("raw", nr);
                    append(other, slice(data, offset, end));
                    return;
                }
            }
        }
        Json e = Json::object();
        Json r = Json::array();
        r.push(static_cast<long long>(other.size()));
        r.push(static_cast<long long>(end - offset));
        e.set("raw", r);
        entries.push(e);
        append(other, slice(data, offset, end));
    };
    auto write_named = [&](const std::string& folder, const std::string& name, const Bytes& content) {
        std::string file = safe_name(name, used[folder]);
        fs::path rel = fs::u8path(folder) / fs::u8path(latin1_to_utf8(file));
        fs::create_directories(directory / folder);
        write_file(directory / rel, content);
        return posix(rel);
    };
    Bytes audio;
    bool streaming = false;
    std::vector<StreamChunk> stream;
    size_t stream_index = 0;
    for (const ChunkAt& c : found) {
        uint16_t kind_word = u16(data, c.offset), tag = u16(data, c.offset + 2);
        Bytes payload = slice(data, c.offset + 8, c.end);
        if (streaming) {
            stream.push_back({ kind_word, tag, payload });
            continue;
        }
        Json entry = Json::object();
        entry.set("type", chunk_name(kind_word));
        if (tag != TAG) {
            entry.set("tag", static_cast<long long>(tag));
        }
        if (static_cast<size_t>(c.words) * 4 != payload.size()) {
            entry.set("words", static_cast<long long>(c.words));
        }
        bool keep = true;
        std::optional<Json> header = kind_word == 0x0001 ? header_fields(payload) : std::nullopt;
        if (kind_word == 0x0001 && header) {
            for (const auto& [k, v] : header->members()) {
                entry.set(k, v);
            }
        }
        else if (kind_word == 0x0003 && payload.empty()) {
        }
        else if (kind_word == 0x0002) {
            uint32_t files = u32(payload, 0), objects = u32(payload, 4);
            Json fl = Json::array(), ol = Json::array();
            for (uint32_t i = 0; i < files; i++) {
                fl.push(name_field(slice(payload, 8 + i * 32u, 40 + i * 32u)));
            }
            size_t base = 8 + static_cast<size_t>(files) * 32;
            for (uint32_t i = 0; i < objects; i++) {
                ol.push(name_field(slice(payload, base + i * 32u, base + 32 + i * 32u)));
            }
            entry.set("files", fl);
            entry.set("objects", ol);
            if (base + static_cast<size_t>(objects) * 32 != payload.size()) {
                entry.set("tail", hex(slice(payload, base + static_cast<size_t>(objects) * 32, payload.size())));
            }
        }
        else if (setup_kind(kind_word)) {
            try {
                Json fields = setup_decode(kind_word, payload);
                if (setup_encode(kind_word, fields) != payload) {
                    throw ValueError("not reproducible");
                }
                entry.set("fields", fields);
            }
            catch (const std::runtime_error&) {
                raw(c.offset, c.end);
                keep = false;
            }
        }
        else if (kind_word == 0x0300) {
            uint32_t texture = u32(payload, 0), clut = u32(payload, 4);
            auto decoded = decode_texture(payload);
            bool direct = payload.size() > 13 && payload[13] == 0x00; // (32-bit colour: no palette)
            if (!decoded || (!direct && !palettes.count(clut))) {
                raw(c.offset, c.end);
                keep = false;
            }
            else {
                auto& [levels, header] = *decoded;
                uint32_t count = 0;
                std::vector<std::array<uint8_t, 4>> colours;
                if (!direct) {
                    colours = palette_colours(data, palettes[clut], &count);
                }
                std::string name = label(texture);
                entry.set("texture", static_cast<long long>(texture));
                Json fields = texture_fields(header);
                Json check = entry;
                for (const auto& [k, v] : fields.members()) {
                    check.set(k, v);
                }
                if (texture_header(check, header[14], header[16], header[17], u32(header, 24)) == header) {
                    for (const auto& [k, v] : fields.members()) {
                        entry.set(k, v);
                    }
                }
                else {
                    entry.set("header", hex(header));
                }
                Json images = Json::array();
                std::string stem = safe_name(name, used["textures"]);
                fs::create_directories(directory / "textures");
                for (size_t level = 0; level < levels.size(); level++) {
                    std::string file = level ? stem + ".mip" + std::to_string(level) + ".png" : stem + ".png";
                    fs::path rel = fs::path("textures") / fs::u8path(latin1_to_utf8(file));
                    if (direct) {
                        png_write_rgba(directory / rel, levels[level].w, levels[level].h, levels[level].image);
                    }
                    else {
                        png_write_indexed(directory / rel, levels[level].w, levels[level].h, levels[level].image, colours);
                    }
                    Json item = Json::object();
                    item.set("image", posix(rel));
                    if (level) {
                        item.set("position", static_cast<long long>(*levels[level].position));
                    }
                    images.push(item);
                }
                entry.set("images", images);
            }
        }
        else if (kind_word == 0x0400) {
            uint32_t clut = u32(payload, 0);
            uint32_t count;
            auto colours = palette_colours(data, c.offset, &count);
            if (payload.size() != 20 + static_cast<size_t>(count) * 4) {
                raw(c.offset, c.end);
                keep = false;
            }
            else {
                entry.set("clut", static_cast<long long>(clut));
                Json fields = clut_fields(slice(payload, 0, 20));
                Json check = entry;
                for (const auto& [k, v] : fields.members()) {
                    check.set(k, v);
                }
                if (clut_header(check, count) == slice(payload, 0, 20)) {
                    for (const auto& [k, v] : fields.members()) {
                        entry.set(k, v);
                    }
                }
                else {
                    entry.set("header", hex(slice(payload, 0, 20)));
                }
                if (!texture_cluts.count(clut)) {
                    std::string file = safe_name(label(clut), used["palettes"]) + ".png";
                    fs::path rel = fs::path("palettes") / fs::u8path(latin1_to_utf8(file));
                    fs::create_directories(directory / "palettes");
                    Bytes rgba;
                    for (const auto& col : colours) {
                        rgba.insert(rgba.end(), col.begin(), col.end());
                    }
                    png_write_rgba(directory / rel, static_cast<int>(count), 1, rgba);
                    entry.set("palette", posix(rel));
                }
            }
        }
        else if (kind_word == 0x0100 && (payload.size() == 12 || payload.size() == 16)) {
            static const char* keys[] = { "object", "parent", "model", "shadow" };
            for (size_t i = 0; i < payload.size() / 4; i++) {
                entry.set(keys[i], static_cast<long long>(u32(payload, i * 4)));
            }
            entry.set("name", latin1_to_utf8(label(u32(payload, 0))));
        }
        else if (kind_word == 0x0200 && payload.size() == 16 && floats(slice(payload, 8, 12))) {
            uint32_t material = u32(payload, 0), texture = u32(payload, 4), extra = u32(payload, 12);
            entry.set("material", static_cast<long long>(material));
            entry.set("texture", static_cast<long long>(texture));
            entry.set("alpha", f32j(f32at(payload, 8)));
            entry.set("crop_u", static_cast<long long>(extra & 0xFFFF));
            entry.set("crop_v", static_cast<long long>(extra >> 16));
            entry.set("name", latin1_to_utf8(label(material)));
        }
        else if (kind_word == 0x0900 && payload.size() >= 8 && payload.size() == 8 + static_cast<size_t>(u32(payload, 4)) * 4) {
            uint32_t clump = u32(payload, 0), count = u32(payload, 4);
            entry.set("clump", static_cast<long long>(clump));
            Json nodes = Json::array();
            for (uint32_t i = 0; i < count; i++) {
                nodes.push(static_cast<long long>(u32(payload, 8 + i * 4u)));
            }
            entry.set("nodes", nodes);
            entry.set("name", latin1_to_utf8(label(clump)));
        }
        else if ((kind_word == 0x1300 || kind_word == 0x1400) && payload.size() >= 4 && floats(slice(payload, 4, payload.size()))) {
            Json values = *floats(slice(payload, 4, payload.size()));
            entry.set("object", static_cast<long long>(u32(payload, 0)));
            entry.set("name", latin1_to_utf8(label(u32(payload, 0))));
            Json pos = Json::array(), rot = Json::array();
            for (size_t i = 0; i < values.size(); i++) {
                (i < 3 ? pos : rot).push(values[i]);
            }
            entry.set("position", pos);
            if (kind_word == 0x1400) {
                entry.set("rotation", rot);
            }
        }
        else if (kind_word == 0x2200 && [&] {
                     uint32_t b;
                     Bytes s;
                     return decode_pcm(payload, true, &b, &s);
                 }()) {
            uint32_t blocks;
            Bytes samples;
            decode_pcm(payload, true, &blocks, &samples);
            entry.set("blocks", static_cast<long long>(blocks));
            entry.set("audio", "audio.wav");
            append(audio, samples);
        }
        else if (kind_word == 0x0005 && std::all_of(found.begin(), found.end(), [&](const ChunkAt& x) {
                     return x.offset <= c.offset || static_cast<size_t>(x.words) * 4 == x.end - x.offset - 8;
                 })) {
            Json v = Json::array();
            for (size_t i = 0; i + 4 <= payload.size(); i += 4) {
                v.push(static_cast<long long>(u32(payload, i)));
            }
            entry.set("v", v);
            streaming = true;
            stream_index = entries.size();
        }
        else if ((kind_word == 0x0700 || kind_word == 0x0800 || kind_word == 0x0B00) && !payload.empty()) {
            const char* folder = kind_word == 0x0700 ? "animations" : kind_word == 0x0800 ? "models" : "collisions";
            std::string name = label(u32(payload, 0));
            try {
                Json decoded = kind_word == 0x0700 ? animation_decode(payload) : kind_word == 0x0800 ? model_decode(payload) : collision_decode(payload);
                std::string text = dumps(decoded);
                Json back = parse(text);
                Bytes again = kind_word == 0x0700 ? animation_encode(back) : kind_word == 0x0800 ? model_encode(back) : collision_encode(back);
                if (again != payload) {
                    throw ValueError("not reproducible");
                }
                entry.set("data", write_named(folder, name + ".json", Bytes(text.begin(), text.end())));
            }
            catch (const std::runtime_error&) {
                entry.set("data", write_named(folder, name + ".bin", payload));
            }
        }
        else {
            raw(c.offset, c.end);
            keep = false;
        }
        if (keep) {
            entries.push(entry);
        }
    }
    if (streaming) {
        Json& stream_entry = entries[stream_index];
        bool has_pcm = std::any_of(stream.begin(), stream.end(), [](const StreamChunk& s) { return s.kind == 0x2201; });
        if (stream.size() < 16 && !has_pcm) {
            Json lines = Json::array();
            for (const StreamChunk& s : stream) {
                lines.push(decode_frame_line(s, audio));
            }
            stream_entry.set("stream", lines);
        }
        else {
            stream_entry.set("frames", "frames.json");
            std::string text = "[";
            for (size_t i = 0; i < stream.size(); i++) {
                text += (i ? ",\n" : "\n") + decode_frame_line(stream[i], audio).dump(",", ":");
            }
            text += "\n]\n";
            write_text(directory / "frames.json", text);
        }
    }
    if (!audio.empty()) {
        wav_write(directory / "audio.wav", audio, 2);
    }
    if (!other.empty()) {
        write_file(directory / "other.bin", other);
    }
    Json root = Json::object();
    root.set("chunks", entries);
    write_text(directory / "ccs.json", dumps(root));
}

static Bytes pack_folder(const fs::path& directory)
{
    if (fs::is_directory(directory / "blender")) { // (archive.pack_member: Blender's edits first)
        for (const std::string& path : gltf_import(directory)) {
            ps2_log("[assets] %s: rebuilt from Blender", (directory / fs::u8path(path)).u8string().c_str());
        }
    }
    Json manifest = parse(read_text(directory / "ccs.json"));
    Bytes other = fs::exists(directory / "other.bin") ? read_file(directory / "other.bin") : Bytes();
    std::map<int64_t, std::vector<std::array<uint8_t, 4>>> clut_colours;
    for (const Json& e : manifest.at("chunks").items()) {
        if (const Json* t = e.find("type"); t && t->str() == "Texture") {
            PngImage img = png_read(directory / upath(e.at("images")[0].at("image").str()));
            int64_t clut = e.has("header") ? static_cast<int64_t>(u32(unhex(e.at("header").str()), 4)) : e.at("clut").as_int();
            clut_colours[clut] = img.palette;
        }
    }
    Bytes audio = fs::exists(directory / "audio.wav") ? wav_read(directory / "audio.wav", 2) : Bytes();
    size_t position = 0;
    Bytes out;
    for (const Json& e : manifest.at("chunks").items()) {
        if (const Json* r = e.find("raw")) {
            size_t offset = static_cast<size_t>((*r)[0].as_int()), size = static_cast<size_t>((*r)[1].as_int());
            append(out, slice(other, offset, offset + size));
            continue;
        }
        uint16_t kind = chunk_kind(e.at("type").str());
        Bytes payload;
        if (kind == 0x0001 && e.has("name")) {
            payload = { 'C', 'C', 'S', 'F' };
            append(payload, name_bytes(e.at("name")));
            p16(payload, static_cast<unsigned>(e.at("version").as_int()));
            p16(payload, static_cast<unsigned>(e.has("padding") ? e.at("padding").as_int() : 0));
            p32(payload, static_cast<uint32_t>(e.at("frames").as_int()));
            p32(payload, static_cast<uint32_t>(e.at("scenes").size()));
            for (const Json& s : e.at("scenes").items()) {
                p32(payload, static_cast<uint32_t>(s.as_int()));
            }
        }
        else if (kind == 0x0003 && [&] {
                     for (const auto& [k, v] : e.members()) {
                         if (k != "type" && k != "tag" && k != "words") {
                             return false;
                         }
                     }
                     return true;
                 }()) {
        }
        else if (kind == 0x0002) {
            p32(payload, static_cast<uint32_t>(e.at("files").size()));
            p32(payload, static_cast<uint32_t>(e.at("objects").size()));
            for (const Json& n : e.at("files").items()) {
                append(payload, name_bytes(n));
            }
            for (const Json& n : e.at("objects").items()) {
                append(payload, name_bytes(n));
            }
            if (const Json* t = e.find("tail")) {
                append(payload, unhex(t->str()));
            }
        }
        else if (setup_kind(kind) && e.has("fields")) {
            payload = setup_encode(kind, e.at("fields"));
        }
        else if (kind == 0x0300) {
            Bytes header = e.has("header") ? unhex(e.at("header").str()) : Bytes(28, 0);
            int psm = e.has("header") ? header[13] : static_cast<int>(e.at("psm").as_int());
            int bits = psm == 0x13 ? 8 : psm == 0x00 ? 32 : 4;
            std::vector<std::pair<const Json*, Bytes>> levels;
            const Json& images = e.at("images");
            for (size_t level = 0; level < images.size(); level++) {
                PngImage img = png_read(directory / upath(images[level].at("image").str()));
                if (bits == 32 && img.indexed) { // (a 32-bit texture saved as an indexed PNG: its colours)
                    Bytes rgba;
                    for (uint8_t i : img.pixels) {
                        auto c = i < img.palette.size() ? img.palette[i] : std::array<uint8_t, 4> { 0, 0, 0, 0 };
                        rgba.insert(rgba.end(), c.begin(), c.end());
                    }
                    img.pixels = rgba;
                    img.indexed = false;
                }
                else if (bits != 32 && !img.indexed) {
                    throw ValueError(images[level].at("image").str() + ": an 8- or 4-bit texture's image must be an indexed PNG (its colours are the palette's); make the texture 32-bit (psm 0) for a full-colour image");
                }
                if (level == 0) {
                    auto bitlen = [](int v) { int n = 0; while (v) { n++; v >>= 1; } return n; };
                    header[16] = static_cast<uint8_t>(bitlen(img.w) - 1);
                    header[17] = static_cast<uint8_t>(bitlen(img.h) - 1);
                    header[14] = static_cast<uint8_t>(images.size() - 1);
                }
                levels.emplace_back(&images[level], encode_pixels(img.pixels, img.w, img.h, bits));
            }
            uint32_t words = static_cast<uint32_t>(levels[0].second.size() / 4);
            header[24] = static_cast<uint8_t>(words);
            header[25] = static_cast<uint8_t>(words >> 8);
            header[26] = static_cast<uint8_t>(words >> 16);
            header[27] = static_cast<uint8_t>(words >> 24);
            if (!e.has("header")) {
                header = texture_header(e, header[14], header[16], header[17], words);
            }
            payload = header;
            append(payload, levels[0].second);
            for (size_t i = 1; i < levels.size(); i++) {
                p32(payload, static_cast<uint32_t>(levels[i].first->at("position").as_int()));
                p32(payload, static_cast<uint32_t>(levels[i].second.size() / 4));
                append(payload, levels[i].second);
            }
        }
        else if (kind == 0x0400) {
            std::vector<std::array<uint8_t, 4>> colours;
            if (const Json* pal = e.find("palette")) {
                PngImage img = png_read(directory / upath(pal->str()));
                for (int i = 0; i < img.w; i++) {
                    colours.push_back({ img.pixels[i * 4u], img.pixels[i * 4u + 1], img.pixels[i * 4u + 2], img.pixels[i * 4u + 3] });
                }
            }
            else {
                colours = clut_colours.at(e.at("clut").as_int());
            }
            if (e.has("header")) {
                payload = slice(unhex(e.at("header").str()), 0, 16);
                p32(payload, static_cast<uint32_t>(colours.size()));
            }
            else {
                payload = clut_header(e, static_cast<uint32_t>(colours.size()));
            }
            for (const auto& c : colours) {
                payload.insert(payload.end(), { c[0], c[1], c[2], static_cast<uint8_t>(alpha_from_png(c[3])) });
            }
        }
        else if (kind == 0x0100) {
            for (const char* k : { "object", "parent", "model", "shadow" }) {
                if (e.has(k)) {
                    p32(payload, static_cast<uint32_t>(e.at(k).as_int()));
                }
            }
        }
        else if (kind == 0x0200) {
            p32(payload, static_cast<uint32_t>(e.at("material").as_int()));
            p32(payload, static_cast<uint32_t>(e.at("texture").as_int()));
            pf(payload, e.at("alpha").as_double());
            p32(payload, static_cast<uint32_t>(e.at("crop_u").as_int() | e.at("crop_v").as_int() << 16));
        }
        else if (kind == 0x0900) {
            p32(payload, static_cast<uint32_t>(e.at("clump").as_int()));
            p32(payload, static_cast<uint32_t>(e.at("nodes").size()));
            for (const Json& n : e.at("nodes").items()) {
                p32(payload, static_cast<uint32_t>(n.as_int()));
            }
        }
        else if (kind == 0x1300 || kind == 0x1400) {
            p32(payload, static_cast<uint32_t>(e.at("object").as_int()));
            for (const Json& v : e.at("position").items()) {
                pf(payload, v.as_double());
            }
            if (const Json* r = e.find("rotation")) {
                for (const Json& v : r->items()) {
                    pf(payload, v.as_double());
                }
            }
        }
        else if (kind == 0x2200 && e.has("blocks")) {
            size_t size = static_cast<size_t>(e.at("blocks").as_int()) * BLOCK * 4;
            payload = encode_pcm(static_cast<uint32_t>(e.at("blocks").as_int()), slice(audio, position, position + size), true);
            position += size;
        }
        else if (kind == 0x0005 && (e.has("frames") || e.has("stream"))) {
            for (const Json& w : e.at("v").items()) {
                p32(payload, static_cast<uint32_t>(w.as_int()));
            }
            p16(out, kind);
            p16(out, static_cast<unsigned>(e.has("tag") ? e.at("tag").as_int() : TAG));
            p32(out, static_cast<uint32_t>(payload.size() / 4));
            append(out, payload);
            Json lines = e.has("stream") ? e.at("stream") : parse(read_text(directory / "frames.json"));
            for (const Json& line : lines.items()) {
                append(out, encode_frame_line(line, audio, position));
            }
            continue;
        }
        else if (kind == 0x0700 || kind == 0x0800 || kind == 0x0B00) {
            fs::path path = directory / upath(e.at("data").str());
            if (path.extension() == ".json") {
                Json j = parse(read_text(path));
                payload = kind == 0x0700 ? animation_encode(j) : kind == 0x0800 ? model_encode(j) : collision_encode(j);
            }
            else {
                payload = read_file(path);
            }
        }
        else {
            throw ValueError(directory.string() + ": cannot pack chunk " + e.dump());
        }
        uint32_t words = static_cast<uint32_t>(e.has("words") ? e.at("words").as_int() : static_cast<int64_t>(payload.size() / 4));
        p16(out, kind);
        p16(out, static_cast<unsigned>(e.has("tag") ? e.at("tag").as_int() : TAG));
        p32(out, words);
        append(out, payload);
    }
    if (position < audio.size()) {
        throw ValueError(directory.string() + "/audio.wav is longer than its PCM chunks hold");
    }
    return out;
}


// ---- Shared looks (looks.cpp): chunks and models' layouts ----

std::vector<CcsChunk> ccs_chunks(const std::vector<uint8_t>& data)
{
    std::vector<CcsChunk> out;
    try {
        for (const ChunkAt& c : walk(data)) {
            if (c.end > data.size() || c.end < c.offset + 8) {
                throw std::runtime_error("a chunk runs past the file's end");
            }
            out.push_back({ c.offset, c.kind, c.end });
        }
    }
    catch (const StructError&) {
        throw std::runtime_error("a chunk runs past the file's end");
    }
    catch (const ValueError& e) {
        throw std::runtime_error(e.what());
    }
    size_t end = out.empty() ? 0 : out.back().end;
    if (end != data.size()) {
        throw std::runtime_error("bytes after the last chunk");
    }
    return out;
}

namespace {

// Where a plain CCS file's names are: 30 bytes each. The Header's after "CCSF"; the Index's parts
// after its two counts and its 32-byte source paths, each followed by its path's number.
struct NamePlaces {
    size_t file = 0;
    std::vector<size_t> parts;
};

NamePlaces name_places(const std::vector<uint8_t>& data)
{
    NamePlaces out;
    for (const CcsChunk& c : ccs_chunks(data)) {
        if (c.kind == 0x0001 && !out.file && c.end - c.offset >= 8 + 4 + 32) {
            out.file = c.offset + 8 + 4;
        }
        else if (c.kind == 0x0002 && out.parts.empty() && c.end - c.offset >= 16) {
            const uint64_t paths = u32(data, c.offset + 8), parts = u32(data, c.offset + 12);
            const uint64_t at = c.offset + 16 + paths * 32;
            if (at + parts * 32 > c.end) {
                throw std::runtime_error("its index runs past its end");
            }
            for (uint64_t i = 0; i < parts; i++) {
                out.parts.push_back(static_cast<size_t>(at + i * 32));
            }
        }
    }
    if (!out.file) {
        throw std::runtime_error("no header");
    }
    return out;
}

const size_t kNameBytes = 30;

std::string name_at(const std::vector<uint8_t>& data, size_t at)
{
    const char* s = reinterpret_cast<const char*>(data.data() + at);
    return std::string(s, strnlen(s, kNameBytes));
}

} // namespace

CcsNames ccs_names(const std::vector<uint8_t>& data)
{
    NamePlaces places = name_places(data);
    CcsNames out;
    out.file = name_at(data, places.file);
    for (size_t at : places.parts) {
        out.parts.push_back(name_at(data, at));
    }
    return out;
}

void ccs_rename(std::vector<uint8_t>& data, const std::string& to)
{
    NamePlaces places = name_places(data);
    const std::string from = name_at(data, places.file);
    auto put = [&](size_t at, const std::string& name) {
        if (name.size() >= kNameBytes) {
            throw std::runtime_error("the name " + name + " is too long");
        }
        std::fill_n(data.begin() + static_cast<std::ptrdiff_t>(at), kNameBytes, uint8_t(0));
        std::copy(name.begin(), name.end(), data.begin() + static_cast<std::ptrdiff_t>(at));
    };
    for (size_t at : places.parts) {
        std::string name = name_at(data, at); // ("MDL_cw2hsw00", "OBJ_cwdhsw00l": a kind, then the file's name)
        if (!from.empty() && name.size() > 4 && name[3] == '_' && name.compare(4, from.size(), from) == 0) {
            put(at, name.substr(0, 4) + to + name.substr(4 + from.size()));
        }
    }
    put(places.file, to);
}

Bytes ccs_pack(const fs::path& directory)
{
    Bytes out = pack_folder(directory);
    // A weapon's folder copied under a new name (a mod's weapons.json) still has the original's names inside.
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    };
    if (lower(directory.parent_path().filename().u8string()) == "equip") {
        const std::string name = lower(directory.stem().u8string());
        if (lower(ccs_names(out).file) != name) {
            ccs_rename(out, name);
        }
    }
    return out;
}

namespace {

// Whether rows a and b (arrays of numbers) differ only in the columns `free` lists.
bool rows_alike(const Json& a, const Json& b, const std::set<size_t>& free, std::string* why, const char* what)
{
    if (!a.is_array() || !b.is_array() || a.size() != b.size()) {
        *why = std::string(what) + ": a different count";
        return false;
    }
    for (size_t i = 0; i < a.size(); i++) {
        const Json& ra = a[i];
        const Json& rb = b[i];
        if (!ra.is_array() || !rb.is_array() || ra.size() != rb.size()) {
            *why = std::string(what) + ": a different layout";
            return false;
        }
        for (size_t k = 0; k < ra.size(); k++) {
            if (!free.count(k) && ra[k].dump() != rb[k].dump()) {
                *why = std::string(what) + ": a fixed value differs (a strip, a bone or its weight)";
                return false;
            }
        }
    }
    return true;
}

} // namespace

bool ccs_model_same_layout(const std::vector<uint8_t>& ref, const std::vector<uint8_t>& mod, std::string* why)
{
    if (ref.size() != mod.size()) {
        *why = "a different size";
        return false;
    }
    Json a, b;
    try {
        a = model_decode(ref);
        b = model_decode(mod);
    }
    catch (const std::exception& e) {
        *why = std::string("doesn't read: ") + e.what();
        return false;
    }
    for (const char* k : { "model", "scale", "kind", "flags", "depth_offset", "reserved" }) {
        if (a.at(k).dump() != b.at(k).dump()) {
            *why = std::string("its ") + k + " differs";
            return false;
        }
    }
    const Json& pa = a.at("parts");
    const Json& pb = b.at("parts");
    if (pa.size() != pb.size()) {
        *why = "a different count of parts";
        return false;
    }
    uint16_t base = static_cast<uint16_t>(a.at("kind").as_int()) & 0xFFFE;
    for (size_t i = 0; i < pa.size(); i++) {
        const Json& x = pa[i];
        const Json& y = pb[i];
        if (x.size() != y.size()) {
            *why = "a part's layout differs";
            return false;
        }
        for (const auto& [key, v] : x.members()) {
            const Json* w = y.find(key);
            if (!w) {
                *why = "a part's layout differs";
                return false;
            }
            // Free: positions, normals (not the strip flag after them), colours, texture coordinates.
            std::set<size_t> free;
            if (key == "vertices") {
                free = base == 0x0 ? std::set<size_t> { 0, 1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12 }
                    : base == 0x600 ? std::set<size_t> { 0, 1, 2, 3, 4, 5 }
                                    : std::set<size_t> { 0, 1, 2, 3, 4, 5, 7, 8 };
            }
            else if (key == "positions") {
                free = { 0, 1, 2 };
            }
            else if (key == "weights") {
                free = { 0, 1, 2, 4, 5, 6 }; // (offsets and normals; the bone, its weight and the flag fixed)
            }
            else if (key == "uvs") {
                free = { 0, 1 };
            }
            else {
                if (v.dump() != w->dump()) {
                    *why = "a part's " + key + " differs";
                    return false;
                }
                continue;
            }
            if (!rows_alike(v, *w, free, why, key.c_str())) {
                return false;
            }
        }
    }
    return true;
}


// ---- Every texture of a file (--dump-all-textures) ----

std::vector<CcsTexture> ccs_textures(const std::vector<uint8_t>& data, bool variants)
{
    std::vector<CcsTexture> out;
    const auto chunks = ccs_chunks(data);
    std::vector<std::string> names;
    std::map<uint32_t, size_t> palettes;
    std::set<uint32_t> linked;
    for (const auto& chunk : chunks) {
        const size_t start = chunk.offset + 8;
        if (chunk.kind == 0x0002 && chunk.end >= start + 8) {
            const auto files = u32(data, start);
            const auto objects = u32(data, start + 4);
            size_t offset = start + 8 + static_cast<size_t>(files) * 32;
            for (uint32_t index = 0; index < objects && offset + 32 <= chunk.end; ++index, offset += 32) {
                const auto first = data.begin() + offset;
                names.push_back(latin1(Bytes(first, std::find(first, first + 32, 0))));
            }
        }
        else if (chunk.kind == 0x0400 && chunk.end >= start + 20) {
            if (u32(data, start + 16) <= (chunk.end - start - 20) / 4) {
                palettes[u32(data, start)] = chunk.offset;
            }
        }
        else if (variants && chunk.kind == 0x0300 && chunk.end >= start + 8) {
            linked.insert(u32(data, start + 4));
        }
    }
    for (const auto& chunk : chunks) {
        const size_t start = chunk.offset + 8;
        if (chunk.kind != 0x0300 || chunk.end < start + 28) {
            continue;
        }
        const auto psm = data[start + 13];
        const auto wlog = data[start + 16], hlog = data[start + 17];
        const auto texture = u32(data, start), clut = u32(data, start + 4);
        const auto palette = palettes.find(clut);
        if ((psm != gs::detail::PSMT8 && psm != gs::detail::PSMT4) || wlog > 10 || hlog > 10 || palette == palettes.end()) {
            continue;
        }
        CcsTexture t;
        t.w = 1 << wlog;
        t.h = 1 << hlog;
        t.bits = gs::detail::Palette_Depth(psm);
        const size_t bytes = (t.w * t.h * t.bits + 7) / 8;
        if (bytes > chunk.end - start - 28 || u32(data, start + 24) * 4ull != bytes) {
            continue;
        }
        // Preserve GS upload order when matching runtime keys.
        const auto* pixels = data.data() + start + 28;
        if (t.bits == 8) {
            t.indices.assign(pixels, pixels + bytes);
        }
        else {
            gs::detail::Unpack_Indices(pixels, t.w, t.h, t.w, t.bits, t.indices);
        }
        t.name = texture < names.size() ? names[texture] : "#" + std::to_string(texture);
        auto read_palette = [&](uint32_t id, size_t at) {
            t.palette_name = id < names.size() ? names[id] : "#" + std::to_string(id);
            const uint32_t count = std::min(u32(data, at + 24), 1u << t.bits);
            t.palette.assign(1u << t.bits, 0);
            for (uint32_t index = 0; index < count; ++index) {
                t.palette[index] = u32(data, at + 28 + index * 4u);
            }
        };
        read_palette(clut, palette->second);
        if (variants && clut < names.size()) {
            // The game's alternate CLUTs append c and a decimal number.
            const std::string prefix = names[clut] + 'c';
            for (const auto& [id, offset] : palettes) {
                if (id >= names.size() || linked.count(id)) {
                    continue;
                }
                const std::string& name = names[id];
                if (name.size() > prefix.size() && name.rfind(prefix, 0) == 0 && name.find_first_not_of("0123456789", prefix.size()) == std::string::npos
                    && u32(data, offset + 24) == (1u << t.bits)) {
                    out.push_back(t);
                    read_palette(id, offset);
                }
            }
        }
        out.push_back(std::move(t));
    }
    return out;
}

bool png_levels(const fs::path& path, int* w, int* h, std::vector<uint8_t>* levels)
{
    try {
        PngImage img = png_read(path);
        *w = img.w;
        *h = img.h;
        levels->clear();
        auto level = [](uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
            int ink = std::max({ r, g, b }) * a / 255;
            return static_cast<uint8_t>((ink * 15 + 127) / 255);
        };
        if (img.indexed) {
            for (uint8_t i : img.pixels) {
                auto c = i < img.palette.size() ? img.palette[i] : std::array<uint8_t, 4> { 0, 0, 0, 0 };
                levels->push_back(level(c[0], c[1], c[2], c[3]));
            }
        }
        else {
            size_t n = img.pixels.size() / (static_cast<size_t>(img.w) * img.h);
            for (size_t i = 0; i + n <= img.pixels.size(); i += n) {
                const uint8_t* p = &img.pixels[i];
                levels->push_back(n >= 3 ? level(p[0], p[1], p[2], n == 4 ? p[3] : 255) : level(p[0], p[0], p[0], n == 2 ? p[1] : 255));
            }
        }
        return true;
    }
    catch (const std::exception&) {
        return false;
    }
}

} // namespace assets
