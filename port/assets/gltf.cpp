// CCS folders to glTF for Blender and edited models and object animation tracks back (the decomp's
// tools/assets/gltf.py, asset-research branch): `--blender` writes <folder>/blender/<file>.gltf,
// .bin and .basis.json as the Python tool does, byte for byte; packing a folder with a blender/
// folder first imports it, rewriting the models/*.json and animations/*.json whose geometry or
// motion changed.
//
// Python mixes ints and floats, and which one a value is changes results: -y of an int 0 is 0, of
// a float 0.0 is -0.0, which packs and prints differently. Num carries that distinction through
// the arithmetic, as Python's numbers do.
#include "assets/ccs.h"
#include "assets/json.h"

#include "ps2/memory.h"
#include "ps2/ps2_log.h"

#include <cstddef>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <tuple>

namespace fs = std::filesystem;

namespace assets {

namespace {

using Bytes = std::vector<uint8_t>;

// ---- Python numbers ----

struct Num {
    double v = 0;
    bool i = true; // an int (exact; never -0)
    Num() = default;
    Num(double x) : v(x), i(false) {}
    static Num integer(double x)
    {
        Num n;
        n.v = x == 0 ? 0.0 : x;
        return n;
    }
};
Num operator+(Num a, Num b)
{
    return a.i && b.i ? Num::integer(a.v + b.v) : Num(a.v + b.v);
}
Num operator-(Num a, Num b)
{
    return a.i && b.i ? Num::integer(a.v - b.v) : Num(a.v - b.v);
}
Num operator*(Num a, Num b)
{
    return a.i && b.i ? Num::integer(a.v * b.v) : Num(a.v * b.v);
}
Num operator/(Num a, Num b)
{
    return Num(a.v / b.v);
}
Num operator-(Num a)
{
    return a.i ? Num::integer(-a.v) : Num(-a.v);
}
bool operator<(Num a, Num b)
{
    return a.v < b.v;
}
bool operator>(Num a, Num b)
{
    return a.v > b.v;
}
// Python's sum() (3.12+): ints added exactly until the first float, then Neumaier's compensated
// summation over the rest (ints included), the compensation added at the end.
struct PySum {
    double i_result = 0, f = 0, c = 0;
    bool floating = false;
    void add(Num x)
    {
        if (!floating) {
            if (x.i) {
                i_result += x.v;
                return;
            }
            f = i_result + x.v;
            floating = true;
            return;
        }
        double t = f + x.v;
        if (std::fabs(f) >= std::fabs(x.v)) {
            c += (f - t) + x.v;
        }
        else {
            c += (x.v - t) + f;
        }
        f = t;
    }
    Num result() const;
};

Num I(long long x)
{
    return Num::integer(static_cast<double>(x));
}
Num PySum::result() const
{
    if (!floating) {
        return Num::integer(i_result);
    }
    double r = f;
    if (c != 0 && std::isfinite(c)) {
        r += c;
    }
    return Num(r);
}

Num num(const Json& j)
{
    return j.is_int() ? I(j.as_int()) : Num(j.as_double());
}
Json js(Num n)
{
    return n.i ? Json(static_cast<long long>(n.v)) : Json(n.v);
}
Num nabs(Num a)
{
    return a.i ? Num::integer(std::fabs(a.v)) : Num(std::fabs(a.v));
}
Num nsqrt(Num a)
{
    return Num(std::sqrt(a.v));
}
long long pyround(double x)
{
    return static_cast<long long>(std::nearbyint(x));
}

const double PY_PI = 3.141592653589793238462643383279502884;
const double DEG_TO_RAD = PY_PI / 180.0, RAD_TO_DEG = 180.0 / PY_PI;
const Num UNIT = Num(0.01); // metres per game unit
constexpr int NORMAL = 64;  // stored normals have this length
constexpr int COLOUR_TOLERANCE = 2;
const double WEIGHT_TOLERANCE = 2.0 / 255, POSITION_TOLERANCE = 1e-3;
constexpr int FPS = 30;

using V3 = std::array<Num, 3>;
using M4 = std::array<std::array<Num, 4>, 4>;
using M3 = std::array<std::array<Num, 3>, 3>;

M4 identity_int()
{
    M4 m;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            m[r][c] = I(r == c);
        }
    }
    return m;
}
M4 identity_float()
{
    M4 m;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            m[r][c] = Num(r == c ? 1.0 : 0.0);
        }
    }
    return m;
}
M4 mirror_matrix()
{
    M4 m = identity_int();
    m[0][0] = I(-1);
    return m;
}
const int AXES[3][3] = { { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } }; // to_gltf as a matrix

V3 to_gltf(Num x, Num y, Num z)
{
    return { x, z, -y };
}
V3 from_gltf(Num x, Num y, Num z)
{
    return { x, -z, y };
}

// ---- Geometry (gltf.py's helpers) ----

std::vector<std::array<int, 3>> triangles(const std::vector<int>& flags)
{
    std::vector<std::array<int, 3>> out;
    int run = 0;
    for (size_t index = 0; index < flags.size(); index++) {
        run = flags[index] == 0 ? run + 1 : 0;
        if (flags[index] == 0 && index >= 2) {
            int a = static_cast<int>(index) - 2, b = a + 1, c = a + 2;
            out.push_back(run % 2 ? std::array<int, 3> { a, b, c } : std::array<int, 3> { b, a, c });
        }
    }
    return out;
}

std::vector<std::pair<int, int>> stripify(const std::vector<std::array<int, 3>>& tris)
{
    std::map<std::pair<int, int>, std::vector<size_t>> by_edge;
    for (size_t index = 0; index < tris.size(); index++) {
        const auto& t = tris[index];
        for (auto edge : { std::make_pair(t[0], t[1]), std::make_pair(t[1], t[2]), std::make_pair(t[2], t[0]) }) {
            by_edge[edge].push_back(index);
        }
    }
    std::vector<bool> used(tris.size(), false);
    std::vector<std::pair<int, int>> out;
    for (size_t start = 0; start < tris.size(); start++) {
        if (used[start]) {
            continue;
        }
        used[start] = true;
        std::vector<int> strip = { tris[start][0], tris[start][1], tris[start][2] };
        for (;;) {
            int p, q;
            if (strip.size() % 2) {
                p = strip[strip.size() - 1];
                q = strip[strip.size() - 2];
            }
            else {
                p = strip[strip.size() - 2];
                q = strip[strip.size() - 1];
            }
            std::optional<size_t> follow;
            int d = 0;
            auto e = by_edge.find({ p, q });
            if (e != by_edge.end()) {
                for (size_t index : e->second) {
                    if (used[index]) {
                        continue;
                    }
                    const auto& t = tris[index];
                    int at = t[0] == p ? 0 : t[1] == p ? 1 : 2;
                    if (t[(at + 1) % 3] == q) {
                        follow = index;
                        d = t[(at + 2) % 3];
                        break;
                    }
                }
            }
            if (!follow) {
                break;
            }
            used[*follow] = true;
            strip.push_back(d);
        }
        out.push_back({ strip[0], 1 });
        out.push_back({ strip[1], 1 });
        for (size_t k = 2; k < strip.size(); k++) {
            out.push_back({ strip[k], 0 });
        }
    }
    return out;
}

M4 mul(const M4& a, const M4& b)
{
    M4 out;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            PySum s;
            for (int k = 0; k < 4; k++) {
                s.add(a[i][k] * b[k][j]);
            }
            out[i][j] = s.result();
        }
    }
    return out;
}

V3 transform(const M4& m, const V3& v)
{
    V3 out;
    for (int i = 0; i < 3; i++) {
        out[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2] + m[i][3];
    }
    return out;
}

M4 local_matrix(const V3& position, const V3& rotation, const V3& scale)
{
    M4 matrix = identity_int();
    matrix[0][0] = scale[0];
    matrix[1][1] = scale[1];
    matrix[2][2] = scale[2];
    for (int axis : { 2, 1, 0 }) {
        double radians = rotation[axis].v * DEG_TO_RAD;
        Num c(std::cos(radians)), s(std::sin(radians));
        static const int IJ[3][2] = { { 1, 2 }, { 2, 0 }, { 0, 1 } };
        int i = IJ[axis][0], j = IJ[axis][1];
        M4 turn = identity_int();
        turn[i][i] = c;
        turn[i][j] = -s;
        turn[j][i] = s;
        turn[j][j] = c;
        matrix = mul(turn, matrix);
    }
    for (int axis = 0; axis < 3; axis++) {
        matrix[axis][3] = position[axis];
    }
    return matrix;
}

using Pose = std::array<std::optional<V3>, 3>;

uint32_t le32(const Bytes& d, size_t at)
{
    if (at + 4 > d.size()) {
        throw std::runtime_error("animation: read past the end");
    }
    return static_cast<uint32_t>(d[at] | d[at + 1] << 8 | d[at + 2] << 16 | static_cast<uint32_t>(d[at + 3]) << 24);
}
float lef(const Bytes& d, size_t at)
{
    uint32_t u = le32(d, at);
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

std::map<uint32_t, Pose> first_pose(const Bytes& payload)
{
    uint32_t size = le32(payload, 8);
    size_t position = 12, stop = 12 + static_cast<size_t>(size) * 4;
    std::map<uint32_t, Pose> pose;
    while (position < stop) {
        uint32_t head = le32(payload, position);
        uint16_t kind = static_cast<uint16_t>(head & 0xFFFF);
        uint32_t words = le32(payload, position + 4);
        if (kind == 0x0102) {
            uint32_t target = le32(payload, position + 8), modes = le32(payload, position + 12);
            size_t cursor = position + 16;
            Pose first;
            for (int index = 0; index < 3; index++) {
                uint32_t mode = (modes >> (index * 3)) & 7;
                if (mode == 1) {
                    first[index] = V3 { Num(lef(payload, cursor)), Num(lef(payload, cursor + 4)), Num(lef(payload, cursor + 8)) };
                    cursor += 12;
                }
                else if (mode == 2) {
                    uint32_t count = le32(payload, cursor);
                    if (count) {
                        first[index] = V3 { Num(lef(payload, cursor + 8)), Num(lef(payload, cursor + 12)), Num(lef(payload, cursor + 16)) };
                    }
                    cursor += 4 + static_cast<size_t>(count) * 16;
                }
            }
            pose[target] = first;
        }
        position += 8 + static_cast<size_t>(words) * 4;
    }
    return pose;
}

std::array<Num, 16> matrix_columns(const M4& m)
{
    std::array<Num, 16> out;
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            out[c * 4 + r] = m[r][c];
        }
    }
    return out;
}

// a m a^T for the 3x3 a (AXES, its transpose, or the mirror).
M3 conjugate(const int a[3][3], const M3& m)
{
    M3 out;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            PySum s;
            for (int k = 0; k < 3; k++) {
                for (int l = 0; l < 3; l++) {
                    s.add(I(a[i][k]) * m[k][l] * I(a[j][l]));
                }
            }
            out[i][j] = s.result();
        }
    }
    return out;
}
const int AXES_T[3][3] = { { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } };
const int MIRROR3[3][3] = { { -1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };

M3 top3(const M4& m)
{
    M3 out;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            out[r][c] = m[r][c];
        }
    }
    return out;
}

M4 convert_matrix(const M4& m)
{
    M3 rot = conjugate(AXES, top3(m));
    V3 t = to_gltf(m[0][3], m[1][3], m[2][3]);
    M4 out;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            out[i][j] = rot[i][j];
        }
        out[i][3] = t[i] * UNIT;
    }
    out[3] = { I(0), I(0), I(0), I(1) };
    return out;
}

Num determinant(const M4& a)
{
    return a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
        + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
}

std::array<Num, 4> quaternion(const M3& m)
{
    Num trace = m[0][0] + m[1][1] + m[2][2];
    std::array<Num, 4> q;
    if (trace > I(0)) {
        Num s = nsqrt(trace + I(1)) * I(2);
        q = { (m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, s / I(4) };
    }
    else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) {
        Num s = nsqrt(I(1) + m[0][0] - m[1][1] - m[2][2]) * I(2);
        q = { s / I(4), (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s, (m[2][1] - m[1][2]) / s };
    }
    else if (m[1][1] > m[2][2]) {
        Num s = nsqrt(I(1) + m[1][1] - m[0][0] - m[2][2]) * I(2);
        q = { (m[0][1] + m[1][0]) / s, s / I(4), (m[1][2] + m[2][1]) / s, (m[0][2] - m[2][0]) / s };
    }
    else {
        Num s = nsqrt(I(1) + m[2][2] - m[0][0] - m[1][1]) * I(2);
        q = { (m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, s / I(4), (m[1][0] - m[0][1]) / s };
    }
    PySum sum;
    for (Num c : q) {
        sum.add(c * c);
    }
    Num length = nsqrt(sum.result());
    for (Num& c : q) {
        c = c / length;
    }
    return q;
}

M3 quaternion_matrix(const std::array<Num, 4>& q)
{
    Num x = q[0], y = q[1], z = q[2], w = q[3], one = I(1), two = I(2);
    return { { { one - two * (y * y + z * z), two * (x * y - z * w), two * (x * z + y * w) },
        { two * (x * y + z * w), one - two * (x * x + z * z), two * (y * z - x * w) },
        { two * (x * z - y * w), two * (y * z + x * w), one - two * (x * x + y * y) } } };
}

struct Trs {
    V3 translation;
    std::array<Num, 4> rotation;
    V3 scale;
};

V3 cross(const V3& a, const V3& b)
{
    return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
}

Trs decompose(const M4& m)
{
    V3 columns[3];
    for (int c = 0; c < 3; c++) {
        for (int r = 0; r < 3; r++) {
            columns[c][r] = m[r][c];
        }
    }
    V3 scale;
    for (int c = 0; c < 3; c++) {
        PySum s;
        for (Num v : columns[c]) {
            s.add(v * v);
        }
        scale[c] = nsqrt(s.result());
    }
    if (determinant(m) < I(0)) {
        scale[0] = -scale[0];
    }
    std::optional<V3> axes[3];
    for (int c = 0; c < 3; c++) {
        if (std::fabs(scale[c].v) > 1e-12) {
            V3 a;
            for (int r = 0; r < 3; r++) {
                a[r] = columns[c][r] / scale[c];
            }
            axes[c] = a;
        }
    }
    int none = !axes[0] + !axes[1] + !axes[2];
    if (none == 3) {
        axes[0] = V3 { I(1), I(0), I(0) };
        axes[1] = V3 { I(0), I(1), I(0) };
        axes[2] = V3 { I(0), I(0), I(1) };
    }
    else if (none == 2) {
        int k = axes[0] ? 0 : axes[1] ? 1 : 2;
        V3 a = *axes[k];
        V3 helper = std::fabs(a[0].v) < 0.9 ? V3 { I(1), I(0), I(0) } : V3 { I(0), I(1), I(0) };
        PySum dot_sum;
        for (int r = 0; r < 3; r++) {
            dot_sum.add(helper[r] * a[r]);
        }
        Num dot = dot_sum.result();
        V3 b;
        for (int r = 0; r < 3; r++) {
            b[r] = helper[r] - dot * a[r];
        }
        PySum s;
        for (Num x : b) {
            s.add(x * x);
        }
        Num length = nsqrt(s.result());
        for (Num& x : b) {
            x = x / length;
        }
        axes[(k + 1) % 3] = b;
        axes[(k + 2) % 3] = cross(a, b);
    }
    else if (none == 1) {
        int c = !axes[0] ? 0 : !axes[1] ? 1 : 2;
        axes[c] = cross(*axes[(c + 1) % 3], *axes[(c + 2) % 3]);
    }
    M3 rotation;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            rotation[r][c] = (*axes[c])[r];
        }
    }
    return { { m[0][3], m[1][3], m[2][3] }, quaternion(rotation), scale };
}

M4 invert(const M4& m)
{
    Num det = determinant(m);
    M4 out;
    if (std::fabs(det.v) < 1e-12) {
        Trs d = decompose(m);
        M3 r = quaternion_matrix(d.rotation);
        for (int i = 0; i < 3; i++) {
            Num f = std::fabs(d.scale[i].v) > 1e-12 ? I(1) / d.scale[i] : I(0);
            for (int k = 0; k < 3; k++) {
                out[i][k] = f * r[k][i];
            }
        }
        for (int i = 0; i < 3; i++) {
            PySum s;
            for (int k = 0; k < 3; k++) {
                s.add(out[i][k] * d.translation[k]);
            }
            out[i][3] = -s.result();
        }
    }
    else {
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                out[i][j] = (m[(j + 1) % 3][(i + 1) % 3] * m[(j + 2) % 3][(i + 2) % 3] - m[(j + 1) % 3][(i + 2) % 3] * m[(j + 2) % 3][(i + 1) % 3]) / det;
            }
        }
        for (int i = 0; i < 3; i++) {
            PySum s;
            for (int k = 0; k < 3; k++) {
                s.add(out[i][k] * m[k][3]);
            }
            out[i][3] = -s.result();
        }
    }
    out[3] = { I(0), I(0), I(0), I(1) };
    return out;
}

V3 normalized(const V3& v)
{
    PySum s;
    for (Num c : v) {
        s.add(c * c);
    }
    Num length = nsqrt(s.result());
    if (length.v == 0) {
        length = I(1);
    }
    return { v[0] / length, v[1] / length, v[2] / length };
}

V3 rotate(const M4& matrix, const V3& vector)
{
    V3 v;
    for (int i = 0; i < 3; i++) {
        PySum s;
        for (int k = 0; k < 3; k++) {
            s.add(matrix[i][k] * vector[k]);
        }
        v[i] = s.result();
    }
    return normalized(v);
}

V3 gltf_normal(const V3& normal)
{
    return normalized(to_gltf(normal[0], normal[1], normal[2]));
}

M3 euler_matrix(const V3& rotation)
{
    return top3(local_matrix({ I(0), I(0), I(0) }, rotation, { I(1), I(1), I(1) }));
}

V3 v3(const Json& j, size_t from = 0)
{
    return { num(j[from]), num(j[from + 1]), num(j[from + 2]) };
}

std::string strip_suffix(const std::string& name)
{
    // re.sub(r'\.\d{3}$', ''): Blender's duplicate-name suffix.
    size_t n = name.size();
    if (n >= 4 && name[n - 4] == '.' && std::isdigit(static_cast<unsigned char>(name[n - 3])) && std::isdigit(static_cast<unsigned char>(name[n - 2]))
        && std::isdigit(static_cast<unsigned char>(name[n - 1]))) {
        return name.substr(0, n - 4);
    }
    return name;
}

std::string read_text(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    if (!f) {
        throw std::runtime_error(p.string() + ": doesn't read");
    }
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

void write_text(const fs::path& p, const std::string& s)
{
    std::ofstream(p, std::ios::binary).write(s.data(), static_cast<std::streamsize>(s.size()));
}

std::string stem_of(const std::string& path)
{
    return fs::u8path(path).stem().u8string();
}

// ---- Python's json.dumps (ensure_ascii), for the .gltf and .basis.json ----

void py_string(std::string& o, const std::string& s)
{
    o += '"';
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = c;
        size_t n = 1;
        if (c >= 0xF0) {
            cp = (c & 7u) << 18 | (s[i + 1] & 0x3Fu) << 12 | (s[i + 2] & 0x3Fu) << 6 | (s[i + 3] & 0x3Fu);
            n = 4;
        }
        else if (c >= 0xE0) {
            cp = (c & 15u) << 12 | (s[i + 1] & 0x3Fu) << 6 | (s[i + 2] & 0x3Fu);
            n = 3;
        }
        else if (c >= 0xC0) {
            cp = (c & 31u) << 6 | (s[i + 1] & 0x3Fu);
            n = 2;
        }
        i += n;
        char buf[16];
        switch (cp) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        case '\b': o += "\\b"; break;
        case '\f': o += "\\f"; break;
        default:
            if (cp >= 0x10000) {
                uint32_t v = cp - 0x10000;
                std::snprintf(buf, sizeof(buf), "\\u%04x\\u%04x", 0xD800 + (v >> 10), 0xDC00 + (v & 0x3FF));
                o += buf;
            }
            else if (cp < 0x20 || cp >= 0x7F) {
                std::snprintf(buf, sizeof(buf), "\\u%04x", cp);
                o += buf;
            }
            else {
                o += static_cast<char>(cp);
            }
        }
    }
    o += '"';
}

void py_dump(std::string& o, const Json& j, int indent, int level)
{
    auto newline = [&](int l) {
        o += '\n';
        o.append(static_cast<size_t>(indent * l), ' ');
    };
    switch (j.kind()) {
    case Json::NUL: o += "null"; break;
    case Json::BOOL: o += j.as_bool() ? "true" : "false"; break;
    case Json::INT: o += std::to_string(j.as_int()); break;
    case Json::FLOAT: o += float_repr(j.as_double()); break;
    case Json::STRING: py_string(o, j.str()); break;
    case Json::ARRAY:
        if (j.items().empty()) {
            o += "[]";
            break;
        }
        o += '[';
        for (size_t i = 0; i < j.items().size(); i++) {
            if (i) {
                o += indent >= 0 ? "," : ", ";
            }
            if (indent >= 0) {
                newline(level + 1);
            }
            py_dump(o, j.items()[i], indent, level + 1);
        }
        if (indent >= 0) {
            newline(level);
        }
        o += ']';
        break;
    case Json::OBJECT:
        if (j.members().empty()) {
            o += "{}";
            break;
        }
        o += '{';
        for (size_t i = 0; i < j.members().size(); i++) {
            if (i) {
                o += indent >= 0 ? "," : ", ";
            }
            if (indent >= 0) {
                newline(level + 1);
            }
            py_string(o, j.members()[i].first);
            o += ": ";
            py_dump(o, j.members()[i].second, indent, level + 1);
        }
        if (indent >= 0) {
            newline(level);
        }
        o += '}';
        break;
    }
}

std::string py_dumps(const Json& j, int indent = -1)
{
    std::string o;
    py_dump(o, j, indent, 0);
    return o;
}

Json& setdefault_array(Json& obj, const std::string& key)
{
    if (Json* f = obj.find(key)) {
        return *f;
    }
    obj.set(key, Json::array());
    return *obj.find(key);
}

void pack_f32(Bytes& b, Num v)
{
    float f = static_cast<float>(v.v);
    uint8_t raw[4];
    std::memcpy(raw, &f, 4);
    b.insert(b.end(), raw, raw + 4);
}
void pack_u32(Bytes& b, uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        b.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
}
void pack_u16(Bytes& b, uint32_t v)
{
    b.push_back(static_cast<uint8_t>(v));
    b.push_back(static_cast<uint8_t>(v >> 8));
}

// ---- The folder ----

struct Folder {
    fs::path directory;
    std::vector<std::string> names;
    std::map<long long, Json> materials;      // material: texture (may be null)
    std::map<long long, Num> material_alpha;
    std::map<long long, std::string> textures; // texture: its first image
    std::map<long long, long long> texture_aref;
    std::map<long long, long long> owners, shadow_owners, parents;
    std::vector<std::vector<long long>> clumps;
    std::vector<std::pair<std::string, Json>> models; // (path, model), in chunk order
    std::vector<fs::path> animations;
    std::optional<std::map<std::string, Pose>> pose_cache;
    std::map<long long, M4> world_cache;
    std::optional<std::map<long long, std::string>> node_names_cache;

    explicit Folder(const fs::path& dir) : directory(dir)
    {
        Json manifest = parse(read_text(dir / "ccs.json"));
        for (const Json& entry : manifest.at("chunks").items()) {
            const Json* t = entry.find("type");
            std::string kind = t && t->is_string() ? t->str() : "";
            if (kind == "Index") {
                names.clear();
                for (const Json& o : entry.at("objects").items()) {
                    names.push_back(o.is_string() ? o.str() : o.at("name").str());
                }
            }
            else if (kind == "Material") {
                long long m = entry.at("material").as_int();
                materials[m] = entry.at("texture");
                material_alpha[m] = entry.has("alpha") ? num(entry.at("alpha")) : Num(1.0);
            }
            else if (kind == "Texture") {
                long long tex = entry.at("texture").as_int();
                textures[tex] = entry.at("images")[0].at("image").str();
                texture_aref[tex] = entry.has("aref") ? entry.at("aref").as_int() : 0;
            }
            else if (kind == "Obj") {
                owners[entry.at("model").as_int()] = entry.at("object").as_int();
                parents[entry.at("object").as_int()] = entry.at("parent").as_int();
                if (const Json* s = entry.find("shadow"); s && s->as_int()) {
                    shadow_owners[s->as_int()] = entry.at("object").as_int();
                }
            }
            else if (kind == "Clump") {
                std::vector<long long> nodes;
                for (const Json& n : entry.at("nodes").items()) {
                    nodes.push_back(n.as_int());
                }
                clumps.push_back(nodes);
            }
        }
        for (const Json& entry : manifest.at("chunks").items()) {
            const Json* t = entry.find("type");
            std::string kind = t && t->is_string() ? t->str() : "";
            const Json* data = entry.find("data");
            if (kind == "Model" && data && data->is_string() && data->str().size() >= 5 && data->str().compare(data->str().size() - 5, 5, ".json") == 0) {
                bool seen = false;
                for (auto& [p, m] : models) {
                    if (p == data->str()) {
                        m = parse(read_text(dir / safe_relative(data->str())));
                        seen = true;
                    }
                }
                if (!seen) {
                    models.push_back({ data->str(), parse(read_text(dir / safe_relative(data->str()))) });
                }
            }
            else if (kind == "Anime" && data) {
                animations.push_back(dir / safe_relative(data->str()));
            }
        }
    }

    const Json* model(const std::string& path) const
    {
        for (const auto& [p, m] : models) {
            if (p == path) {
                return &m;
            }
        }
        return nullptr;
    }

    std::string name(long long id) const
    {
        return id >= 0 && static_cast<size_t>(id) < names.size() ? names[static_cast<size_t>(id)] : "";
    }

    const std::map<std::string, Pose>& pose()
    {
        if (!pose_cache) {
            pose_cache.emplace();
            for (const fs::path& path : animations) {
                Bytes payload;
                if (path.extension() == ".json") {
                    payload = animation_bytes(parse(read_text(path)));
                }
                else {
                    std::string s = read_text(path);
                    payload.assign(s.begin(), s.end());
                }
                for (const auto& [target, values] : first_pose(payload)) {
                    pose_cache->emplace(name(target), values);
                }
            }
        }
        return *pose_cache;
    }

    void use_basis(const fs::path& path)
    {
        Json worlds = parse(read_text(path)).at("worlds");
        world_cache.clear();
        for (const auto& [obj, m] : worlds.members()) {
            M4 w;
            for (int r = 0; r < 4; r++) {
                for (int c = 0; c < 4; c++) {
                    w[r][c] = num(m[static_cast<size_t>(r * 4 + c)]);
                }
            }
            world_cache[std::stoll(obj)] = w;
        }
    }

    Json basis()
    {
        Json worlds = Json::object();
        for (long long obj : objects()) {
            Json m = Json::array();
            const M4& w = world(obj);
            for (int r = 0; r < 4; r++) {
                for (int c = 0; c < 4; c++) {
                    m.push(js(w[r][c]));
                }
            }
            worlds.set(std::to_string(obj), m);
        }
        Json out = Json::object();
        out.set("worlds", worlds);
        return out;
    }

    long long parent_raw(long long obj) const
    {
        auto p = parents.find(obj);
        return p == parents.end() ? 0 : p->second;
    }

    const M4& world(long long obj)
    {
        auto it = world_cache.find(obj);
        if (it != world_cache.end()) {
            return it->second;
        }
        const auto& poses = pose();
        auto p = poses.find(name(obj));
        V3 defaults[3] = { { I(0), I(0), I(0) }, { I(0), I(0), I(0) }, { I(1), I(1), I(1) } };
        V3 v[3];
        for (int k = 0; k < 3; k++) {
            v[k] = p != poses.end() && p->second[k] ? *p->second[k] : defaults[k];
        }
        M4 matrix = local_matrix(v[0], v[1], v[2]);
        if (long long parent = parent_raw(obj)) {
            matrix = mul(world(parent), matrix);
        }
        return world_cache[obj] = matrix;
    }

    std::vector<long long> clump(const Json& model) const
    {
        auto o = owners.find(model.at("model").as_int());
        if (o != owners.end()) {
            for (const auto& nodes : clumps) {
                if (std::find(nodes.begin(), nodes.end(), o->second) != nodes.end()) {
                    return nodes;
                }
            }
        }
        return clumps.empty() ? std::vector<long long>() : clumps[0];
    }

    std::vector<std::string> joint_names(const std::vector<long long>& nodes)
    {
        const auto& n = node_names();
        std::vector<std::string> out;
        for (long long node : nodes) {
            out.push_back(n.at(node));
        }
        return out;
    }

    std::vector<long long> objects() const
    {
        std::set<long long> found;
        for (const auto& [obj, parent] : parents) {
            found.insert(obj);
            if (parent) {
                found.insert(parent);
            }
        }
        for (const auto& nodes : clumps) {
            found.insert(nodes.begin(), nodes.end());
        }
        return std::vector<long long>(found.begin(), found.end());
    }

    std::optional<long long> parent(long long obj) const
    {
        long long p = parent_raw(obj);
        return p ? std::optional<long long>(p) : std::nullopt;
    }

    bool mirrored(long long obj)
    {
        bool in_clump = false;
        for (const auto& nodes : clumps) {
            in_clump |= std::find(nodes.begin(), nodes.end(), obj) != nodes.end();
        }
        return in_clump && determinant(world(obj)) < I(0);
    }

    M4 bone(long long obj)
    {
        return mirrored(obj) ? mul(world(obj), mirror_matrix()) : world(obj);
    }

    const std::map<long long, std::string>& node_names()
    {
        if (!node_names_cache) {
            node_names_cache.emplace();
            std::set<std::string> taken;
            for (long long obj : objects()) {
                std::string label = name(obj);
                if (label.empty()) {
                    label = "#" + std::to_string(obj);
                }
                std::string n = taken.count(label) ? label + "#" + std::to_string(obj) : label;
                (*node_names_cache)[obj] = n;
                taken.insert(n);
            }
        }
        return *node_names_cache;
    }

    struct Key {
        long long frame;
        std::vector<Num> value;
    };
    struct Channels {
        std::vector<Key> translation, rotation, scale;
        const std::vector<Key>& operator[](const std::string& path) const
        {
            return path == "translation" ? translation : path == "rotation" ? rotation : scale;
        }
    };

    std::vector<std::pair<long long, Channels>> tracks(const Json& anim)
    {
        std::map<std::string, std::vector<long long>> by_name;
        for (long long obj : objects()) {
            by_name[name(obj)].push_back(obj);
        }
        std::vector<std::pair<long long, Channels>> out;
        for (const Json& entry : anim.at("chunks").items()) {
            const Json* t = entry.find("type");
            if (!t || !t->is_string() || t->str() != "Controller") {
                continue;
            }
            auto objs = by_name.find(name(entry.at("object").as_int()));
            if (objs == by_name.end()) {
                continue;
            }
            for (long long obj : objs->second) {
                out.push_back({ obj, channels(obj, entry.at("tracks")) });
            }
        }
        return out;
    }

    Channels channels(long long obj, const Json& tracks)
    {
        std::optional<long long> par = parent(obj);
        bool flip_parent = par && mirrored(*par);
        bool flip_scale = flip_parent != mirrored(obj);
        auto keys = [&](const char* name, std::vector<Num> def) {
            std::vector<Key> out;
            const Json* track = tracks.find(name);
            if (track && track->is_array()) {
                std::vector<Num> v;
                for (const Json& c : track->items()) {
                    v.push_back(num(c));
                }
                out.push_back({ 0, v });
                return out;
            }
            if (!track || track->is_null()) {
                out.push_back({ 0, def });
                return out;
            }
            for (const Json& key : track->at("keys").items()) {
                long long frame = key[0].as_int();
                if (!out.empty() && frame < out.back().frame) {
                    break;
                }
                if (!out.empty() && frame == out.back().frame) {
                    out.pop_back();
                }
                std::vector<Num> v;
                for (size_t i = 1; i < key.size(); i++) {
                    v.push_back(num(key[i]));
                }
                out.push_back({ frame, v });
            }
            return out;
        };
        Channels c;
        for (const Key& k : keys("position", { I(0), I(0), I(0) })) {
            V3 g = to_gltf(flip_parent ? -k.value[0] : k.value[0], k.value[1], k.value[2]);
            c.translation.push_back({ k.frame, { g[0] * UNIT, g[1] * UNIT, g[2] * UNIT } });
        }
        std::optional<std::array<Num, 4>> previous;
        for (const Key& k : keys("rotation", { I(0), I(0), I(0) })) {
            M3 matrix = euler_matrix({ k.value[0], k.value[1], k.value[2] });
            if (flip_parent) {
                matrix = conjugate(MIRROR3, matrix);
            }
            std::array<Num, 4> q = quaternion(conjugate(AXES, matrix));
            if (previous) {
                PySum dot;
                for (int i = 0; i < 4; i++) {
                    dot.add(q[i] * (*previous)[i]);
                }
                if (dot.result() < I(0)) {
                    for (Num& x : q) {
                        x = -x;
                    }
                }
            }
            c.rotation.push_back({ k.frame, { q[0], q[1], q[2], q[3] } });
            previous = q;
        }
        for (const Key& k : keys("scale", { I(1), I(1), I(1) })) {
            c.scale.push_back({ k.frame, { flip_scale ? -k.value[0] : k.value[0], k.value[2], k.value[1] } });
        }
        return c;
    }

    std::optional<std::string> base_of(const std::string& target) const
    {
        auto shape = [](const Json& m) {
            std::vector<std::pair<long long, std::vector<long long>>> out;
            for (const Json& p : m.at("parts").items()) {
                std::vector<long long> flags;
                for (const Json& row : p.at("vertices").items()) {
                    flags.push_back(row[6].as_int());
                }
                out.push_back({ p.at("material").as_int(), flags });
            }
            return out;
        };
        auto want = shape(*model(target));
        std::optional<std::string> best;
        size_t best_common = 0;
        std::string b = stem_of(target);
        for (const auto& [path, m] : models) {
            if ((m.at("kind").as_int() & 0xFFFE) || m.at("parts").items().empty() || shape(m) != want) {
                continue;
            }
            std::string a = stem_of(path);
            size_t common = 0;
            while (common < a.size() && common < b.size() && a[common] == b[common]) {
                common++;
            }
            if (!best || common > best_common) {
                best = path;
                best_common = common;
            }
        }
        return best;
    }
};

struct SkinVertex {
    V3 position, normal;
    std::vector<std::pair<long long, Num>> weights; // {node index: weight}, in insertion order
    std::array<Num, 2> uv;
    long long flag;
};

void add_weight(std::vector<std::pair<long long, Num>>& w, long long k, Num v)
{
    for (auto& [key, value] : w) {
        if (key == k) {
            value = value + v;
            return;
        }
    }
    w.push_back({ k, I(0) + v });
}

// skinned_vertices: per part, (part index or none, vertices in world space, game units).
std::vector<std::pair<std::optional<size_t>, std::vector<SkinVertex>>> skinned_vertices(Folder& folder, const Json& model)
{
    std::vector<long long> nodes = folder.clump(model);
    Num unit = num(model.at("scale")) / I(4096);
    std::vector<std::pair<std::optional<size_t>, std::vector<SkinVertex>>> out;
    const auto& parts = model.at("parts").items();
    for (size_t index = 0; index < parts.size(); index++) {
        const Json& part = parts[index];
        if (part.has("weights")) {
            std::vector<SkinVertex> vertices;
            std::vector<const Json*> group;
            size_t uv_at = 0;
            const Json& uvs = part.at("uvs");
            for (const Json& row : part.at("weights").items()) {
                group.push_back(&row);
                if (row[3].as_int() & 0x200) {
                    std::vector<std::pair<long long, Num>> weights;
                    auto weight_of = [](long long word) { return word & 0x100 ? Num(1.0) : I(word & 0xFF) / I(255); };
                    for (const Json* g : group) {
                        long long word = (*g)[3].as_int();
                        add_weight(weights, word >> 10, weight_of(word));
                    }
                    PySum total_sum;
                    for (const auto& [k, v] : weights) {
                        total_sum.add(v);
                    }
                    Num total = total_sum.result();
                    if (total.v == 0) {
                        total = I(1);
                    }
                    V3 position = { I(0), I(0), I(0) }, normal = { I(0), I(0), I(0) };
                    for (const Json* g : group) {
                        long long word = (*g)[3].as_int();
                        Num w = weight_of(word) / total;
                        const M4& matrix = folder.world(nodes.at(static_cast<size_t>(word >> 10)));
                        V3 p = transform(matrix, { num((*g)[0]) * unit, num((*g)[1]) * unit, num((*g)[2]) * unit });
                        V3 n = rotate(matrix, { num((*g)[4]), num((*g)[5]), num((*g)[6]) });
                        for (int i = 0; i < 3; i++) {
                            position[i] = position[i] + w * p[i];
                            normal[i] = normal[i] + w * n[i];
                        }
                    }
                    SkinVertex v;
                    v.position = position;
                    v.normal = normal;
                    for (const auto& [k, w] : weights) {
                        v.weights.push_back({ k, w / total });
                    }
                    const Json& uv = uvs[uv_at++];
                    v.uv = { num(uv[0]), num(uv[1]) };
                    v.flag = (*group.back())[7].as_int();
                    vertices.push_back(v);
                    group.clear();
                }
            }
            out.push_back({ std::nullopt, vertices });
        }
        else {
            long long parent = part.at("parent").as_int();
            const M4& matrix = folder.world(nodes.at(static_cast<size_t>(parent)));
            std::vector<SkinVertex> vertices;
            for (const Json& row : part.at("vertices").items()) {
                SkinVertex v;
                v.position = transform(matrix, { num(row[0]) * unit, num(row[1]) * unit, num(row[2]) * unit });
                v.normal = rotate(matrix, v3(row, 3));
                v.weights = { { parent, Num(1.0) } };
                v.uv = { num(row[7]), num(row[8]) };
                v.flag = row[6].as_int();
                vertices.push_back(v);
            }
            out.push_back({ index, vertices });
        }
    }
    return out;
}

// ---- Writing ----

struct Writer {
    Folder& folder;
    Json gltf = Json::object();
    Bytes blob;
    std::map<std::pair<std::optional<long long>, std::optional<size_t>>, size_t> material_index;
    std::map<std::string, size_t> image_index;
    std::map<std::vector<long long>, size_t> skins;
    std::map<long long, size_t> object_nodes;
    std::map<std::string, std::set<int>> alpha_cache;

    explicit Writer(Folder& f) : folder(f)
    {
        Json asset = Json::object();
        asset.set("version", "2.0");
        asset.set("generator", "IMOQ tools/assets/gltf.py");
        gltf.set("asset", asset);
        gltf.set("scene", 0);
        Json scene = Json::object();
        scene.set("nodes", Json::array());
        Json scenes = Json::array();
        scenes.push(scene);
        gltf.set("scenes", scenes);
        for (const char* k : { "nodes", "meshes", "materials", "textures", "images" }) {
            gltf.set(k, Json::array());
        }
        Json samplers = Json::array();
        samplers.push(Json::object());
        gltf.set("samplers", samplers);
        for (const char* k : { "accessors", "bufferViews", "buffers", "skins" }) {
            gltf.set(k, Json::array());
        }
    }

    Json& arr(const char* key) { return *gltf.find(key); }

    void objects()
    {
        const auto& names = folder.node_names();
        for (long long obj : folder.objects()) {
            object_nodes[obj] = arr("nodes").size();
            Json node = Json::object();
            node.set("name", names.at(obj));
            arr("nodes").push(node);
        }
        for (long long obj : folder.objects()) {
            std::optional<long long> parent = folder.parent(obj);
            M4 matrix = folder.bone(obj);
            if (parent) {
                matrix = mul(invert(folder.bone(*parent)), matrix);
                setdefault_array(arr("nodes")[object_nodes.at(*parent)], "children").push(static_cast<long long>(object_nodes.at(obj)));
            }
            else {
                (*arr("scenes")[0].find("nodes")).push(static_cast<long long>(object_nodes.at(obj)));
            }
            Trs d = decompose(convert_matrix(matrix));
            Json& node = arr("nodes")[object_nodes.at(obj)];
            Json t = Json::array(), r = Json::array(), s = Json::array();
            for (Num v : d.translation) {
                t.push(js(v));
            }
            for (Num v : d.rotation) {
                r.push(js(v));
            }
            for (Num v : d.scale) {
                s.push(js(v));
            }
            node.set("translation", t);
            node.set("rotation", r);
            node.set("scale", s);
        }
    }

    size_t accessor(const Bytes& data, size_t count, const char* kind, int component, const Json* min = nullptr, const Json* max = nullptr)
    {
        while (blob.size() % 4) {
            blob.push_back(0);
        }
        Json view = Json::object();
        view.set("buffer", 0);
        view.set("byteOffset", static_cast<long long>(blob.size()));
        view.set("byteLength", static_cast<long long>(data.size()));
        arr("bufferViews").push(view);
        blob.insert(blob.end(), data.begin(), data.end());
        Json entry = Json::object();
        entry.set("bufferView", static_cast<long long>(arr("bufferViews").size() - 1));
        entry.set("componentType", component);
        entry.set("count", static_cast<long long>(count));
        entry.set("type", kind);
        if (min) {
            entry.set("min", *min);
            entry.set("max", *max);
        }
        arr("accessors").push(entry);
        return arr("accessors").size() - 1;
    }

    size_t floats(const std::vector<std::vector<Num>>& values, const char* kind)
    {
        Bytes data;
        for (const auto& v : values) {
            for (Num c : v) {
                pack_f32(data, c);
            }
        }
        if (std::strcmp(kind, "VEC3") == 0 && !values.empty()) {
            Json mn = Json::array(), mx = Json::array();
            for (int i = 0; i < 3; i++) {
                Num lo = values[0][i], hi = values[0][i];
                for (const auto& v : values) {
                    if (v[i] < lo) {
                        lo = v[i];
                    }
                    if (v[i] > hi) {
                        hi = v[i];
                    }
                }
                mn.push(js(lo));
                mx.push(js(hi));
            }
            return accessor(data, values.size(), kind, 5126, &mn, &mx);
        }
        return accessor(data, values.size(), kind, 5126);
    }

    size_t indices(const std::vector<std::array<int, 3>>& tris)
    {
        Bytes data;
        for (const auto& t : tris) {
            for (int v : t) {
                pack_u32(data, static_cast<uint32_t>(v));
            }
        }
        return accessor(data, tris.size() * 3, "SCALAR", 5125);
    }

    const std::set<int>& texture_alphas(const std::string& image)
    {
        auto it = alpha_cache.find(image);
        if (it == alpha_cache.end()) {
            it = alpha_cache.emplace(image, png_alpha_values(folder.directory / safe_relative(image))).first;
        }
        return it->second;
    }

    size_t material(std::optional<long long> identifier, std::optional<size_t> part = std::nullopt)
    {
        auto key = std::make_pair(identifier, part);
        auto found = material_index.find(key);
        if (found != material_index.end()) {
            return found->second;
        }
        std::string label = "shadow";
        if (identifier) {
            label = "m" + std::to_string(*identifier) + (part ? "p" + std::to_string(*part) : "") + "_" + folder.name(*identifier);
        }
        Json entry = Json::object();
        entry.set("name", label);
        Json pbr = Json::object();
        pbr.set("metallicFactor", 0);
        pbr.set("roughnessFactor", 1);
        entry.set("pbrMetallicRoughness", pbr);
        entry.set("doubleSided", true);
        std::optional<long long> texture;
        if (identifier) {
            auto m = folder.materials.find(*identifier);
            if (m != folder.materials.end() && !m->second.is_null()) {
                texture = m->second.as_int();
            }
        }
        std::optional<std::string> image;
        if (texture) {
            auto t = folder.textures.find(*texture);
            if (t != folder.textures.end()) {
                image = t->second;
            }
        }
        std::set<int> alphas = image ? texture_alphas(*image) : std::set<int> { 255 };
        long long aref = 0;
        if (texture) {
            auto a = folder.texture_aref.find(*texture);
            if (a != folder.texture_aref.end()) {
                aref = a->second;
            }
        }
        Num alpha = Num(1.0);
        if (identifier) {
            auto a = folder.material_alpha.find(*identifier);
            if (a != folder.material_alpha.end()) {
                alpha = a->second;
            }
        }
        if (!identifier || alpha < Num(1.0)) {
            entry.set("alphaMode", "BLEND");
        }
        else if (alphas != std::set<int> { 255 }) {
            if (aref) {
                entry.set("alphaMode", "MASK");
                entry.set("alphaCutoff", static_cast<double>(aref) / 128);
            }
            else {
                entry.set("alphaMode", "BLEND");
            }
        }
        if (image) {
            if (!image_index.count(*image)) {
                std::string data = read_text(folder.directory / safe_relative(*image));
                while (blob.size() % 4) {
                    blob.push_back(0);
                }
                Json view = Json::object();
                view.set("buffer", 0);
                view.set("byteOffset", static_cast<long long>(blob.size()));
                view.set("byteLength", static_cast<long long>(data.size()));
                arr("bufferViews").push(view);
                blob.insert(blob.end(), data.begin(), data.end());
                image_index[*image] = arr("images").size();
                Json img = Json::object();
                img.set("name", stem_of(*image));
                img.set("mimeType", "image/png");
                img.set("bufferView", static_cast<long long>(arr("bufferViews").size() - 1));
                arr("images").push(img);
                Json tex = Json::object();
                tex.set("source", static_cast<long long>(image_index[*image]));
                tex.set("sampler", 0);
                arr("textures").push(tex);
            }
            Json bct = Json::object();
            bct.set("index", static_cast<long long>(image_index[*image]));
            entry.find("pbrMetallicRoughness")->set("baseColorTexture", bct);
        }
        material_index[key] = arr("materials").size();
        arr("materials").push(entry);
        return material_index[key];
    }

    // place: the mesh node's owner (or none); under a flipped bone it flips back.
    std::optional<long long> place(Json& node, std::optional<long long> owner)
    {
        std::optional<long long> o = owner && object_nodes.count(*owner) ? owner : std::nullopt;
        if (o && folder.mirrored(*o)) {
            Json s = Json::array();
            s.push(-1);
            s.push(1);
            s.push(1);
            node.set("scale", s);
        }
        return o;
    }

    size_t skin(const std::vector<long long>& nodes)
    {
        auto it = skins.find(nodes);
        if (it != skins.end()) {
            return it->second;
        }
        Bytes inverse;
        for (long long node : nodes) {
            for (Num v : matrix_columns(invert(convert_matrix(folder.bone(node))))) {
                pack_f32(inverse, v);
            }
        }
        Json joints = Json::array();
        for (long long node : nodes) {
            joints.push(static_cast<long long>(object_nodes.at(node)));
        }
        size_t ibm = accessor(inverse, nodes.size(), "MAT4", 5126);
        Json s = Json::object();
        s.set("joints", joints);
        s.set("inverseBindMatrices", static_cast<long long>(ibm));
        arr("skins").push(s);
        return skins[nodes] = arr("skins").size() - 1;
    }

    void add(Json mesh, Json node, std::optional<long long> owner)
    {
        arr("meshes").push(std::move(mesh));
        node.set("mesh", static_cast<long long>(arr("meshes").size() - 1));
        arr("nodes").push(std::move(node));
        long long index = static_cast<long long>(arr("nodes").size() - 1);
        if (!owner) {
            (*arr("scenes")[0].find("nodes")).push(index);
        }
        else {
            setdefault_array(arr("nodes")[object_nodes.at(*owner)], "children").push(index);
        }
    }

    void animations()
    {
        for (const fs::path& path : folder.animations) {
            if (path.extension() != ".json") {
                continue;
            }
            Json anim = parse(read_text(path));
            auto controllers = folder.tracks(anim);
            Json channels = Json::array(), samplers = Json::array();
            std::set<std::pair<long long, std::string>> seen;
            for (const auto& [obj, tracks] : controllers) {
                for (const char* target : { "translation", "rotation", "scale" }) {
                    if (!seen.insert({ obj, target }).second) {
                        continue;
                    }
                    const auto& keys = tracks[target];
                    Bytes times;
                    Num lo, hi;
                    for (size_t k = 0; k < keys.size(); k++) {
                        Num t = I(keys[k].frame) / I(FPS);
                        pack_f32(times, t);
                        if (k == 0 || t < lo) {
                            lo = t;
                        }
                        if (k == 0 || t > hi) {
                            hi = t;
                        }
                    }
                    Json mn = Json::array(), mx = Json::array();
                    mn.push(js(lo));
                    mx.push(js(hi));
                    size_t times_index = accessor(times, keys.size(), "SCALAR", 5126, &mn, &mx);
                    Bytes values;
                    for (const auto& k : keys) {
                        for (Num c : k.value) {
                            pack_f32(values, c);
                        }
                    }
                    size_t width = keys[0].value.size();
                    size_t values_index = accessor(values, keys.size(), width == 4 ? "VEC4" : "VEC3", 5126);
                    Json sampler = Json::object();
                    sampler.set("input", static_cast<long long>(times_index));
                    sampler.set("output", static_cast<long long>(values_index));
                    sampler.set("interpolation", "LINEAR");
                    samplers.push(sampler);
                    Json channel = Json::object();
                    channel.set("sampler", static_cast<long long>(samplers.size() - 1));
                    Json t = Json::object();
                    t.set("node", static_cast<long long>(object_nodes.at(obj)));
                    t.set("path", target);
                    channel.set("target", t);
                    channels.push(channel);
                }
            }
            if (!channels.items().empty()) {
                Json a = Json::object();
                a.set("name", path.stem().u8string());
                a.set("channels", channels);
                a.set("samplers", samplers);
                Json extras = Json::object();
                extras.set("frames", anim.at("frames"));
                a.set("extras", extras);
                setdefault_array(gltf, "animations").push(a);
            }
        }
    }

    void save(const fs::path& out, const std::string& name)
    {
        Json buffer = Json::object();
        buffer.set("uri", name + ".bin");
        buffer.set("byteLength", static_cast<long long>(blob.size()));
        arr("buffers").push(buffer);
        for (const char* key : { "images", "textures", "samplers", "skins" }) {
            if (gltf.find(key)->items().empty()) {
                gltf.erase(key);
            }
        }
        if (!gltf.has("images")) {
            gltf.erase("samplers");
        }
        fs::create_directories(out);
        std::ofstream(out / fs::u8path(name + ".bin"), std::ios::binary).write(reinterpret_cast<const char*>(blob.data()), static_cast<std::streamsize>(blob.size()));
        write_text(out / fs::u8path(name + ".gltf"), py_dumps(gltf, 1) + "\n");
        write_text(out / fs::u8path(name + ".basis.json"), py_dumps(folder.basis()) + "\n");
    }
};

Json rigid_primitives(Writer& writer, const Json& model, const std::vector<const Json*>& morphs)
{
    Num unit = num(model.at("scale")) / I(4096) * UNIT;
    Json primitives = Json::array();
    const auto& parts = model.at("parts").items();
    for (size_t index = 0; index < parts.size(); index++) {
        const Json& part = parts[index];
        const auto& rows = part.at("vertices").items();
        std::vector<int> flags;
        for (const Json& row : rows) {
            flags.push_back(static_cast<int>(row[6].as_int()));
        }
        auto tris = triangles(flags);
        if (tris.empty()) {
            continue;
        }
        std::vector<std::vector<Num>> points, normals, colours, uvs;
        for (const Json& row : rows) {
            V3 p = to_gltf(num(row[0]) * unit, num(row[1]) * unit, num(row[2]) * unit);
            points.push_back({ p[0], p[1], p[2] });
            V3 n = gltf_normal(v3(row, 3));
            normals.push_back({ n[0], n[1], n[2] });
            colours.push_back({ num(row[7]) / I(255), num(row[8]) / I(255), num(row[9]) / I(255), num(row[10]) / I(255) });
            uvs.push_back({ num(row[11]) / I(256), I(1) - num(row[12]) / I(256) });
        }
        Json attributes = Json::object();
        attributes.set("POSITION", static_cast<long long>(writer.floats(points, "VEC3")));
        attributes.set("NORMAL", static_cast<long long>(writer.floats(normals, "VEC3")));
        attributes.set("COLOR_0", static_cast<long long>(writer.floats(colours, "VEC4")));
        attributes.set("TEXCOORD_0", static_cast<long long>(writer.floats(uvs, "VEC2")));
        Json primitive = Json::object();
        primitive.set("attributes", attributes);
        primitive.set("indices", static_cast<long long>(writer.indices(tris)));
        primitive.set("material", static_cast<long long>(writer.material(part.at("material").as_int())));
        if (!morphs.empty()) {
            Json targets = Json::array();
            for (const Json* morph : morphs) {
                Num t_unit = num(morph->at("scale")) / I(4096) * UNIT;
                const auto& t_rows = morph->at("parts")[index].at("vertices").items();
                std::vector<std::vector<Num>> deltas, normal_deltas;
                for (size_t k = 0; k < t_rows.size() && k < points.size(); k++) {
                    V3 p = to_gltf(num(t_rows[k][0]) * t_unit, num(t_rows[k][1]) * t_unit, num(t_rows[k][2]) * t_unit);
                    deltas.push_back({ p[0] - points[k][0], p[1] - points[k][1], p[2] - points[k][2] });
                }
                for (size_t k = 0; k < t_rows.size() && k < normals.size(); k++) {
                    V3 n = gltf_normal(v3(t_rows[k], 3));
                    normal_deltas.push_back({ n[0] - normals[k][0], n[1] - normals[k][1], n[2] - normals[k][2] });
                }
                Json t = Json::object();
                t.set("POSITION", static_cast<long long>(writer.floats(deltas, "VEC3")));
                t.set("NORMAL", static_cast<long long>(writer.floats(normal_deltas, "VEC3")));
                targets.push(t);
            }
            primitive.set("targets", targets);
        }
        primitives.push(primitive);
    }
    return primitives;
}

Json shadow_primitives(Writer& writer, const Json& model)
{
    Num unit = num(model.at("scale")) / I(4096) * UNIT;
    Json primitives = Json::array();
    for (const Json& part : model.at("parts").items()) {
        const auto& idx = part.at("indices").items();
        std::vector<std::array<int, 3>> tris;
        for (size_t i = 0; i + 2 < idx.size(); i += 3) {
            tris.push_back({ static_cast<int>(idx[i].as_int()), static_cast<int>(idx[i + 1].as_int()), static_cast<int>(idx[i + 2].as_int()) });
        }
        if (tris.empty()) {
            continue;
        }
        std::vector<std::vector<Num>> points;
        for (const Json& row : part.at("positions").items()) {
            V3 p = to_gltf(num(row[0]) * unit, num(row[1]) * unit, num(row[2]) * unit);
            points.push_back({ p[0], p[1], p[2] });
        }
        Json attributes = Json::object();
        attributes.set("POSITION", static_cast<long long>(writer.floats(points, "VEC3")));
        Json primitive = Json::object();
        primitive.set("attributes", attributes);
        primitive.set("indices", static_cast<long long>(writer.indices(tris)));
        primitive.set("material", static_cast<long long>(writer.material(std::nullopt)));
        primitives.push(primitive);
    }
    return primitives;
}

Json skinned_primitives(Writer& writer, const Json& model)
{
    Json primitives = Json::array();
    auto parts_vertices = skinned_vertices(writer.folder, model);
    const auto& parts = model.at("parts").items();
    for (size_t p = 0; p < parts_vertices.size() && p < parts.size(); p++) {
        const auto& [part_index, vertices] = parts_vertices[p];
        std::vector<int> flags;
        for (const auto& v : vertices) {
            flags.push_back(static_cast<int>(v.flag));
        }
        auto tris = triangles(flags);
        if (tris.empty()) {
            continue;
        }
        std::vector<std::vector<Num>> positions, normals, uvs, weights;
        Bytes joints;
        for (const auto& v : vertices) {
            auto pairs = v.weights;
            std::stable_sort(pairs.begin(), pairs.end(), [](const auto& a, const auto& b) { return -a.second.v < -b.second.v; });
            if (pairs.size() > 4) {
                pairs.resize(4);
            }
            while (pairs.size() < 4) {
                pairs.push_back({ 0, Num(0.0) });
            }
            std::vector<Num> w;
            for (const auto& [j, x] : pairs) {
                pack_u16(joints, static_cast<uint32_t>(j));
                w.push_back(x);
            }
            weights.push_back(w);
            V3 g = to_gltf(v.position[0] * UNIT, v.position[1] * UNIT, v.position[2] * UNIT);
            positions.push_back({ g[0], g[1], g[2] });
            V3 n = gltf_normal(v.normal);
            normals.push_back({ n[0], n[1], n[2] });
            uvs.push_back({ v.uv[0] / I(256), I(1) - v.uv[1] / I(256) });
        }
        Json attributes = Json::object();
        attributes.set("POSITION", static_cast<long long>(writer.floats(positions, "VEC3")));
        attributes.set("NORMAL", static_cast<long long>(writer.floats(normals, "VEC3")));
        attributes.set("TEXCOORD_0", static_cast<long long>(writer.floats(uvs, "VEC2")));
        attributes.set("JOINTS_0", static_cast<long long>(writer.accessor(joints, vertices.size(), "VEC4", 5123)));
        attributes.set("WEIGHTS_0", static_cast<long long>(writer.floats(weights, "VEC4")));
        Json primitive = Json::object();
        primitive.set("attributes", attributes);
        primitive.set("indices", static_cast<long long>(writer.indices(tris)));
        primitive.set("material", static_cast<long long>(writer.material(parts[p].at("material").as_int(), part_index)));
        primitives.push(primitive);
    }
    return primitives;
}

// ---- Reading a glTF back ----

using Rows = std::vector<std::vector<Num>>;

struct Doc {
    Json gltf;
    std::vector<Bytes> buffers;
};

long long jint(const Json& obj, const char* key, long long fallback)
{
    const Json* f = obj.find(key);
    return f ? f->as_int() : fallback;
}

std::vector<Num> unpack_row(const Bytes& data, size_t at, int component, size_t width)
{
    static const std::map<int, size_t> SIZES = { { 5120, 1 }, { 5121, 1 }, { 5122, 2 }, { 5123, 2 }, { 5125, 4 }, { 5126, 4 } };
    size_t size = SIZES.at(component);
    if (at > data.size() || size * width > data.size() - at) {
        throw std::runtime_error("glTF: an accessor reads past its buffer");
    }
    std::vector<Num> out;
    for (size_t k = 0; k < width; k++) {
        const uint8_t* p = &data[at + k * size];
        switch (component) {
        case 5120: out.push_back(I(static_cast<int8_t>(p[0]))); break;
        case 5121: out.push_back(I(p[0])); break;
        case 5122: out.push_back(I(static_cast<int16_t>(p[0] | p[1] << 8))); break;
        case 5123: out.push_back(I(static_cast<uint16_t>(p[0] | p[1] << 8))); break;
        case 5125: out.push_back(I(static_cast<uint32_t>(p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24))); break;
        default: {
            uint32_t u = static_cast<uint32_t>(p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24);
            float f;
            std::memcpy(&f, &u, 4);
            out.push_back(Num(static_cast<double>(f)));
        }
        }
    }
    return out;
}

size_t component_size(int component)
{
    return component == 5120 || component == 5121 ? 1 : component == 5122 || component == 5123 ? 2 : 4;
}

size_t type_width(const std::string& type)
{
    static const std::map<std::string, size_t> W = { { "SCALAR", 1 }, { "VEC2", 2 }, { "VEC3", 3 }, { "VEC4", 4 }, { "MAT4", 16 } };
    return W.at(type);
}

Rows read_view(const Doc& doc, const Json& ref, int component, size_t width, size_t count)
{
    const Json& view = doc.gltf.at("bufferViews")[static_cast<size_t>(ref.at("bufferView").as_int())];
    long long offset = jint(view, "byteOffset", 0) + jint(ref, "byteOffset", 0);
    if (offset < 0 || count > (1u << 24)) {
        throw std::runtime_error("glTF: a sparse accessor's offset or count isn't one");
    }
    size_t base = static_cast<size_t>(offset);
    size_t size = component_size(component) * width;
    const Bytes& data = doc.buffers.at(static_cast<size_t>(view.at("buffer").as_int()));
    Rows out;
    for (size_t i = 0; i < count; i++) {
        out.push_back(unpack_row(data, base + i * size, component, width));
    }
    return out;
}

Rows read_accessor(const Doc& doc, long long index)
{
    const Json& entry = doc.gltf.at("accessors")[static_cast<size_t>(index)];
    int component = static_cast<int>(entry.at("componentType").as_int());
    size_t width = type_width(entry.at("type").str());
    if (entry.at("count").as_int() < 0 || entry.at("count").as_int() > (1 << 24)) {
        throw std::runtime_error("glTF: an accessor's count isn't one (" + std::to_string(entry.at("count").as_int()) + ")");
    }
    size_t count = static_cast<size_t>(entry.at("count").as_int());
    Rows values;
    if (!entry.has("bufferView")) {
        values.assign(count, std::vector<Num>(width, I(0)));
    }
    else {
        const Json& view = doc.gltf.at("bufferViews")[static_cast<size_t>(entry.at("bufferView").as_int())];
        size_t size = component_size(component) * width;
        size_t stride = static_cast<size_t>(jint(view, "byteStride", static_cast<long long>(size)));
        const Bytes& data = doc.buffers.at(static_cast<size_t>(view.at("buffer").as_int()));
        long long offset = jint(view, "byteOffset", 0) + jint(entry, "byteOffset", 0);
        if (offset < 0 || jint(view, "byteStride", 0) < 0) {
            throw std::runtime_error("glTF: a negative offset or stride");
        }
        size_t base = static_cast<size_t>(offset);
        for (size_t i = 0; i < count; i++) {
            values.push_back(unpack_row(data, base + i * stride, component, width));
        }
    }
    if (const Json* sparse = entry.find("sparse")) {
        size_t n = static_cast<size_t>(sparse->at("count").as_int());
        Rows positions = read_view(doc, sparse->at("indices"), static_cast<int>(sparse->at("indices").at("componentType").as_int()), 1, n);
        Rows replacements = read_view(doc, sparse->at("values"), component, width, n);
        for (size_t k = 0; k < n; k++) {
            values.at(static_cast<size_t>(positions[k][0].v)) = replacements[k];
        }
    }
    if (const Json* nz = entry.find("normalized"); nz && nz->as_bool()) {
        static const std::map<int, int> NORMALIZE = { { 5120, 127 }, { 5121, 255 }, { 5122, 32767 }, { 5123, 65535 } };
        Num scale = I(NORMALIZE.at(component));
        for (auto& row : values) {
            for (Num& v : row) {
                v = v / scale;
            }
        }
    }
    return values;
}

M4 node_matrix(const Json& node)
{
    M4 out;
    if (const Json* m = node.find("matrix")) {
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 4; c++) {
                out[r][c] = num((*m)[static_cast<size_t>(c * 4 + r)]);
            }
        }
        return out;
    }
    std::array<Num, 4> q = { I(0), I(0), I(0), I(1) };
    V3 s = { I(1), I(1), I(1) }, t = { I(0), I(0), I(0) };
    if (const Json* r = node.find("rotation")) {
        q = { num((*r)[0]), num((*r)[1]), num((*r)[2]), num((*r)[3]) };
    }
    if (const Json* sc = node.find("scale")) {
        s = v3(*sc);
    }
    if (const Json* tr = node.find("translation")) {
        t = v3(*tr);
    }
    M3 rot = quaternion_matrix(q);
    for (int i = 0; i < 3; i++) {
        out[i] = { rot[i][0] * s[0], rot[i][1] * s[1], rot[i][2] * s[2], t[i] };
    }
    out[3] = { I(0), I(0), I(0), I(1) };
    return out;
}

struct NodeWorlds {
    const Json& nodes;
    std::map<size_t, size_t> parents;
    std::map<size_t, M4> cache;
    explicit NodeWorlds(const Json& n) : nodes(n)
    {
        for (size_t index = 0; index < nodes.size(); index++) {
            if (const Json* children = nodes[index].find("children")) {
                for (const Json& c : children->items()) {
                    parents[static_cast<size_t>(c.as_int())] = index;
                }
            }
        }
    }
    const M4& operator()(size_t index)
    {
        auto it = cache.find(index);
        if (it != cache.end()) {
            return it->second;
        }
        M4 matrix = node_matrix(nodes[index]);
        auto p = parents.find(index);
        if (p != parents.end()) {
            matrix = mul((*this)(p->second), matrix);
        }
        return cache[index] = matrix;
    }
};

std::optional<M4> mesh_correction(Folder& folder, const Json& gltf, size_t mesh_index, std::optional<long long> owner)
{
    const Json* node = nullptr;
    for (const Json& n : gltf.at("nodes").items()) {
        if (const Json* m = n.find("mesh"); m && m->as_int() == static_cast<long long>(mesh_index)) {
            node = &n;
            break;
        }
    }
    if (!node) {
        return std::nullopt;
    }
    bool flip = owner && folder.mirrored(*owner);
    M4 matrix = mul(invert(flip ? mirror_matrix() : identity_float()), node_matrix(*node));
    M4 id = identity_float();
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            if (!(std::fabs(matrix[r][c].v - id[r][c].v) < 1e-6)) {
                return matrix;
            }
        }
    }
    return std::nullopt;
}

M4 normal_matrix(const M4& matrix)
{
    M4 inverse = invert(matrix), out;
    for (int r = 0; r < 3; r++) {
        out[r] = { inverse[0][r], inverse[1][r], inverse[2][r], I(0) };
    }
    out[3] = { I(0), I(0), I(0), I(1) };
    return out;
}

M4 matrix_from_columns(const std::vector<Num>& m)
{
    M4 out;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            out[r][c] = m.at(static_cast<size_t>(c * 4 + r));
        }
    }
    return out;
}

std::vector<M4> skin_matrices(const Doc& doc, long long skin, const std::map<std::string, M4>& rest)
{
    const Json& nodes = doc.gltf.at("nodes");
    NodeWorlds world(nodes);
    const Json& entry = doc.gltf.at("skins")[static_cast<size_t>(skin)];
    const auto& joints = entry.at("joints").items();
    std::vector<M4> inverse;
    if (const Json* ibm = entry.find("inverseBindMatrices")) {
        for (const auto& m : read_accessor(doc, ibm->as_int())) {
            inverse.push_back(matrix_from_columns(m));
        }
    }
    else {
        inverse.assign(joints.size(), identity_float());
    }
    auto name_of = [&](size_t index) {
        const Json* n = nodes[index].find("name");
        return strip_suffix(n ? n->str() : "");
    };
    std::vector<std::optional<M4>> out;
    std::optional<M4> shared;
    std::map<size_t, M4> armatures;
    for (size_t j = 0; j < joints.size(); j++) {
        size_t index = static_cast<size_t>(joints[j].as_int());
        std::string name = name_of(index);
        auto r = rest.find(name);
        if (r == rest.end()) {
            out.push_back(mul(world(index), inverse.at(j)));
            continue;
        }
        size_t above = index;
        while (world.parents.count(above) && rest.count(name_of(world.parents.at(above)))) {
            above = world.parents.at(above);
        }
        M4 armature = world.parents.count(above) ? world(world.parents.at(above)) : identity_float();
        if (std::fabs(determinant(r->second).v) > 1e-9 && std::fabs(determinant(inverse.at(j)).v) > 1e-9) {
            out.push_back(mul(mul(armature, r->second), inverse.at(j)));
            if (!shared) {
                shared = out.back();
            }
        }
        else {
            out.push_back(std::nullopt);
            armatures[j] = armature;
        }
    }
    std::vector<M4> result;
    for (size_t j = 0; j < out.size(); j++) {
        result.push_back(out[j] ? *out[j] : shared ? *shared : armatures.at(j));
    }
    return result;
}

std::map<std::string, M4> rest_worlds(Folder& folder)
{
    Writer writer(folder);
    writer.objects();
    const Json& nodes = writer.arr("nodes");
    NodeWorlds world(nodes);
    std::map<std::string, M4> out;
    for (long long obj : folder.objects()) {
        size_t index = writer.object_nodes.at(obj);
        out[nodes[index].at("name").str()] = world(index);
    }
    return out;
}

long long clamp_int(long long value, long long low, long long high, const std::string& what)
{
    if (value < low || value > high) {
        throw std::runtime_error(what + " " + std::to_string(value) + " is outside " + std::to_string(low) + ".." + std::to_string(high));
    }
    return value;
}

long long round_num(Num v)
{
    return v.i ? static_cast<long long>(v.v) : static_cast<long long>(std::nearbyint(v.v));
}

long long clip(long long v, long long low, long long high)
{
    return std::max(low, std::min(high, v));
}

// MATERIAL (m<id>[p<part>]_): the id and part, or none.
std::optional<std::pair<long long, std::optional<long long>>> material_name(const std::string& name)
{
    size_t p = 0;
    if (p >= name.size() || name[p] != 'm') {
        return std::nullopt;
    }
    p++;
    size_t start = p;
    while (p < name.size() && std::isdigit(static_cast<unsigned char>(name[p]))) {
        p++;
    }
    if (p == start) {
        return std::nullopt;
    }
    long long id = std::stoll(name.substr(start, p - start));
    std::optional<long long> part;
    if (p < name.size() && name[p] == 'p') {
        size_t q = p + 1, s2 = q;
        while (q < name.size() && std::isdigit(static_cast<unsigned char>(name[q]))) {
            q++;
        }
        if (q > s2 && q < name.size() && name[q] == '_') {
            return std::make_pair(id, std::optional<long long>(std::stoll(name.substr(s2, q - s2))));
        }
    }
    if (p < name.size() && name[p] == '_') {
        return std::make_pair(id, part);
    }
    return std::nullopt;
}

struct Primitive {
    std::string material;
    std::map<std::string, Rows> attrs;
    std::optional<Rows> colours;
    std::vector<std::array<size_t, 3>> tris;
    std::vector<std::map<std::string, Rows>> targets;
};

struct Mesh {
    std::string name;
    std::vector<std::string> target_names;
    std::vector<Primitive> primitives;

    Mesh(const Doc& doc, const Json& mesh)
    {
        name = strip_suffix(mesh.at("name").str());
        if (const Json* extras = mesh.find("extras"); extras && extras->is_object()) {
            if (const Json* t = extras->find("targetNames")) {
                for (const Json& n : t->items()) {
                    target_names.push_back(n.str());
                }
            }
        }
        for (const Json& primitive : mesh.at("primitives").items()) {
            if (jint(primitive, "mode", 4) != 4) {
                throw std::runtime_error(name + ": only triangle lists can be imported");
            }
            Primitive p;
            if (const Json* m = primitive.find("material")) {
                p.material = doc.gltf.at("materials")[static_cast<size_t>(m->as_int())].at("name").str();
            }
            std::vector<std::pair<long long, std::string>> colour_names;
            for (const auto& [k, v] : primitive.at("attributes").members()) {
                if (k.rfind("COLOR_", 0) == 0) {
                    colour_names.push_back({ std::stoll(k.substr(6)), k });
                    continue;
                }
                p.attrs[k] = read_accessor(doc, v.as_int());
            }
            if (!colour_names.empty()) {
                std::stable_sort(colour_names.begin(), colour_names.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
                p.colours = read_accessor(doc, primitive.at("attributes").at(colour_names.back().second).as_int());
            }
            size_t count = p.attrs.at("POSITION").size();
            // Every attribute (and every shape key's) has a value per vertex: they're read by its index.
            for (const auto& [k, rows] : p.attrs) {
                if (rows.size() != count) {
                    throw std::runtime_error(name + ": " + k + " has " + std::to_string(rows.size()) + " values for " + std::to_string(count) + " vertices");
                }
            }
            if (p.colours && p.colours->size() != count) {
                throw std::runtime_error(name + ": its colours don't match its vertices");
            }
            std::vector<size_t> index_list;
            if (const Json* ind = primitive.find("indices")) {
                for (const auto& row : read_accessor(doc, ind->as_int())) {
                    index_list.push_back(static_cast<size_t>(row[0].v));
                }
            }
            else {
                for (size_t i = 0; i < count; i++) {
                    index_list.push_back(i);
                }
            }
            if (const Json* targets = primitive.find("targets")) {
                for (const Json& t : targets->items()) {
                    std::map<std::string, Rows> target;
                    for (const auto& [k, v] : t.members()) {
                        target[k] = read_accessor(doc, v.as_int());
                    }
                    for (const auto& [k, rows] : target) {
                        if (rows.size() != count) {
                            throw std::runtime_error(name + ": a shape key's " + k + " doesn't match its vertices");
                        }
                    }
                    p.targets.push_back(target);
                }
            }
            for (size_t k = 0; k + 2 < index_list.size(); k += 3) {
                p.tris.push_back({ index_list[k], index_list[k + 1], index_list[k + 2] });
            }
            primitives.push_back(std::move(p));
        }
    }
};

// write_json: the data as the file when it differs, noted as rewritten.
void write_json(const fs::path& path, const Json& data, std::vector<std::string>& rewritten, const std::string& record)
{
    std::string text = dumps(data);
    std::string old;
    try {
        old = read_text(path);
    }
    catch (const std::exception&) {
    }
    if (old != text) {
        write_text(path, text);
        rewritten.push_back(record);
    }
}

Json with_parts(const Json& model, Json parts)
{
    Json out = model;
    out.set("parts", std::move(parts));
    return out;
}

using Row12 = std::array<long long, 12>; // x y z, normal, colour, u v
using Tri12 = std::array<Row12, 3>;
using Key5 = std::array<long long, 5>;   // x y z u v

Key5 key5(const Row12& r)
{
    return { r[0], r[1], r[2], r[10], r[11] };
}

struct CanonItem {
    std::array<std::array<long long, 9>, 3> plain; // x y z, colour, u v
    std::array<std::array<long long, 3>, 3> normals;
};

std::map<long long, std::vector<CanonItem>> canonical(const std::vector<std::pair<long long, std::vector<Tri12>>>& by_material)
{
    std::map<long long, std::vector<CanonItem>> out;
    for (const auto& [material, tris] : by_material) {
        std::vector<CanonItem> items;
        for (const Tri12& tri : tris) {
            std::set<std::array<long long, 3>> positions;
            for (const Row12& v : tri) {
                positions.insert({ v[0], v[1], v[2] });
            }
            if (positions.size() < 3) {
                continue;
            }
            std::array<std::array<long long, 9>, 3> plain;
            std::array<std::array<long long, 5>, 3> keys;
            for (int j = 0; j < 3; j++) {
                const Row12& v = tri[j];
                plain[j] = { v[0], v[1], v[2], v[6], v[7], v[8], v[9], v[10], v[11] };
                keys[j] = { v[0], v[1], v[2], v[10], v[11] };
            }
            int k = 0;
            for (int j = 1; j < 3; j++) {
                if (keys[j] < keys[k]) {
                    k = j;
                }
            }
            CanonItem item;
            for (int j = 0; j < 3; j++) {
                int i = (k + j) % 3;
                item.plain[j] = plain[i];
                item.normals[j] = { tri[i][3], tri[i][4], tri[i][5] };
            }
            items.push_back(item);
        }
        auto sort_key = [](const CanonItem& it) {
            std::array<std::array<long long, 5>, 3> k;
            for (int j = 0; j < 3; j++) {
                const auto& v = it.plain[j];
                k[j] = { v[0], v[1], v[2], v[7], v[8] };
            }
            return k;
        };
        std::stable_sort(items.begin(), items.end(), [&](const CanonItem& a, const CanonItem& b) { return sort_key(a) < sort_key(b); });
        out[material] = items;
    }
    return out;
}

bool same_geometry(const std::map<long long, std::vector<CanonItem>>& a, const std::map<long long, std::vector<CanonItem>>& b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (const auto& [material, items] : a) {
        auto other = b.find(material);
        if (other == b.end() || other->second.size() != items.size()) {
            return false;
        }
        for (size_t t = 0; t < items.size(); t++) {
            for (int j = 0; j < 3; j++) {
                const auto& p = items[t].plain[j];
                const auto& q = other->second[t].plain[j];
                if (p[0] != q[0] || p[1] != q[1] || p[2] != q[2] || p[7] != q[7] || p[8] != q[8]) {
                    return false;
                }
                for (int c = 3; c < 7; c++) {
                    if (std::llabs(p[c] - q[c]) > COLOUR_TOLERANCE) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

std::vector<std::pair<long long, std::vector<Tri12>>> model_triangles(const Json& model)
{
    std::vector<std::pair<long long, std::vector<Tri12>>> out;
    for (const Json& part : model.at("parts").items()) {
        const auto& rows = part.at("vertices").items();
        std::vector<int> flags;
        for (const Json& row : rows) {
            flags.push_back(static_cast<int>(row[6].as_int()));
        }
        long long material = part.at("material").as_int();
        auto slot = std::find_if(out.begin(), out.end(), [&](const auto& e) { return e.first == material; });
        if (slot == out.end()) {
            out.push_back({ material, {} });
            slot = out.end() - 1;
        }
        for (const auto& t : triangles(flags)) {
            Tri12 tri;
            for (int j = 0; j < 3; j++) {
                const Json& r = rows[static_cast<size_t>(t[j])];
                Row12 v;
                for (int c = 0; c < 6; c++) {
                    v[c] = r[c].as_int();
                }
                for (int c = 7; c < 13; c++) {
                    v[c - 1] = r[c].as_int();
                }
                tri[j] = v;
            }
            slot->second.push_back(tri);
        }
    }
    return out;
}

V3 vec(const std::vector<Num>& v)
{
    return { v.at(0), v.at(1), v.at(2) };
}

using Shape = std::pair<std::array<double, 3>, std::array<double, 3>>;

std::array<double, 3> dbl(const V3& v)
{
    return { v[0].v, v[1].v, v[2].v };
}

void import_rigid(Folder& folder, const std::string& path, const Mesh& mesh, std::vector<std::string>& rewritten, const std::optional<M4>& correction)
{
    std::optional<M4> normals_by;
    if (correction) {
        normals_by = normal_matrix(*correction);
    }
    auto place = [&](const V3& v) { return correction ? transform(*correction, v) : v; };
    auto orient = [&](const V3& v) { return correction ? rotate(*normals_by, v) : v; };
    const Json& original = *folder.model(path);
    Num unit = num(original.at("scale")) / I(4096) * UNIT;
    const std::string& stem = mesh.name;
    std::map<Key5, long long> alphas;
    for (const Json& part : original.at("parts").items()) {
        for (const Json& row : part.at("vertices").items()) {
            alphas[{ row[0].as_int(), row[1].as_int(), row[2].as_int(), row[11].as_int(), row[12].as_int() }] = row[10].as_int();
        }
    }
    std::vector<std::pair<long long, std::vector<Tri12>>> by_material;
    std::map<size_t, std::map<Key5, std::vector<Shape>>> shapes;
    for (const Primitive& prim : mesh.primitives) {
        auto match = material_name(prim.material);
        if (!match) {
            throw std::runtime_error(stem + ": material '" + prim.material + "' does not name a CCS material (m<id>_...)");
        }
        const Rows& raw_points = prim.attrs.at("POSITION");
        size_t count = raw_points.size();
        Rows raw_normals = prim.attrs.count("NORMAL") ? prim.attrs.at("NORMAL") : Rows(count, { I(0), I(1), I(0) });
        Rows colours = prim.colours ? *prim.colours : Rows(count, std::vector<Num>(4, I(128) / I(255)));
        Rows uvs = prim.attrs.count("TEXCOORD_0") ? prim.attrs.at("TEXCOORD_0") : Rows(count, { I(0), I(1) });
        std::vector<Row12> rows;
        for (size_t i = 0; i < count; i++) {
            V3 point = place(vec(raw_points[i])), normal_in = orient(vec(raw_normals[i]));
            V3 g = from_gltf(point[0], point[1], point[2]);
            V3 gn = from_gltf(normal_in[0], normal_in[1], normal_in[2]);
            Row12 row;
            for (int c = 0; c < 3; c++) {
                row[c] = clamp_int(round_num(g[c] / unit), -32768, 32767, stem + " position");
                row[3 + c] = clip(round_num(gn[c] * I(NORMAL)), -127, 127);
            }
            const auto& colour = colours.at(i);
            for (size_t c = 0; c < colour.size() && c < 4; c++) {
                row[6 + c] = clip(round_num(colour[c] * I(255)), 0, 255);
            }
            row[10] = clamp_int(round_num(uvs[i][0] * I(256)), -32768, 32767, stem + " UV");
            row[11] = clamp_int(round_num((I(1) - uvs[i][1]) * I(256)), -32768, 32767, stem + " UV");
            if (colour.size() == 3) {
                auto a = alphas.find(key5(row));
                row[9] = a != alphas.end() ? a->second : 128;
            }
            rows.push_back(row);
            for (size_t t = 0; t < prim.targets.size(); t++) {
                const auto& target = prim.targets[t];
                const auto& tp = target.at("POSITION")[i];
                V3 p = place({ raw_points[i][0] + tp[0], raw_points[i][1] + tp[1], raw_points[i][2] + tp[2] });
                std::vector<Num> tn = target.count("NORMAL") ? target.at("NORMAL")[i] : std::vector<Num> { I(0), I(0), I(0) };
                V3 n = orient({ raw_normals[i][0] + tn[0], raw_normals[i][1] + tn[1], raw_normals[i][2] + tn[2] });
                Shape s = { dbl(from_gltf(p[0], p[1], p[2])), dbl(from_gltf(n[0], n[1], n[2])) };
                auto& found = shapes[t][key5(row)];
                if (std::find(found.begin(), found.end(), s) == found.end()) {
                    found.push_back(s);
                }
            }
        }
        long long material = match->first;
        auto slot = std::find_if(by_material.begin(), by_material.end(), [&](const auto& e) { return e.first == material; });
        if (slot == by_material.end()) {
            by_material.push_back({ material, {} });
            slot = by_material.end() - 1;
        }
        for (const auto& k : prim.tris) {
            Tri12 tri = { rows.at(k[0]), rows.at(k[1]), rows.at(k[2]) };
            std::set<std::array<long long, 3>> positions;
            for (const Row12& v : tri) {
                positions.insert({ v[0], v[1], v[2] });
            }
            if (positions.size() == 3) {
                slot->second.push_back(tri);
            }
        }
    }
    Json model = original;
    bool rebuilt = false;
    if (!same_geometry(canonical(by_material), canonical(model_triangles(original)))) {
        std::map<long long, Json> parents;
        for (const Json& part : original.at("parts").items()) {
            parents[part.at("material").as_int()] = part.at("parent");
        }
        Json default_parent = original.at("parts").items().empty() ? Json(0) : original.at("parts")[0].at("parent");
        Json parts = Json::array();
        for (const auto& [material, tris] : by_material) {
            std::set<Row12> unique;
            for (const Tri12& t : tris) {
                unique.insert(t.begin(), t.end());
            }
            std::vector<Row12> vertices(unique.begin(), unique.end());
            std::map<Row12, int> ids;
            for (size_t i = 0; i < vertices.size(); i++) {
                ids[vertices[i]] = static_cast<int>(i);
            }
            std::vector<std::array<int, 3>> strip_in;
            for (const Tri12& t : tris) {
                strip_in.push_back({ ids[t[0]], ids[t[1]], ids[t[2]] });
            }
            Json rows = Json::array();
            for (const auto& [v, flag] : stripify(strip_in)) {
                const Row12& r = vertices[static_cast<size_t>(v)];
                Json row = Json::array();
                for (int c = 0; c < 6; c++) {
                    row.push(r[c]);
                }
                row.push(flag);
                for (int c = 6; c < 12; c++) {
                    row.push(r[c]);
                }
                rows.push(row);
            }
            Json part = Json::object();
            auto pp = parents.find(material);
            part.set("parent", pp != parents.end() ? pp->second : default_parent);
            part.set("material", material);
            part.set("vertices", rows);
            parts.push(part);
        }
        model = with_parts(original, parts);
        rebuilt = true;
        write_json(folder.directory / safe_relative(path), model, rewritten, path);
    }
    for (size_t t = 0; t < mesh.target_names.size(); t++) {
        const std::string& target_name = mesh.target_names[t];
        std::optional<std::string> target_path;
        for (const auto& [p, m] : folder.models) {
            if (stem_of(p) == target_name) {
                target_path = p;
                break;
            }
        }
        if (!target_path || !shapes.count(t)) {
            continue;
        }
        const Json& target = *folder.model(*target_path);
        Num t_unit = num(target.at("scale")) / I(4096) * UNIT;
        const auto& target_parts = target.at("parts").items();
        Json parts = Json::array();
        const auto& model_parts = model.at("parts").items();
        for (size_t index = 0; index < model_parts.size(); index++) {
            const Json& part = model_parts[index];
            const Json& old_part = target_parts.at(std::min(index, target_parts.size() - 1));
            static const Json empty = Json::array();
            const Json& old = index < target_parts.size() ? old_part.at("vertices") : empty;
            Json rows = Json::array();
            const auto& vertices = part.at("vertices").items();
            for (size_t i = 0; i < vertices.size(); i++) {
                const Json& row = vertices[i];
                auto found_it = shapes[t].find({ row[0].as_int(), row[1].as_int(), row[2].as_int(), row[11].as_int(), row[12].as_int() });
                if (found_it == shapes[t].end() || found_it->second.empty()) {
                    throw std::runtime_error(target_name + ": no shape-key position for a vertex of " + stem);
                }
                const auto& found = found_it->second;
                Shape chosen = found[0];
                if (found.size() > 1 && i < old.size()) {
                    std::optional<Num> best;
                    for (const Shape& c : found) {
                        PySum s;
                        for (int k = 0; k < 3; k++) {
                            Num d = Num(c.first[k]) / t_unit - num(old[i][k]);
                            s.add(d * d);
                        }
                        Num v = s.result();
                        if (!best || v < *best) {
                            best = v;
                            chosen = c;
                        }
                    }
                }
                Json out_row = Json::array();
                std::array<long long, 3> xyz;
                for (int k = 0; k < 3; k++) {
                    xyz[k] = clamp_int(round_num(Num(chosen.first[k]) / t_unit), -32768, 32767, target_name + " position");
                }
                bool keep_normal = !rebuilt && i < old.size() && xyz[0] == old[i][0].as_int() && xyz[1] == old[i][1].as_int() && xyz[2] == old[i][2].as_int();
                for (int k = 0; k < 3; k++) {
                    out_row.push(xyz[k]);
                }
                for (int k = 0; k < 3; k++) {
                    if (keep_normal) {
                        out_row.push(old[i][3 + k]);
                    }
                    else {
                        out_row.push(clip(round_num(Num(chosen.second[k]) * I(NORMAL)), -127, 127));
                    }
                }
                out_row.push(row[6]);
                rows.push(out_row);
            }
            Json np = Json::object();
            np.set("parent", old_part.at("parent"));
            np.set("material", part.at("material"));
            np.set("vertices", rows);
            if (old_part.has("padding") && rows.size() == old.size()) {
                np.set("padding", old_part.at("padding"));
            }
            parts.push(np);
        }
        if (!rebuilt) {
            bool same = parts.size() == target_parts.size();
            for (size_t p = 0; same && p < parts.size(); p++) {
                const auto& a = parts[p].at("vertices").items();
                const auto& b = target_parts[p].at("vertices").items();
                same = a.size() == b.size();
                for (size_t i = 0; same && i < a.size(); i++) {
                    for (int k = 0; k < 3; k++) {
                        same = same && a[i][k].as_int() == b[i][k].as_int();
                    }
                }
            }
            if (same) {
                continue;
            }
        }
        write_json(folder.directory / safe_relative(*target_path), with_parts(target, parts), rewritten, *target_path);
    }
}

void import_shadow(Folder& folder, const std::string& path, const Mesh& mesh, std::vector<std::string>& rewritten, const std::optional<M4>& correction)
{
    const Json& original = *folder.model(path);
    Num unit = num(original.at("scale")) / I(4096) * UNIT;
    using P3 = std::array<long long, 3>;
    using T3 = std::array<P3, 3>;
    std::vector<T3> tris;
    for (const Primitive& prim : mesh.primitives) {
        std::vector<P3> points;
        for (const auto& p : prim.attrs.at("POSITION")) {
            V3 v = correction ? transform(*correction, vec(p)) : vec(p);
            V3 g = from_gltf(v[0], v[1], v[2]);
            P3 q;
            for (int c = 0; c < 3; c++) {
                q[c] = clamp_int(round_num(g[c] / unit), -32768, 32767, mesh.name + " position");
            }
            points.push_back(q);
        }
        for (const auto& k : prim.tris) {
            T3 t = { points.at(k[0]), points.at(k[1]), points.at(k[2]) };
            if (std::set<P3>(t.begin(), t.end()).size() == 3) {
                tris.push_back(t);
            }
        }
    }
    auto key = [](const std::vector<T3>& triangles) {
        std::vector<T3> out;
        for (const T3& t : triangles) {
            int k = 0;
            for (int j = 1; j < 3; j++) {
                if (t[j] < t[k]) {
                    k = j;
                }
            }
            out.push_back({ t[k], t[(k + 1) % 3], t[(k + 2) % 3] });
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    std::vector<T3> old;
    for (const Json& part : original.at("parts").items()) {
        const auto& idx = part.at("indices").items();
        const auto& pos = part.at("positions").items();
        for (size_t j = 0; j + 2 < idx.size(); j += 3) {
            T3 t;
            for (int k = 0; k < 3; k++) {
                const Json& p = pos.at(static_cast<size_t>(idx[j + k].as_int()));
                t[k] = { p[0].as_int(), p[1].as_int(), p[2].as_int() };
            }
            if (std::set<P3>(t.begin(), t.end()).size() == 3) {
                old.push_back(t);
            }
        }
    }
    if (key(tris) == key(old)) {
        return;
    }
    std::set<P3> unique;
    for (const T3& t : tris) {
        unique.insert(t.begin(), t.end());
    }
    std::vector<P3> positions(unique.begin(), unique.end());
    std::map<P3, long long> ids;
    for (size_t i = 0; i < positions.size(); i++) {
        ids[positions[i]] = static_cast<long long>(i);
    }
    Json ps = Json::array(), is = Json::array();
    for (const P3& p : positions) {
        Json row = Json::array();
        for (long long c : p) {
            row.push(c);
        }
        ps.push(row);
    }
    for (const T3& t : tris) {
        for (const P3& p : t) {
            is.push(ids[p]);
        }
    }
    Json part = Json::object();
    part.set("positions", ps);
    part.set("indices", is);
    Json parts = Json::array();
    parts.push(part);
    write_json(folder.directory / safe_relative(path), with_parts(original, parts), rewritten, path);
}

struct SVert {
    std::array<double, 3> position, normal;
    std::vector<std::pair<long long, double>> influence; // insertion order
    std::array<long long, 2> uv;
};
using STri = std::array<SVert, 3>;

// Bones a skinned vertex is weighted to at most: glTF's four (JOINTS_0). The game's decoder and
// both renderers blend any number (the PS2's microcode reads each vertex's count); its own
// models use one or two, encoded as before.
constexpr size_t kMaxInfluences = 4;

double weight_of(const std::vector<std::pair<long long, double>>& w, long long k)
{
    for (const auto& [key, v] : w) {
        if (key == k) {
            return v;
        }
    }
    return 0;
}

void import_skinned(Folder& folder, const std::string& path, const Mesh& mesh, const std::vector<std::string>& joint_names, const std::vector<M4>& joint_matrices, std::vector<std::string>& rewritten)
{
    const Json& original = *folder.model(path);
    std::vector<M4> joint_inverses;
    for (const M4& m : joint_matrices) {
        joint_inverses.push_back(invert(m));
    }
    std::vector<long long> nodes = folder.clump(original);
    Num unit = num(original.at("scale")) / I(4096);
    std::map<std::string, long long> bones;
    {
        auto names = folder.joint_names(nodes);
        for (size_t i = 0; i < names.size(); i++) {
            bones[names[i]] = static_cast<long long>(i);
        }
    }
    const auto& orig_parts = original.at("parts").items();
    std::optional<size_t> skin_part;
    for (size_t i = 0; i < orig_parts.size(); i++) {
        if (orig_parts[i].has("weights")) {
            skin_part = i;
            break;
        }
    }
    std::map<size_t, std::vector<STri>> by_part;
    // A material other than its part's (one Blender added: new_materials) makes a part of its own
    // after the model's, like that part (its weights or its parent) but with that material.
    std::vector<std::pair<size_t, long long>> extra_parts;
    for (const Primitive& prim : mesh.primitives) {
        auto match = material_name(prim.material);
        if (!match) {
            throw std::runtime_error(mesh.name + ": material '" + prim.material + "' does not name a CCS material (m<id>[p<part>]_...) and has no PNG image texture");
        }
        std::optional<size_t> part = match->second ? std::optional<size_t>(static_cast<size_t>(*match->second)) : skin_part;
        if (!match->second) { // (a skinned part with this material already, from an earlier import, rather than another)
            for (size_t i = 0; i < orig_parts.size(); i++) {
                if (orig_parts[i].has("weights") && orig_parts[i].at("material").as_int() == match->first) {
                    part = i;
                    break;
                }
            }
        }
        if (!part || *part >= orig_parts.size()) {
            throw std::runtime_error(mesh.name + ": material '" + prim.material + "' names no part of this model");
        }
        if (orig_parts[*part].at("material").as_int() != match->first) {
            std::pair<size_t, long long> key { *part, match->first };
            auto at = std::find(extra_parts.begin(), extra_parts.end(), key);
            if (at == extra_parts.end()) {
                extra_parts.push_back(key);
                at = extra_parts.end() - 1;
            }
            part = orig_parts.size() + static_cast<size_t>(at - extra_parts.begin());
        }
        const Rows& positions = prim.attrs.at("POSITION");
        size_t count = positions.size();
        Rows normals = prim.attrs.count("NORMAL") ? prim.attrs.at("NORMAL") : Rows(count, { I(0), I(1), I(0) });
        Rows uvs = prim.attrs.count("TEXCOORD_0") ? prim.attrs.at("TEXCOORD_0") : Rows(count, { I(0), I(1) });
        const Rows* joints = prim.attrs.count("JOINTS_0") ? &prim.attrs.at("JOINTS_0") : nullptr;
        const Rows* weights = prim.attrs.count("WEIGHTS_0") ? &prim.attrs.at("WEIGHTS_0") : nullptr;
        std::vector<SVert> vertices;
        for (size_t i = 0; i < count; i++) {
            std::vector<std::pair<long long, double>> influence;
            M4 blend;
            for (auto& row : blend) {
                row = { Num(0.0), Num(0.0), Num(0.0), Num(0.0) };
            }
            if (joints && weights && !joints->empty() && !weights->empty()) {
                PySum total_sum;
                for (Num w : (*weights)[i]) {
                    if (w > I(0)) {
                        total_sum.add(w);
                    }
                }
                Num total = total_sum.result();
                if (total.v == 0) {
                    total = I(1);
                }
                const auto& jr = (*joints)[i];
                const auto& wr = (*weights)[i];
                for (size_t k = 0; k < jr.size() && k < wr.size(); k++) {
                    Num w = wr[k];
                    if (!(w > I(0))) {
                        continue;
                    }
                    size_t j = static_cast<size_t>(jr[k].v);
                    auto bone = bones.find(strip_suffix(joint_names.at(j)));
                    if (bone == bones.end()) {
                        throw std::runtime_error(mesh.name + ": bone '" + joint_names.at(j) + "' is not in the model's clump");
                    }
                    bool seen = false;
                    for (auto& [b, v] : influence) {
                        if (b == bone->second) {
                            v = (Num(v) + w).v;
                            seen = true;
                        }
                    }
                    if (!seen) {
                        influence.push_back({ bone->second, (I(0) + w).v });
                    }
                    const M4& inv = joint_inverses.at(j);
                    for (int r = 0; r < 4; r++) {
                        for (int c = 0; c < 4; c++) {
                            blend[r][c] = blend[r][c] + w / total * inv[r][c];
                        }
                    }
                }
                blend = invert(blend);
            }
            else {
                blend = identity_float();
            }
            V3 moved = transform(blend, vec(positions[i]));
            V3 g = from_gltf(moved[0], moved[1], moved[2]);
            V3 n = rotate(blend, vec(normals[i]));
            V3 gn = from_gltf(n[0], n[1], n[2]);
            SVert v;
            v.position = { (g[0] / UNIT).v, (g[1] / UNIT).v, (g[2] / UNIT).v };
            v.normal = dbl(gn);
            v.influence = influence;
            v.uv = { clamp_int(round_num(uvs[i][0] * I(256)), -32768, 32767, mesh.name + " UV"),
                clamp_int(round_num((I(1) - uvs[i][1]) * I(256)), -32768, 32767, mesh.name + " UV") };
            vertices.push_back(v);
        }
        for (const auto& t : prim.tris) {
            by_part[*part].push_back({ vertices.at(t[0]), vertices.at(t[1]), vertices.at(t[2]) });
        }
    }
    double tolerance = std::max(POSITION_TOLERANCE, unit.v);
    auto close = [&](const SVert& a, const SVert& b) {
        if (a.uv != b.uv) {
            return false;
        }
        for (int k = 0; k < 3; k++) {
            if (!(std::fabs(a.position[k] - b.position[k]) <= tolerance)) {
                return false;
            }
        }
        std::set<long long> keys;
        for (const auto& [k, w] : a.influence) {
            keys.insert(k);
        }
        for (const auto& [k, w] : b.influence) {
            keys.insert(k);
        }
        for (long long k : keys) {
            if (!(std::fabs(weight_of(a.influence, k) - weight_of(b.influence, k)) <= WEIGHT_TOLERANCE)) {
                return false;
            }
        }
        return true;
    };
    auto solid = [](const std::vector<STri>& tris) {
        std::vector<STri> out;
        for (const STri& t : tris) {
            std::set<std::array<long long, 3>> snapped;
            for (const SVert& v : t) {
                snapped.insert({ pyround(v.position[0] / POSITION_TOLERANCE), pyround(v.position[1] / POSITION_TOLERANCE), pyround(v.position[2] / POSITION_TOLERANCE) });
            }
            if (snapped.size() == 3) {
                out.push_back(t);
            }
        }
        return out;
    };
    auto uv_key = [](const STri& t) {
        std::array<std::array<long long, 2>, 3> k = { t[0].uv, t[1].uv, t[2].uv };
        std::sort(k.begin(), k.end());
        return k;
    };
    auto same = [&](const std::vector<STri>& new_in, const std::vector<STri>& old_in) {
        std::vector<STri> nw = solid(new_in), od = solid(old_in);
        if (nw.size() != od.size()) {
            return false;
        }
        std::map<std::array<std::array<long long, 2>, 3>, std::vector<STri>> pool;
        for (const STri& t : od) {
            pool[uv_key(t)].push_back(t);
        }
        for (const STri& t : nw) {
            auto& candidates = pool[uv_key(t)];
            bool matched = false;
            for (size_t k = 0; k < candidates.size() && !matched; k++) {
                for (int r = 0; r < 3 && !matched; r++) {
                    bool all = true;
                    for (int j = 0; j < 3 && all; j++) {
                        all = close(t[(r + j) % 3], candidates[k][j]);
                    }
                    if (all) {
                        candidates.erase(candidates.begin() + static_cast<std::ptrdiff_t>(k));
                        matched = true;
                    }
                }
            }
            if (!matched) {
                return false;
            }
        }
        return true;
    };
    std::map<size_t, std::vector<STri>> old;
    for (const auto& [part_index, vertices] : skinned_vertices(folder, original)) {
        size_t index = part_index ? *part_index : skin_part.value_or(0);
        std::vector<int> flags;
        for (const SkinVertex& v : vertices) {
            flags.push_back(static_cast<int>(v.flag));
        }
        auto convert = [](const SkinVertex& v) {
            SVert s;
            s.position = dbl(v.position);
            s.normal = dbl(v.normal);
            for (const auto& [k, w] : v.weights) {
                s.influence.push_back({ k, w.v });
            }
            s.uv = { round_num(v.uv[0]), round_num(v.uv[1]) };
            return s;
        };
        std::vector<STri> tris;
        for (const auto& t : triangles(flags)) {
            tris.push_back({ convert(vertices[static_cast<size_t>(t[0])]), convert(vertices[static_cast<size_t>(t[1])]), convert(vertices[static_cast<size_t>(t[2])]) });
        }
        old[index] = tris;
    }
    {
        std::set<size_t> new_keys, old_keys;
        for (const auto& [k, v] : by_part) {
            new_keys.insert(k);
        }
        for (const auto& [k, v] : old) {
            if (!v.empty()) {
                old_keys.insert(k);
            }
        }
        bool unchanged = new_keys == old_keys;
        for (const auto& [k, tris] : by_part) {
            if (!unchanged) {
                break;
            }
            unchanged = same(tris, old[k]);
        }
        if (unchanged) {
            return;
        }
    }
    Json parts = Json::array();
    for (size_t index = 0; index < orig_parts.size() + extra_parts.size(); index++) {
        const Json& part = index < orig_parts.size() ? orig_parts[index] : orig_parts[extra_parts[index - orig_parts.size()].first];
        Json part_material = index < orig_parts.size() ? part.at("material") : Json(extra_parts[index - orig_parts.size()].second);
        static const std::vector<STri> none;
        const std::vector<STri>& tris = by_part.count(index) ? by_part.at(index) : none;
        using VKey = std::tuple<std::array<double, 3>, std::array<double, 3>, std::array<long long, 2>>;
        if (!part.has("weights")) {
            M4 matrix = invert(folder.world(nodes.at(static_cast<size_t>(part.at("parent").as_int()))));
            using R8 = std::array<long long, 8>;
            std::map<VKey, R8> rows;
            for (const STri& t : tris) {
                for (const SVert& v : t) {
                    VKey key { v.position, v.normal, v.uv };
                    if (rows.count(key)) {
                        continue;
                    }
                    V3 p = transform(matrix, { Num(v.position[0]), Num(v.position[1]), Num(v.position[2]) });
                    V3 n = rotate(matrix, { Num(v.normal[0]), Num(v.normal[1]), Num(v.normal[2]) });
                    R8 r;
                    for (int c = 0; c < 3; c++) {
                        r[c] = clamp_int(round_num(p[c] / unit), -32768, 32767, mesh.name + " position");
                        r[3 + c] = clip(round_num(n[c] * I(NORMAL)), -127, 127);
                    }
                    r[6] = v.uv[0];
                    r[7] = v.uv[1];
                    rows[key] = r;
                }
            }
            std::set<R8> unique;
            for (const auto& [k, r] : rows) {
                unique.insert(r);
            }
            std::vector<R8> vertices(unique.begin(), unique.end());
            std::map<R8, int> ids;
            for (size_t i = 0; i < vertices.size(); i++) {
                ids[vertices[i]] = static_cast<int>(i);
            }
            std::vector<std::array<int, 3>> strip_in;
            for (const STri& t : tris) {
                std::array<int, 3> s;
                for (int j = 0; j < 3; j++) {
                    s[j] = ids[rows.at(VKey { t[j].position, t[j].normal, t[j].uv })];
                }
                strip_in.push_back(s);
            }
            Json vs = Json::array();
            for (const auto& [v, flag] : stripify(strip_in)) {
                const R8& r = vertices[static_cast<size_t>(v)];
                Json row = Json::array();
                for (int c = 0; c < 6; c++) {
                    row.push(r[c]);
                }
                row.push(flag);
                row.push(r[6]);
                row.push(r[7]);
                vs.push(row);
            }
            Json np = Json::object();
            np.set("material", part_material);
            np.set("unknown", part.at("unknown"));
            np.set("parent", part.at("parent"));
            np.set("vertices", vs);
            parts.push(np); // (kept when empty, its faces all moved to a new material's: the glTF names parts by index; packing leaves it out)
            continue;
        }
        using Word = std::array<long long, 7>;
        using Encoded = std::pair<std::vector<Word>, std::array<long long, 2>>;
        using EKey = std::tuple<std::array<double, 3>, std::array<double, 3>, std::array<long long, 2>, std::vector<std::pair<long long, double>>>;
        std::map<EKey, Encoded> encoded;
        auto ekey = [](const SVert& v) {
            auto items = v.influence;
            std::sort(items.begin(), items.end());
            return EKey { v.position, v.normal, v.uv, items };
        };
        for (const STri& t : tris) {
            for (const SVert& v : t) {
                EKey key = ekey(v);
                if (encoded.count(key)) {
                    continue;
                }
                auto pairs = v.influence;
                std::stable_sort(pairs.begin(), pairs.end(), [](const auto& a, const auto& b) { return -a.second < -b.second; });
                if (pairs.size() > kMaxInfluences) {
                    pairs.resize(kMaxInfluences);
                }
                std::vector<std::pair<long long, Num>> np;
                for (const auto& [b, w] : pairs) {
                    np.push_back({ b, Num(w) });
                }
                if (np.empty()) {
                    np.push_back({ 0, Num(1.0) });
                }
                PySum total_sum;
                for (const auto& [b, w] : np) {
                    total_sum.add(w);
                }
                Num total = total_sum.result();
                long long first = round_num(np[0].second / total * I(255));
                std::vector<std::pair<long long, long long>> groups;
                if (np.size() == 1 || first >= 255) {
                    groups = { { np[0].first, 0x100 } };
                }
                else if (np.size() == 2) {
                    groups = { { np[0].first, first }, { np[1].first, 255 - first } };
                }
                else { // three or four: 255 shared as the game shares it between two, the largest
                       // remainders rounded up (heaviest first on a tie); a bone left with none dropped
                    std::vector<long long> share(np.size());
                    std::vector<std::pair<double, size_t>> rest;
                    long long given = 0;
                    for (size_t k = 0; k < np.size(); k++) {
                        double exact = (np[k].second / total * I(255)).v;
                        share[k] = static_cast<long long>(std::floor(exact));
                        given += share[k];
                        rest.push_back({ exact - static_cast<double>(share[k]), k });
                    }
                    std::stable_sort(rest.begin(), rest.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
                    for (size_t k = 0; given < 255 && k < rest.size(); k++, given++) {
                        share[rest[k].second]++;
                    }
                    for (size_t k = 0; k < np.size(); k++) {
                        if (share[k] > 0) {
                            groups.push_back({ np[k].first, share[k] });
                        }
                    }
                    if (groups.size() == 1) {
                        groups[0].second = 0x100;
                    }
                }
                std::vector<Word> words;
                for (size_t k = 0; k < groups.size(); k++) {
                    auto [bone, weight] = groups[k];
                    M4 matrix = invert(folder.world(nodes.at(static_cast<size_t>(bone))));
                    V3 p = transform(matrix, { Num(v.position[0]), Num(v.position[1]), Num(v.position[2]) });
                    V3 n = rotate(matrix, { Num(v.normal[0]), Num(v.normal[1]), Num(v.normal[2]) });
                    Word w;
                    for (int c = 0; c < 3; c++) {
                        w[c] = clamp_int(round_num(p[c] / unit), -32768, 32767, mesh.name + " position");
                        w[4 + c] = clip(round_num(n[c] * I(NORMAL)), -127, 127);
                    }
                    w[3] = bone << 10 | weight | (k == groups.size() - 1 ? 0x200 : 0);
                    words.push_back(w);
                }
                encoded[key] = { words, v.uv };
            }
        }
        std::set<Encoded> unique;
        for (const auto& [k, e] : encoded) {
            unique.insert(e);
        }
        std::vector<Encoded> vertices(unique.begin(), unique.end());
        std::map<Encoded, int> ids;
        for (size_t i = 0; i < vertices.size(); i++) {
            ids[vertices[i]] = static_cast<int>(i);
        }
        std::vector<std::array<int, 3>> strip_in;
        for (const STri& t : tris) {
            strip_in.push_back({ ids[encoded.at(ekey(t[0]))], ids[encoded.at(ekey(t[1]))], ids[encoded.at(ekey(t[2]))] });
        }
        Json weights = Json::array(), uvs = Json::array();
        for (const auto& [v, flag] : stripify(strip_in)) {
            const Encoded& e = vertices[static_cast<size_t>(v)];
            for (const Word& w : e.first) {
                Json row = Json::array();
                for (long long c : w) {
                    row.push(c);
                }
                row.push(flag);
                weights.push(row);
            }
            Json uv = Json::array();
            uv.push(e.second[0]);
            uv.push(e.second[1]);
            uvs.push(uv);
        }
        Json np = Json::object();
        np.set("material", part_material);
        np.set("weights", weights);
        np.set("uvs", uvs);
        parts.push(np);
    }
    write_json(folder.directory / safe_relative(path), with_parts(original, parts), rewritten, path);
}

// ---- Animation tracks ----

using NV = std::vector<Num>;

struct Channel {
    std::vector<Num> times;
    std::vector<NV> values;
    std::string interpolation;
};

const std::map<std::string, double> MOTION_TOLERANCE = { { "translation", 2e-4 }, { "rotation", 1e-3 }, { "scale", 2e-4 } };

Num dot(const NV& a, const NV& b)
{
    PySum s;
    for (size_t i = 0; i < a.size() && i < b.size(); i++) {
        s.add(a[i] * b[i]);
    }
    return s.result();
}

NV unit_length(NV v)
{
    PySum s;
    for (Num c : v) {
        s.add(c * c);
    }
    Num length = nsqrt(s.result());
    if (length.v == 0) {
        length = I(1);
    }
    for (Num& c : v) {
        c = c / length;
    }
    return v;
}

NV slerp(const NV& a, NV b, Num t)
{
    Num d = dot(a, b);
    if (d < I(0)) {
        for (Num& c : b) {
            c = -c;
        }
        d = -d;
    }
    NV out;
    if (d > Num(0.9995)) {
        for (size_t i = 0; i < a.size(); i++) {
            out.push_back(a[i] + (b[i] - a[i]) * t);
        }
    }
    else {
        Num theta = Num(std::acos(d.v));
        Num st = Num(std::sin(theta.v));
        for (size_t i = 0; i < a.size(); i++) {
            out.push_back((Num(std::sin(((I(1) - t) * theta).v)) * a[i] + Num(std::sin((t * theta).v)) * b[i]) / st);
        }
    }
    return unit_length(out);
}

NV sample(const std::vector<Num>& times, const std::vector<NV>& values, const std::string& interpolation, Num time, bool nlerp = false)
{
    bool cubic = interpolation == "CUBICSPLINE";
    auto point = [&](size_t k) -> const NV& { return cubic ? values.at(3 * k + 1) : values.at(k); };
    size_t n = times.size();
    if (!(time > times[0]) || n == 1) {
        return point(0);
    }
    if (!(time < times[n - 1])) {
        return point(n - 1);
    }
    size_t k = 1;
    while (k < n && times[k] < time) {
        k++;
    }
    if (interpolation == "STEP") {
        return time < times[k] ? point(k - 1) : point(k);
    }
    Num span = times[k] - times[k - 1];
    Num t = (time - times[k - 1]) / span;
    const NV& p0 = point(k - 1);
    const NV& p1 = point(k);
    if (cubic) {
        Num t2 = t * t, t3 = t * t * t;
        const NV& out_tangent = values.at(3 * (k - 1) + 2);
        const NV& in_tangent = values.at(3 * k);
        NV value;
        for (size_t i = 0; i < p0.size(); i++) {
            value.push_back((I(2) * t3 - I(3) * t2 + I(1)) * p0[i] + (t3 - I(2) * t2 + t) * span * out_tangent[i] + (I(-2) * t3 + I(3) * t2) * p1[i]
                + (t3 - t2) * span * in_tangent[i]);
        }
        return value.size() == 4 ? unit_length(value) : value;
    }
    if (p0.size() == 4 && !nlerp) {
        return slerp(p0, p1, t);
    }
    NV value;
    for (size_t i = 0; i < p0.size(); i++) {
        value.push_back(p0[i] + (p1[i] - p0[i]) * t);
    }
    return value.size() == 4 ? unit_length(value) : value;
}

double motion_distance(const std::string& path, const NV& a, const NV& b)
{
    if (path == "rotation") {
        double d = std::fabs(dot(a, b).v);
        return 2 * std::acos(d < 1.0 ? d : 1.0);
    }
    double best = 0;
    bool first = true;
    for (size_t i = 0; i < a.size() && i < b.size(); i++) {
        double v = std::fabs((a[i] - b[i]).v);
        if (first || v > best) {
            best = v;
            first = false;
        }
    }
    return best;
}

M4 trs_matrix(const NV& translation, const NV& rotation, const NV& scale)
{
    M3 r = quaternion_matrix({ rotation[0], rotation[1], rotation[2], rotation[3] });
    M4 out;
    for (int i = 0; i < 3; i++) {
        out[i] = { r[i][0] * scale[0], r[i][1] * scale[1], r[i][2] * scale[2], translation[i] };
    }
    out[3] = { I(0), I(0), I(0), I(1) };
    return out;
}

std::pair<std::vector<Num>, std::vector<NV>> key_lists(const std::vector<Folder::Key>& keys)
{
    std::vector<Num> times;
    std::vector<NV> values;
    for (const auto& k : keys) {
        times.push_back(I(k.frame) / I(FPS));
        values.push_back(k.value);
    }
    return { times, values };
}

void restore_signs(std::map<std::pair<long long, std::string>, Channel>& actual, long long obj, const Folder::Channels& tracks)
{
    auto ri = actual.find({ obj, "rotation" });
    auto si = actual.find({ obj, "scale" });
    if (ri == actual.end() || si == actual.end() || ri->second.interpolation == "CUBICSPLINE" || si->second.interpolation == "CUBICSPLINE") {
        return;
    }
    const Channel rotation = ri->second, scale = si->second;
    auto [ref_times, ref_values] = key_lists(tracks.scale);
    std::vector<Num> times;
    {
        std::vector<Num> all = rotation.times;
        all.insert(all.end(), scale.times.begin(), scale.times.end());
        std::stable_sort(all.begin(), all.end(), [](Num a, Num b) { return a.v < b.v; });
        for (Num t : all) {
            if (times.empty() || times.back().v != t.v) {
                times.push_back(t);
            }
        }
    }
    std::vector<NV> rotations, scales;
    bool flipped = false;
    std::optional<NV> previous;
    for (Num time : times) {
        NV q = sample(rotation.times, rotation.values, rotation.interpolation, time);
        NV size = sample(scale.times, scale.values, scale.interpolation, time);
        NV want = sample(ref_times, ref_values, "LINEAR", time);
        std::vector<int> flips;
        int negatives = 0;
        for (size_t i = 0; i < want.size() && i < size.size(); i++) {
            int f = (want[i] < I(0)) != (size[i] < I(0)) ? -1 : 1;
            flips.push_back(f);
            negatives += f < 0;
        }
        if (negatives && negatives % 2 == 0) {
            for (size_t i = 0; i < size.size() && i < flips.size(); i++) {
                size[i] = size[i] * I(flips[i]);
            }
            M3 m = quaternion_matrix({ q[0], q[1], q[2], q[3] });
            M3 f;
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 3; c++) {
                    f[r][c] = m[r][c] * I(flips[static_cast<size_t>(c)]);
                }
            }
            auto qq = quaternion(f);
            q = NV(qq.begin(), qq.end());
            flipped = true;
        }
        if (previous && dot(q, *previous) < I(0)) {
            for (Num& c : q) {
                c = -c;
            }
        }
        previous = q;
        rotations.push_back(q);
        scales.push_back(size);
    }
    if (!flipped) {
        return;
    }
    Channel r2 { times, rotations, rotation.interpolation }, s2 { times, scales, scale.interpolation };
    std::vector<Num> checks = times;
    for (size_t i = 0; i + 1 < times.size(); i++) {
        checks.push_back((times[i] + times[i + 1]) / I(2));
    }
    NV zero = { I(0), I(0), I(0) };
    for (Num time : checks) {
        M4 before = trs_matrix(zero, sample(rotation.times, rotation.values, rotation.interpolation, time), sample(scale.times, scale.values, scale.interpolation, time));
        M4 after = trs_matrix(zero, sample(r2.times, r2.values, r2.interpolation, time), sample(s2.times, s2.values, s2.interpolation, time));
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 4; c++) {
                if (std::fabs((before[r][c] - after[r][c]).v) > MOTION_TOLERANCE.at("scale")) {
                    return;
                }
            }
        }
    }
    actual[{ obj, "rotation" }] = r2;
    actual[{ obj, "scale" }] = s2;
}

bool on_frame(Num t)
{
    double x = (t * I(FPS)).v;
    return std::fabs(x - std::nearbyint(x)) < 1e-3;
}

std::pair<std::vector<Num>, bool> check_times(long long anim_frames, const std::vector<Folder::Key>& keys, const Channel& channel)
{
    const auto& times = channel.times;
    bool all_on = std::all_of(times.begin(), times.end(), on_frame);
    bool uniform = false;
    if (times.size() > 2) {
        double lo = 0, hi = 0;
        for (size_t i = 0; i + 1 < times.size(); i++) {
            double s = (times[i + 1] - times[i]).v;
            if (i == 0 || s < lo) {
                lo = s;
            }
            if (i == 0 || s > hi) {
                hi = s;
            }
        }
        uniform = hi - lo < 1e-4;
    }
    if (channel.interpolation != "CUBICSPLINE" && (uniform || !all_on)) {
        return { times, true };
    }
    std::set<long long> frames;
    for (long long f = 0; f < anim_frames; f++) {
        frames.insert(f);
    }
    for (const auto& k : keys) {
        frames.insert(k.frame);
    }
    for (Num t : times) {
        frames.insert(pyround((t * I(FPS)).v));
    }
    std::vector<Num> all;
    for (long long f : frames) {
        all.push_back(I(f) / I(FPS));
    }
    all.insert(all.end(), times.begin(), times.end());
    std::stable_sort(all.begin(), all.end(), [](Num a, Num b) { return a.v < b.v; });
    std::vector<Num> out;
    for (Num t : all) {
        if (out.empty() || out.back().v != t.v) {
            out.push_back(t);
        }
    }
    return { out, false };
}

double ulp(double x)
{
    x = std::fabs(x);
    if (x == 0) {
        return std::numeric_limits<double>::denorm_min();
    }
    return std::nextafter(x, std::numeric_limits<double>::infinity()) - x;
}

double track_distance(const std::string& path, const Channel& expected, const Channel& channel, Num time, bool resampled)
{
    NV value = sample(channel.times, channel.values, channel.interpolation, time);
    if (!resampled) {
        return motion_distance(path, sample(expected.times, expected.values, expected.interpolation, time), value);
    }
    double step = ulp(time.v) * 536870912.0; // 2 ** 29: a float32 step at this time
    std::optional<double> best;
    for (bool n : path == "rotation" ? std::vector<bool> { false, true } : std::vector<bool> { false }) {
        double d = motion_distance(path, sample(expected.times, expected.values, expected.interpolation, time, n), value)
            - motion_distance(path, sample(expected.times, expected.values, expected.interpolation, Num(time.v - step), n),
                sample(expected.times, expected.values, expected.interpolation, Num(time.v + step), n));
        if (!best || d < *best) {
            best = d;
        }
    }
    return *best;
}

bool same_transform(const Folder::Channels& tracks, const std::vector<std::pair<std::string, Channel>>& changed, Num time)
{
    auto changed_of = [&](const std::string& path) -> const Channel* {
        for (const auto& [p, c] : changed) {
            if (p == path) {
                return &c;
            }
        }
        return nullptr;
    };
    auto value = [&](const std::string& path, bool use_changed) {
        const Channel* c = use_changed ? changed_of(path) : nullptr;
        if (c) {
            return sample(c->times, c->values, c->interpolation, time);
        }
        auto [times, values] = key_lists(tracks[path]);
        return sample(times, values, "LINEAR", time);
    };
    M4 expected = trs_matrix(value("translation", false), value("rotation", false), value("scale", false));
    M4 actual = trs_matrix(value("translation", true), value("rotation", true), value("scale", true));
    for (int r = 0; r < 3; r++) {
        if (std::fabs((expected[r][3] - actual[r][3]).v) > MOTION_TOLERANCE.at("translation")) {
            return false;
        }
    }
    if ((determinant(expected) * determinant(actual)).v < 0) {
        return false;
    }
    for (int c = 0; c < 3; c++) {
        NV e, a;
        for (int r = 0; r < 3; r++) {
            e.push_back(expected[r][c]);
            a.push_back(actual[r][c]);
        }
        Num ne = nsqrt(dot(e, e)), na = nsqrt(dot(a, a));
        if (std::fabs((ne - na).v) > MOTION_TOLERANCE.at("scale")) {
            return false;
        }
        if (ne.v > 1e-6 && na.v > 1e-6) {
            PySum s;
            for (int r = 0; r < 3; r++) {
                Num d = e[r] / ne - a[r] / na;
                s.add(d * d);
            }
            if (std::sqrt(s.result().v) > MOTION_TOLERANCE.at("rotation")) {
                return false;
            }
        }
    }
    return true;
}

// matrix_euler: Euler degrees (Rx Ry Rz) on the branch and turn nearest the reference.
NV matrix_euler(const M3& m, const NV& reference)
{
    double clamped = std::max(-1.0, std::min(1.0, m[0][2].v));
    Num y = Num(std::asin(clamped) * RAD_TO_DEG);
    Num x = Num(std::atan2((-m[1][2]).v, m[2][2].v) * RAD_TO_DEG);
    Num z = Num(std::atan2((-m[0][1]).v, m[0][0].v) * RAD_TO_DEG);
    auto near = [&](const NV& angles) {
        NV out;
        for (size_t i = 0; i < 3; i++) {
            out.push_back(angles[i] + I(360) * I(pyround(((reference[i] - angles[i]) / I(360)).v)));
        }
        return out;
    };
    NV a = near({ x, y, z }), b = near({ x + I(180), I(180) - y, z + I(180) });
    auto cost = [&](const NV& c) {
        PySum s;
        for (size_t i = 0; i < 3; i++) {
            s.add(nabs(c[i] - reference[i]));
        }
        return s.result().v;
    };
    return cost(b) < cost(a) ? b : a;
}

NV game_value(Folder& folder, long long obj, const std::string& path, const NV& value, const NV& reference)
{
    std::optional<long long> par = folder.parent(obj);
    bool flip_parent = par && folder.mirrored(*par);
    if (path == "translation") {
        V3 g = from_gltf(value[0], value[1], value[2]);
        Num x = g[0] / UNIT, y = g[1] / UNIT, z = g[2] / UNIT;
        return { flip_parent ? -x : x, y, z };
    }
    if (path == "scale") {
        Num x = value[0], y = value[2], z = value[1];
        return { flip_parent != folder.mirrored(obj) ? -x : x, y, z };
    }
    M3 matrix = conjugate(AXES_T, quaternion_matrix({ value[0], value[1], value[2], value[3] }));
    if (flip_parent) {
        matrix = conjugate(MIRROR3, matrix);
    }
    return matrix_euler(matrix, reference);
}

std::pair<std::string, Json> rebuilt_track(Folder& folder, long long obj, const std::string& path, const Channel& channel, const Json* original)
{
    bool frames_only = channel.interpolation == "LINEAR" && std::all_of(channel.times.begin(), channel.times.end(), on_frame);
    std::vector<std::pair<long long, NV>> keys;
    if (frames_only) {
        for (size_t i = 0; i < channel.times.size(); i++) {
            keys.push_back({ pyround((channel.times[i] * I(FPS)).v), channel.values[i] });
        }
    }
    else {
        long long first = pyround((channel.times.front() * I(FPS)).v), last = pyround((channel.times.back() * I(FPS)).v);
        for (long long frame = first; frame <= last; frame++) {
            keys.push_back({ frame, sample(channel.times, channel.values, channel.interpolation, I(frame) / I(FPS)) });
        }
    }
    std::string name = path == "translation" ? "position" : path;
    NV reference = { I(0), I(0), I(0) };
    if (original && original->is_array()) {
        reference.clear();
        for (const Json& c : original->items()) {
            reference.push_back(num(c));
        }
    }
    else if (original && original->is_object() && !original->members().empty()) {
        const Json& k0 = original->at("keys")[0];
        reference.clear();
        for (size_t i = 1; i < k0.size(); i++) {
            reference.push_back(num(k0[i]));
        }
    }
    Json out = Json::array();
    std::vector<std::vector<double>> values;
    for (const auto& [frame, value] : keys) {
        NV game = game_value(folder, obj, path, value, reference);
        reference = game;
        Json key = Json::array();
        key.push(frame);
        std::vector<double> v;
        for (Num c : game) {
            double f = f32(c.v);
            key.push(f);
            v.push_back(f);
        }
        values.push_back(v);
        out.push(key);
    }
    bool constant = std::all_of(values.begin(), values.end(), [&](const auto& v) { return v == values[0]; });
    if (constant) {
        Json list = Json::array();
        for (double f : values[0]) {
            list.push(f);
        }
        return { name, list };
    }
    Json track = Json::object();
    track.set("keys", out);
    return { name, track };
}

void import_animations(Folder& folder, const Doc& doc, std::vector<std::string>& rewritten)
{
    std::map<std::string, long long> nodes;
    for (const auto& [obj, label] : folder.node_names()) {
        nodes[label] = obj;
    }
    std::vector<std::pair<std::string, fs::path>> paths;
    for (const fs::path& p : folder.animations) {
        if (p.extension() != ".json") {
            continue;
        }
        std::string stem = p.stem().u8string();
        auto slot = std::find_if(paths.begin(), paths.end(), [&](const auto& e) { return e.first == stem; });
        if (slot != paths.end()) {
            slot->second = p;
        }
        else {
            paths.push_back({ stem, p });
        }
    }
    const Json* animations = doc.gltf.find("animations");
    if (!animations) {
        return;
    }
    for (const Json& entry : animations->items()) {
        std::string label = entry.has("name") ? entry.at("name").str() : "";
        std::optional<size_t> which;
        for (size_t i = 0; i < paths.size(); i++) {
            if (paths[i].first == label) {
                which = i;
            }
        }
        if (!which) {
            for (size_t i = 0; i < paths.size(); i++) {
                if (label.rfind(paths[i].first, 0) == 0 && (!which || paths[i].first.size() > paths[*which].first.size())) {
                    which = i;
                }
            }
        }
        if (!which) {
            continue;
        }
        const fs::path& anim_path = paths[*which].second;
        Json anim = parse(read_text(anim_path));
        auto controllers = folder.tracks(anim);
        std::map<std::pair<long long, std::string>, Channel> actual;
        for (const Json& channel : entry.at("channels").items()) {
            const Json& target = channel.at("target");
            const Json* tp = target.find("path");
            if (!tp || !MOTION_TOLERANCE.count(tp->str()) || !target.has("node")) {
                continue;
            }
            const Json& node = doc.gltf.at("nodes")[static_cast<size_t>(target.at("node").as_int())];
            auto obj = nodes.find(strip_suffix(node.has("name") ? node.at("name").str() : ""));
            if (obj == nodes.end()) {
                continue;
            }
            const Json& sampler = entry.at("samplers")[static_cast<size_t>(channel.at("sampler").as_int())];
            Channel c;
            for (const auto& v : read_accessor(doc, sampler.at("input").as_int())) {
                Num x = v[0] * I(FPS);
                c.times.push_back(std::fabs(x.v - std::nearbyint(x.v)) < 1e-3 ? I(pyround(x.v)) / I(FPS) : v[0]);
            }
            c.values = read_accessor(doc, sampler.at("output").as_int());
            c.interpolation = sampler.has("interpolation") ? sampler.at("interpolation").str() : "LINEAR";
            actual[{ obj->second, tp->str() }] = c;
        }
        for (const auto& [obj, tracks] : controllers) {
            restore_signs(actual, obj, tracks);
        }
        std::vector<std::pair<std::string, std::pair<long long, std::vector<std::pair<std::string, Channel>>>>> edits;
        long long anim_frames = anim.at("frames").as_int();
        for (const auto& [obj, tracks] : controllers) {
            for (const char* path : { "translation", "rotation", "scale" }) {
                auto ch = actual.find({ obj, path });
                if (ch == actual.end()) {
                    continue;
                }
                const auto& keys = tracks[path];
                auto [et, ev] = key_lists(keys);
                Channel expected { et, ev, "LINEAR" };
                auto [checked, resampled] = check_times(anim_frames, keys, ch->second);
                bool moved = false;
                for (Num t : checked) {
                    if (track_distance(path, expected, ch->second, t, resampled) > MOTION_TOLERANCE.at(path)) {
                        moved = true;
                        break;
                    }
                }
                if (!moved) {
                    continue;
                }
                std::string name = folder.name(obj);
                auto e = std::find_if(edits.begin(), edits.end(), [&](const auto& x) { return x.first == name; });
                if (e == edits.end()) {
                    edits.push_back({ name, { obj, {} } });
                    e = edits.end() - 1;
                }
                auto& changed = e->second.second;
                auto c = std::find_if(changed.begin(), changed.end(), [&](const auto& x) { return x.first == path; });
                if (c != changed.end()) {
                    c->second = ch->second;
                }
                else {
                    changed.push_back({ path, ch->second });
                }
            }
        }
        for (size_t i = 0; i < edits.size();) {
            long long obj = edits[i].second.first;
            const auto& changed = edits[i].second.second;
            const Folder::Channels* tracks = nullptr;
            for (const auto& [o, t] : controllers) {
                if (o == obj) {
                    tracks = &t;
                    break;
                }
            }
            std::vector<Num> checked;
            for (const auto& [path, channel] : changed) {
                for (Num t : check_times(anim_frames, (*tracks)[path], channel).first) {
                    checked.push_back(t);
                }
            }
            std::stable_sort(checked.begin(), checked.end(), [](Num a, Num b) { return a.v < b.v; });
            bool all_same = true;
            for (size_t k = 0; k < checked.size() && all_same; k++) {
                if (k && checked[k].v == checked[k - 1].v) {
                    continue;
                }
                all_same = same_transform(*tracks, changed, checked[k]);
            }
            if (all_same) {
                edits.erase(edits.begin() + static_cast<std::ptrdiff_t>(i));
            }
            else {
                i++;
            }
        }
        if (edits.empty()) {
            continue;
        }
        Json* anim_chunks = anim.find("chunks");
        if (!anim_chunks) {
            throw std::runtime_error(anim_path.u8string() + ": no chunks");
        }
        for (Json& chunk : anim_chunks->items()) {
            const Json* t = chunk.find("type");
            if (!t || !t->is_string() || t->str() != "Controller") {
                continue;
            }
            std::string name = folder.name(chunk.at("object").as_int());
            auto e = std::find_if(edits.begin(), edits.end(), [&](const auto& x) { return x.first == name; });
            if (e == edits.end()) {
                continue;
            }
            long long obj = e->second.first;
            for (const auto& [path, channel] : e->second.second) {
                std::string track_name = path == "translation" ? "position" : path;
                Json* tracks_json = chunk.find("tracks");
                if (!tracks_json) {
                    throw std::runtime_error(anim_path.u8string() + ": a controller without tracks");
                }
                auto [n, track] = rebuilt_track(folder, obj, path, channel, tracks_json->find(track_name));
                if (track.is_object()) {
                    long long last = track.at("keys")[track.at("keys").size() - 1][0].as_int();
                    anim.set("frames", std::max<long long>(anim.at("frames").as_int(), last + 1));
                }
                tracks_json->set(n, track);
            }
        }
        std::string record = fs::relative(anim_path, folder.directory).generic_u8string();
        write_json(anim_path, anim, rewritten, record);
    }
}

Bytes base64_decode(const std::string& s)
{
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') {
            return c - 'A';
        }
        if (c >= 'a' && c <= 'z') {
            return c - 'a' + 26;
        }
        if (c >= '0' && c <= '9') {
            return c - '0' + 52;
        }
        return c == '+' ? 62 : c == '/' ? 63 : -1;
    };
    Bytes out;
    uint32_t acc = 0;
    int bits = 0;
    for (char c : s) {
        int v = value(c);
        if (v < 0) {
            continue;
        }
        acc = acc << 6 | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>(acc >> bits));
        }
    }
    return out;
}

} // namespace

int gltf_export(const fs::path& directory)
{
    ps2::HostAllocScope host_alloc;
    Folder folder(directory);
    Writer writer(folder);
    writer.objects();
    std::map<std::string, std::vector<std::string>> targets;
    for (const auto& [path, model] : folder.models) {
        if ((model.at("kind").as_int() & 0xFFFE) == 0x600) {
            if (auto base = folder.base_of(path)) {
                targets[*base].push_back(path);
            }
        }
    }
    int exported = 0;
    for (const auto& [path, model] : folder.models) {
        long long kind = model.at("kind").as_int() & 0xFFFE;
        std::string stem = stem_of(path);
        Json node = Json::object();
        node.set("name", stem);
        Json extras_node = Json::object();
        extras_node.set("model", path);
        node.set("extras", extras_node);
        std::optional<Json> mesh_extras;
        std::optional<long long> owner;
        Json primitives;
        if (kind == 0x0) {
            std::vector<std::string> shapes;
            if (auto t = targets.find(path); t != targets.end()) {
                shapes = t->second;
            }
            std::vector<const Json*> morphs;
            for (const std::string& s : shapes) {
                morphs.push_back(folder.model(s));
            }
            primitives = rigid_primitives(writer, model, morphs);
            auto o = folder.owners.find(model.at("model").as_int());
            owner = writer.place(node, o != folder.owners.end() ? std::optional<long long>(o->second) : std::nullopt);
            if (!shapes.empty() && !primitives.items().empty()) {
                Json names = Json::array(), stems = Json::array();
                for (const std::string& s : shapes) {
                    names.push(s);
                    stems.push(stem_of(s));
                }
                node.find("extras")->set("targets", names);
                Json e = Json::object();
                e.set("targetNames", stems);
                mesh_extras = e;
            }
        }
        else if (kind == 0x8) {
            primitives = shadow_primitives(writer, model);
            auto o = folder.shadow_owners.find(model.at("model").as_int());
            owner = writer.place(node, o != folder.shadow_owners.end() ? std::optional<long long>(o->second) : std::nullopt);
        }
        else if (kind == 0x4 && !folder.clump(model).empty()) {
            primitives = skinned_primitives(writer, model);
            if (!primitives.items().empty()) {
                node.set("skin", static_cast<long long>(writer.skin(folder.clump(model))));
            }
        }
        else {
            continue;
        }
        if (primitives.items().empty()) {
            continue;
        }
        Json mesh = Json::object();
        mesh.set("name", stem);
        mesh.set("primitives", primitives);
        if (mesh_extras) {
            mesh.set("extras", *mesh_extras);
        }
        writer.add(mesh, node, owner);
        exported++;
    }
    writer.animations();
    std::string name = directory.filename().u8string();
    size_t dot = name.rfind('.');
    if (dot != std::string::npos) {
        name = name.substr(0, dot);
    }
    writer.save(directory / "blender", name);
    return exported;
}

// ---- New materials from Blender ----
//
// A glTF material that doesn't name one of the file's (m<id>_...) but has an image texture (its
// base colour's, a PNG) becomes a CCS material of its own: the image as an 8-bit indexed texture
// (sides powers of two up to 256, at most 256 colours), its palette and a material using them,
// named after the glTF material (MAT_/TEX_/CLT_<name>) and made again from the image each time
// (the same name keeps its ids). The texture and palette each get pages of the texture area
// (x 768 on, pages 384-511) the file's own don't use: a file's textures are uploaded together
// before it's drawn (ccBltGrp), so only they must not overlap.

namespace {

struct IndexedImage {
    int w = 0, h = 0;
    std::vector<uint8_t> indices;
    std::vector<std::array<uint8_t, 4>> palette; // in index order
};

int floor_pow2(int v, int cap)
{
    int p = 8;
    while (p * 2 <= std::min(v, cap)) {
        p *= 2;
    }
    return p;
}

// RGBA (w x h) resampled to tw x th: the average of the source pixels each covers (nearest when
// growing).
std::vector<uint8_t> resample(const std::vector<uint8_t>& rgba, int w, int h, int tw, int th)
{
    std::vector<uint8_t> out(static_cast<size_t>(tw) * th * 4);
    for (int y = 0; y < th; y++) {
        int y0 = y * h / th, y1 = std::max(y0 + 1, (y + 1) * h / th);
        for (int x = 0; x < tw; x++) {
            int x0 = x * w / tw, x1 = std::max(x0 + 1, (x + 1) * w / tw);
            double sum[4] = { 0, 0, 0, 0 };
            int n = 0;
            for (int sy = y0; sy < y1 && sy < h; sy++) {
                for (int sx = x0; sx < x1 && sx < w; sx++) {
                    const uint8_t* px = &rgba[(static_cast<size_t>(sy) * w + sx) * 4];
                    for (int c = 0; c < 4; c++) {
                        sum[c] += px[c];
                    }
                    n++;
                }
            }
            for (int c = 0; c < 4; c++) {
                out[(static_cast<size_t>(y) * tw + x) * 4 + c] = static_cast<uint8_t>(n ? sum[c] / n + 0.5 : 0);
            }
        }
    }
    return out;
}

// At most 256 colours: the image's own when it has no more, else a median cut.
IndexedImage quantize(const std::vector<uint8_t>& rgba, int w, int h)
{
    IndexedImage img;
    img.w = w;
    img.h = h;
    size_t n = static_cast<size_t>(w) * h;
    auto colour = [&](size_t i) { return std::array<uint8_t, 4> { rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2], rgba[i * 4 + 3] }; };
    std::map<std::array<uint8_t, 4>, int> unique;
    for (size_t i = 0; i < n && unique.size() <= 256; i++) {
        unique.emplace(colour(i), 0);
    }
    if (unique.size() <= 256) {
        for (auto& [c, index] : unique) {
            index = static_cast<int>(img.palette.size());
            img.palette.push_back(c);
        }
        for (size_t i = 0; i < n; i++) {
            img.indices.push_back(static_cast<uint8_t>(unique.at(colour(i))));
        }
        return img;
    }
    std::vector<std::vector<uint32_t>> boxes(1);
    for (size_t i = 0; i < n; i++) {
        boxes[0].push_back(static_cast<uint32_t>(i));
    }
    while (boxes.size() < 256) {
        size_t best = 0;
        int best_range = -1, best_channel = 0;
        for (size_t b = 0; b < boxes.size(); b++) {
            if (boxes[b].size() < 2) {
                continue;
            }
            for (int c = 0; c < 4; c++) {
                int lo = 255, hi = 0;
                for (uint32_t i : boxes[b]) {
                    lo = std::min<int>(lo, rgba[i * 4u + c]);
                    hi = std::max<int>(hi, rgba[i * 4u + c]);
                }
                if (hi - lo > best_range) {
                    best_range = hi - lo;
                    best = b;
                    best_channel = c;
                }
            }
        }
        if (best_range <= 0) {
            break;
        }
        std::vector<uint32_t>& box = boxes[best];
        size_t mid = box.size() / 2;
        std::nth_element(box.begin(), box.begin() + static_cast<std::ptrdiff_t>(mid), box.end(),
            [&](uint32_t a, uint32_t b) { return rgba[a * 4u + best_channel] < rgba[b * 4u + best_channel]; });
        std::vector<uint32_t> upper(box.begin() + static_cast<std::ptrdiff_t>(mid), box.end());
        box.resize(mid);
        boxes.push_back(std::move(upper));
    }
    for (const auto& box : boxes) {
        double sum[4] = { 0, 0, 0, 0 };
        for (uint32_t i : box) {
            for (int c = 0; c < 4; c++) {
                sum[c] += rgba[i * 4u + c];
            }
        }
        std::array<uint8_t, 4> c;
        for (int k = 0; k < 4; k++) {
            c[k] = static_cast<uint8_t>(box.empty() ? 0 : sum[k] / box.size() + 0.5);
        }
        img.palette.push_back(c);
    }
    std::map<std::array<uint8_t, 4>, uint8_t> nearest;
    for (size_t i = 0; i < n; i++) {
        std::array<uint8_t, 4> c = colour(i);
        auto hit = nearest.find(c);
        if (hit == nearest.end()) {
            long best = std::numeric_limits<long>::max();
            uint8_t at = 0;
            for (size_t k = 0; k < img.palette.size(); k++) {
                long d = 0;
                for (int ch = 0; ch < 4; ch++) {
                    long e = static_cast<long>(c[ch]) - img.palette[k][ch];
                    d += e * e;
                }
                if (d < best) {
                    best = d;
                    at = static_cast<uint8_t>(k);
                }
            }
            hit = nearest.emplace(c, at).first;
        }
        img.indices.push_back(hit->second);
    }
    return img;
}

// The image a glTF material's base colour uses, as PNG bytes (a file beside the .gltf, a data URI or
// a buffer view), or empty when it has none.
Bytes material_image(const Doc& doc, const fs::path& gltf_dir, const Json& material)
{
    const Json* pbr = material.find("pbrMetallicRoughness");
    const Json* base = pbr ? pbr->find("baseColorTexture") : nullptr;
    if (!base || !doc.gltf.has("textures")) {
        return {};
    }
    const Json& texture = doc.gltf.at("textures")[static_cast<size_t>(base->at("index").as_int())];
    if (!texture.has("source")) {
        return {};
    }
    const Json& image = doc.gltf.at("images")[static_cast<size_t>(texture.at("source").as_int())];
    if (const Json* uri = image.find("uri")) {
        const std::string& u = uri->str();
        if (u.rfind("data:", 0) == 0) {
            return base64_decode(u.substr(u.find(',') + 1));
        }
        std::string decoded; // (Blender writes spaces and the like %-escaped)
        for (size_t i = 0; i < u.size(); i++) {
            if (u[i] == '%' && i + 2 < u.size() && std::isxdigit(static_cast<unsigned char>(u[i + 1])) && std::isxdigit(static_cast<unsigned char>(u[i + 2]))) {
                decoded += static_cast<char>(std::stoi(u.substr(i + 1, 2), nullptr, 16));
                i += 2;
            }
            else {
                decoded += u[i];
            }
        }
        std::string data = read_text(gltf_dir / safe_relative(decoded));
        return Bytes(data.begin(), data.end());
    }
    const Json& view = doc.gltf.at("bufferViews")[static_cast<size_t>(image.at("bufferView").as_int())];
    const Bytes& buffer = doc.buffers.at(static_cast<size_t>(view.at("buffer").as_int()));
    size_t offset = static_cast<size_t>(jint(view, "byteOffset", 0)), length = static_cast<size_t>(view.at("byteLength").as_int());
    if (offset + length > buffer.size()) {
        throw std::runtime_error("an image runs past its buffer's end");
    }
    return Bytes(buffer.begin() + static_cast<std::ptrdiff_t>(offset), buffer.begin() + static_cast<std::ptrdiff_t>(offset + length));
}

// A name for the CCS: letters, digits and _ (up to 20).
std::string chunk_label(const std::string& name)
{
    std::string out;
    for (char c : name) {
        if (out.size() >= 20) {
            break;
        }
        out += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    }
    return out.empty() ? "new" : out;
}


// The GS pages (8 KB) a texture or palette at x, y of `count` pages takes (sysframe.cpp:
// ccGetBuffAdrs: 32 pages a column of 64 pixels; gs_texture_pages for a texture's count).
std::pair<int, int> pages_of(long long x, long long y, int count)
{
    int first = static_cast<int>(y / 32 + x / 64 * 32);
    return { first, first + count };
}

void write_if_changed(const fs::path& path, const std::string& text)
{
    std::error_code ec;
    if (fs::exists(path, ec) && read_text(path) == text) {
        return;
    }
    write_text(path, text);
}

// A new material's image and what the plan gives it: the size and format of the game's copy and
// its places in GS memory.
struct NewTexture {
    std::string name;
    std::string label; // its name in the CCS (name_textures)
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    int tw = 0, th = 0;
    bool direct = false; // 32-bit colour, no palette
    std::pair<long long, long long> at { 0, 0 }, clut_at { 0, 0 };
    fs::path surface; // its surface map beside the glTF, if there is one
};

// Each texture's name in the CCS, no two alike: chunk_label cuts names short, so
// "imp_src_costume_main_head" and "..._body" came out the same and one was drawn with the other's
// image. The first keeps the plain label, so a file imported before keeps its names; a later one
// gets a number. Case doesn't tell them apart: the images are files, and Windows ignores it.
void name_textures(std::vector<NewTexture>& all)
{
    std::set<std::string> taken;
    auto take = [&](const std::string& label) {
        std::string lower = label;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return taken.insert(lower).second;
    };
    for (NewTexture& t : all) {
        const std::string plain = chunk_label(t.name);
        t.label = plain;
        for (int n = 2; !take(t.label); n++) {
            const std::string number = "_" + std::to_string(n);
            t.label = plain.substr(0, 20 - number.size()) + number;
        }
    }
}

// The larger image drawn in the game copy's place is its size times this (2 to 8; 1: none kept).
int hd_factor(const NewTexture& t, int tw, int th)
{
    return std::max(1, std::min({ 8, t.w / tw, t.h / th }));
}

// Sizes, formats and places for all of a file's new textures together, in the pages (448-511, a
// body's 512 KB: x 896 on) `used` leaves free. Each has its image's own sides (powers of two, 8 to
// 512; an image of powers of two larger than that keeps its shape), 8-bit with a palette. When they
// don't all fit, some are halved, both sides alike: those that keep the most of the images as
// drawn (hd_factor), then the largest copies, the first textures before the later ones. (Placed
// one by one, the first took what it liked and the last found no room, and a texture halved on
// one side only lost its large image.) Then 32-bit colour for an image of more than 256 colours
// that has no larger one to draw, where the room allows it. False: no room.
bool plan_textures(std::vector<NewTexture>& all, const std::set<int>& used)
{
    auto place = [](std::set<int>& taken, int count, std::pair<long long, long long>* at) {
        for (int p = 448; p + count <= 512; p++) {
            int q = p;
            while (q < p + count && !taken.count(q)) {
                q++;
            }
            if (q == p + count) {
                for (q = p; q < p + count; q++) {
                    taken.insert(q);
                }
                *at = { (p / 32) * 64, (p % 32) * 32 };
                return true;
            }
        }
        return false;
    };
    auto place_all = [&] {
        std::set<int> taken = used;
        for (NewTexture& t : all) {
            if (!place(taken, gs_texture_pages(t.direct ? 0x00 : 0x13, t.tw, t.th), &t.at) || (!t.direct && !place(taken, 1, &t.clut_at))) {
                return false;
            }
        }
        return true;
    };
    for (NewTexture& t : all) {
        auto power = [](int n) { return (n & (n - 1)) == 0; };
        int down = 1;
        while (power(t.w) && power(t.h) && std::max(t.w, t.h) / down > 512) {
            down *= 2;
        }
        t.tw = floor_pow2(std::max(8, t.w / down), 512);
        t.th = floor_pow2(std::max(8, t.h / down), 512);
        t.direct = false;
    }
    if (!place_all()) {
        struct Choice {
            double drawn = -1, copy = 0; // (drawn < 0: no such choice)
            std::vector<std::pair<int, int>> sizes;
        };
        int room = 0;
        for (int p = 448; p < 512; p++) {
            room += !used.count(p);
        }
        // The best choice for the textures so far in at most n pages, for each n.
        std::vector<Choice> best(static_cast<size_t>(room) + 1);
        for (Choice& c : best) {
            c.drawn = 0;
        }
        for (const NewTexture& t : all) {
            std::vector<Choice> next(best.size());
            for (int tw = t.tw, th = t.th;; tw = std::max(8, tw / 2), th = std::max(8, th / 2)) {
                int pages = gs_texture_pages(0x13, tw, th) + 1, f = hd_factor(t, tw, th);
                double copy = static_cast<double>(tw) * th, drawn = std::min(1.0, copy * f * f / (static_cast<double>(t.w) * t.h));
                for (size_t n = static_cast<size_t>(pages); n < best.size(); n++) {
                    const Choice& b = best[n - static_cast<size_t>(pages)];
                    Choice& c = next[n];
                    if (b.drawn < 0) {
                        continue;
                    }
                    double d = b.drawn + drawn, k = b.copy + copy;
                    bool better = c.drawn < 0 || d > c.drawn + 1e-9 || (d > c.drawn - 1e-9 && (k > c.copy || (k == c.copy && b.sizes > std::vector<std::pair<int, int>>(c.sizes.begin(), c.sizes.end() - 1))));
                    if (better) {
                        c.drawn = d;
                        c.copy = k;
                        c.sizes = b.sizes;
                        c.sizes.push_back({ tw, th });
                    }
                }
                if (tw == 8 && th == 8) {
                    break;
                }
            }
            best = std::move(next);
        }
        // (The free pages may lie apart: a choice that can't be placed gives way to a smaller one.)
        bool placed = false;
        for (size_t n = best.size(); n-- > 0 && !placed;) {
            if (best[n].drawn < 0) {
                break;
            }
            for (size_t i = 0; i < all.size(); i++) {
                std::tie(all[i].tw, all[i].th) = best[n].sizes[i];
            }
            placed = place_all();
        }
        if (!placed) {
            return false;
        }
    }
    for (NewTexture& t : all) {
        std::vector<uint8_t> pixels = t.tw == t.w && t.th == t.h ? t.rgba : resample(t.rgba, t.w, t.h, t.tw, t.th);
        std::set<std::array<uint8_t, 4>> distinct;
        for (size_t i = 0; i + 3 < pixels.size() && distinct.size() <= 256; i += 4) {
            distinct.insert({ pixels[i], pixels[i + 1], pixels[i + 2], pixels[i + 3] });
        }
        t.direct = distinct.size() > 256 && hd_factor(t, t.tw, t.th) < 2;
        if (t.direct && !place_all()) {
            t.direct = false;
        }
    }
    return place_all();
}

// The glTF materials of these files that need a CCS material of their own, made (or made again)
// in the folder's ccs.json and textures/: glTF material name -> CCS material id.
std::map<std::string, long long> new_materials(const fs::path& directory, const std::vector<std::pair<fs::path, Doc>>& docs)
{
    std::map<std::string, long long> made;
    fs::path manifest_path = directory / "ccs.json";
    std::string before = read_text(manifest_path);
    Json manifest = parse(before);
    Json& chunks = *manifest.find("chunks");
    auto find_index = [&]() -> Json* {
        for (Json& c : chunks.items()) {
            if (c.at("type").str() == "Index") {
                return &c;
            }
        }
        return nullptr;
    };
    Json* index = find_index();
    std::vector<NewTexture> all;
    std::set<std::string> seen;
    for (const auto& [gltf_path, doc] : docs) {
        const Json* materials = doc.gltf.find("materials");
        for (size_t m = 0; materials && m < materials->size(); m++) {
            const Json& material = (*materials)[m];
            std::string name = material.has("name") ? material.at("name").str() : "material" + std::to_string(m);
            if (material_name(name) || !seen.insert(name).second) {
                continue;
            }
            Bytes png = material_image(doc, gltf_path.parent_path(), material);
            if (png.empty()) {
                continue; // (an error later, if a model uses it: it names nothing)
            }
            if (!index) {
                throw std::runtime_error("ccs.json has no Index chunk for new material '" + name + "'");
            }
            NewTexture t;
            t.name = name;
            t.surface = gltf_path.parent_path() / fs::u8path(name + ".surface.png");
            std::string why;
            if (!png_rgba(png, &t.w, &t.h, &t.rgba, &why)) {
                throw std::runtime_error("material '" + name + "': its image isn't a PNG this reads (" + why + "); save textures as PNG");
            }
            all.push_back(std::move(t));
        }
    }
    if (all.empty()) {
        return made;
    }
    name_textures(all);
    // Pages: the file's other textures and palettes keep theirs.
    std::set<int> used;
    {
        std::set<std::string> ours;
        for (const NewTexture& t : all) {
            ours.insert("TEX_" + t.label);
            ours.insert("CLT_" + t.label);
        }
        const Json& objects = index->at("objects");
        auto is_ours = [&](long long id) {
            const Json& o = objects[static_cast<size_t>(id)];
            return ours.count(o.is_string() ? o.str() : o.at("name").str()) != 0;
        };
        for (const Json& c : chunks.items()) {
            const std::string& type = c.at("type").str();
            if ((type != "Texture" && type != "Clut") || !c.has("x") || is_ours(c.at(type == "Texture" ? "texture" : "clut").as_int())) {
                continue;
            }
            int count = 1; // (a palette: 256 colours at most, 1 KB)
            if (type == "Texture" && c.has("images")) {
                int iw = 0, ih = 0;
                std::vector<uint8_t> ignored;
                std::string data = read_text(directory / safe_relative(c.at("images")[0].at("image").str()));
                if (png_rgba(Bytes(data.begin(), data.end()), &iw, &ih, &ignored, nullptr)) {
                    count = gs_texture_pages(static_cast<int>(c.at("psm").as_int()), iw, ih);
                }
            }
            auto [a, b] = pages_of(c.at("x").as_int(), c.at("y").as_int(), count);
            for (int p = a; p < b; p++) {
                used.insert(p);
            }
        }
    }
    if (!plan_textures(all, used)) {
        throw std::runtime_error("no room in the texture area for the textures of its " + std::to_string(all.size()) + " new materials");
    }
    {
        for (const NewTexture& t : all) {
            const std::string& name = t.name;
            const int w = t.w, h = t.h, tw = t.tw, th = t.th;
            const bool direct = t.direct;
            const std::vector<uint8_t>& rgba = t.rgba;
            index = find_index(); // (the chunks put in for the one before moved it)
            const std::string& label = t.label;
            // Ids: the names' places in the index, added after the last when new.
            Json& objects = *index->find("objects");
            long long file = 0;
            auto id_of = [&](const std::string& n) -> long long {
                for (size_t i = 0; i < objects.size(); i++) {
                    const Json& o = objects[i];
                    std::string on = o.is_string() ? o.str() : o.at("name").str();
                    if (on == n) {
                        return static_cast<long long>(i);
                    }
                    if (!o.is_string() && on.rfind("TEX_", 0) == 0) {
                        file = o.at("file").as_int(); // (the file the textures come from)
                    }
                }
                return -1;
            };
            id_of("");
            auto add = [&](const std::string& n) {
                long long id = id_of(n);
                if (id >= 0) {
                    return id;
                }
                Json o = Json::object();
                o.set("name", n);
                o.set("file", file);
                objects.push(o);
                return static_cast<long long>(objects.size() - 1);
            };
            long long mat_id = add("MAT_" + label), tex_id = add("TEX_" + label), clut_id = id_of("CLT_" + label); // (made below for an 8-bit one)
            size_t last = 0; // (the last of the file's textures, palettes and materials)
            for (size_t i = 0; i < chunks.size(); i++) {
                const std::string& type = chunks[i].at("type").str();
                if (type == "Texture" || type == "Clut" || type == "Material") {
                    last = i;
                }
            }
            std::vector<uint8_t> pixels = tw == w && th == h ? rgba : resample(rgba, w, h, tw, th);
            size_t colours = 0;
            IndexedImage img;
            // The palette in index order, as the disc's are kept: entry i draws index i in the
            // game, as the unpacker shows them (no CSM1 reordering here).
            if (!direct) {
                img = quantize(pixels, tw, th);
                colours = img.palette.size();
                img.palette.resize(256, { 0, 0, 0, 0 });
            }
            if (!direct && clut_id < 0) {
                clut_id = add("CLT_" + label);
            }
            const auto [tx, ty] = t.at;
            const auto [cx, cy] = t.clut_at;
            fs::create_directories(directory / "textures");
            std::string image_rel = "textures/TEX_" + label + ".png";
            fs::path tmp = directory / "textures" / ("TEX_" + label + ".png.new");
            if (direct) {
                write_png_rgba(tmp, tw, th, pixels);
            }
            else {
                write_png_indexed(tmp, tw, th, img.indices, img.palette);
            }
            {
                std::string fresh = read_text(tmp);
                fs::path final_path = directory / safe_relative(image_rel);
                std::error_code ec;
                if (!fs::exists(final_path, ec) || read_text(final_path) != fresh) {
                    fs::rename(tmp, final_path, ec);
                }
                fs::remove(tmp, ec);
            }
            // The image at full size beside it, when the game's copy had to be smaller (GS memory):
            // the texture's replacement (ps2/tex_replace.cpp), drawn by the Vulkan renderer in its
            // place. Its side is the game's times a whole factor (2 to 8), as a pack's.
            std::string hd_rel;
            if (!direct) {
                int factor = hd_factor(t, tw, th);
                fs::path hd_path = directory / "textures" / ("TEX_" + label + ".hd.png");
                std::error_code ec;
                if (factor >= 2) {
                    int hw = tw * factor, hh = th * factor;
                    hd_rel = "textures/TEX_" + label + ".hd.png";
                    fs::path hd_tmp = directory / "textures" / ("TEX_" + label + ".hd.png.new");
                    write_png_rgba(hd_tmp, hw, hh, hw == w && hh == h ? rgba : resample(rgba, w, h, hw, hh));
                    if (!fs::exists(hd_path, ec) || read_text(hd_path) != read_text(hd_tmp)) {
                        fs::rename(hd_tmp, hd_path, ec);
                    }
                    fs::remove(hd_tmp, ec);
                }
                else {
                    fs::remove(hd_path, ec);
                }
                // Its surface map for toon shading (skin, hair, polish, relief), drawn with the
                // full-size image only.
                const fs::path surface_path = directory / "textures" / fs::u8path("TEX_" + label + ".surface.png");
                if (!hd_rel.empty() && fs::is_regular_file(t.surface, ec)) {
                    fs::copy_file(t.surface, surface_path, fs::copy_options::overwrite_existing, ec);
                }
                else {
                    fs::remove(surface_path, ec);
                }
            }
            // Its three chunks, after the file's other textures, palettes and materials.
            for (size_t i = chunks.size(); i-- > 0;) {
                const Json& c = chunks[i];
                const std::string& type = c.at("type").str();
                if ((type == "Texture" && c.at("texture").as_int() == tex_id) || (type == "Clut" && c.at("clut").as_int() == clut_id) ||
                    (type == "Material" && c.at("material").as_int() == mat_id)) {
                    chunks.items().erase(chunks.items().begin() + static_cast<std::ptrdiff_t>(i));
                    if (i <= last && last > 0) {
                        last--;
                    }
                }
            }
            Json clut = Json::object();
            clut.set("type", std::string("Clut"));
            clut.set("clut", clut_id);
            clut.set("blit", 0LL);
            clut.set("flag", 1LL);
            clut.set("cpsm", 0LL);
            clut.set("x", cx);
            clut.set("y", cy);
            Json tex = Json::object();
            tex.set("type", std::string("Texture"));
            tex.set("texture", tex_id);
            tex.set("clut", direct ? 0LL : clut_id); // (none for 32-bit colour: the game draws it so)
            tex.set("blit", 0LL);
            tex.set("flag", 1LL);
            tex.set("psm", direct ? 0x00LL : 0x13LL);
            tex.set("aref", 112LL);
            tex.set("x", tx);
            tex.set("y", ty);
            Json images = Json::array();
            Json level = Json::object();
            level.set("image", image_rel);
            images.push(level);
            tex.set("images", images);
            if (!hd_rel.empty()) {
                tex.set("hd", hd_rel);
            }
            Json mat = Json::object();
            mat.set("type", std::string("Material"));
            mat.set("material", mat_id);
            mat.set("texture", tex_id);
            mat.set("alpha", 1.0);
            mat.set("crop_u", 0LL);
            mat.set("crop_v", 0LL);
            mat.set("name", "MAT_" + label);
            auto& items = chunks.items();
            size_t at = std::min(last + 1, items.size());
            if (direct) {
                items.insert(items.begin() + static_cast<std::ptrdiff_t>(at), { tex, mat });
            }
            else {
                items.insert(items.begin() + static_cast<std::ptrdiff_t>(at), { clut, tex, mat });
            }
            made[name] = mat_id;
            std::string format = direct ? std::string("32-bit colour") : std::to_string(colours) + " colours";
            if (!hd_rel.empty()) {
                format += ", drawn at " + std::to_string(hd_factor(t, tw, th) * tw) + "x" + std::to_string(hd_factor(t, tw, th) * th) + " by the Vulkan renderer";
            }
            ps2_log("[blender] %s: material '%s' made from its image (%dx%d of %dx%d, %s): MAT_%s %lld, texture at %lld,%lld",
                directory.filename().u8string().c_str(), name.c_str(), tw, th, w, h, format.c_str(), label.c_str(), mat_id, tx, ty);
        }
    }
    std::string after = dumps(manifest);
    if (after != before) {
        write_if_changed(manifest_path, after);
    }
    return made;
}


// Bones Blender added: a skin's joints that aren't the clump's objects become objects of their own,
// each under its glTF parent (a bone of the clump, or another added one), named as in the glTF.
// ccs.json gains each one's name, its object chunk and its place at the clump's end; every
// animation of the file gains a name of its own for it (the file's animations bind to the
// clump's objects so: an external object per bone, linked to the clump's) and a controller: the
// glTF animation of that name's channels for it, or else its rest pose from the glTF, held. The
// game moves only the bones a motion names, so one no motion of another file names stays as the
// last motion of this file left it, following its parent. Returns the names added.
std::vector<std::string> new_bones(const fs::path& directory, const std::vector<std::pair<fs::path, Doc>>& docs)
{
    std::vector<std::string> added;
    fs::path manifest_path = directory / "ccs.json";
    std::string before = read_text(manifest_path);
    Json manifest = parse(before);
    Json& chunks = *manifest.find("chunks");
    Json* index = nullptr;
    Json* clump = nullptr;
    int clumps = 0;
    std::map<std::string, long long> objects; // the clump's objects by name
    std::map<long long, std::string> object_names;
    size_t last_obj = 0;
    for (size_t i = 0; i < chunks.size(); i++) {
        Json& c = chunks[i];
        const std::string& type = c.at("type").str();
        if (type == "Index") {
            index = &c;
        }
        else if (type == "Clump") {
            clump = &c;
            clumps++;
        }
        else if (type == "Obj") {
            last_obj = i;
        }
    }
    if (!index || clumps != 1) {
        return added; // (not a body: no skeleton to add to)
    }
    Json& names = *index->find("objects");
    auto name_of = [&](long long id) { const Json& o = names[static_cast<size_t>(id)]; return o.is_string() ? o.str() : o.at("name").str(); };
    auto file_of = [&](long long id) { const Json& o = names[static_cast<size_t>(id)]; return o.is_string() ? 0LL : o.at("file").as_int(); };
    for (const Json& n : clump->at("nodes").items()) {
        objects[name_of(n.as_int())] = n.as_int();
        object_names[n.as_int()] = name_of(n.as_int());
    }
    long long body_file = objects.empty() ? 0 : file_of(objects.begin()->second);
    // The joints to add, parents first, with their glTF node (for the rest pose and the channels).
    struct NewBone {
        std::string name, parent;
        const Doc* doc;
        size_t node;
        long long id = 0;
    };
    std::vector<NewBone> bones;
    for (const auto& [gltf_path, doc] : docs) {
        const Json* nodes = doc.gltf.find("nodes");
        const Json* skins = doc.gltf.find("skins");
        if (!nodes || !skins) {
            continue;
        }
        std::map<size_t, size_t> parent_node;
        for (size_t n = 0; n < nodes->size(); n++) {
            if (const Json* kids = (*nodes)[n].find("children")) {
                for (const Json& k : kids->items()) {
                    parent_node[static_cast<size_t>(k.as_int())] = n;
                }
            }
        }
        auto node_name = [&](size_t n) { const Json& node = (*nodes)[n]; return strip_suffix(node.has("name") ? node.at("name").str() : ""); };
        std::vector<size_t> pending;
        for (const Json& skin : skins->items()) {
            for (const Json& j : skin.at("joints").items()) {
                size_t n = static_cast<size_t>(j.as_int());
                std::string name = node_name(n);
                bool known = objects.count(name) || std::any_of(bones.begin(), bones.end(), [&](const NewBone& b) { return b.name == name; });
                if (!known && std::find(pending.begin(), pending.end(), n) == pending.end()) {
                    pending.push_back(n);
                }
            }
        }
        while (!pending.empty()) {
            bool progress = false;
            for (size_t k = 0; k < pending.size();) {
                size_t n = pending[k];
                std::string name = node_name(n);
                auto p = parent_node.find(n);
                if (p == parent_node.end()) {
                    throw std::runtime_error("bone '" + name + "': a new bone must be under one of the body's bones");
                }
                std::string parent = node_name(p->second);
                bool parent_new = std::any_of(bones.begin(), bones.end(), [&](const NewBone& b) { return b.name == parent; });
                if (!objects.count(parent) && !parent_new) {
                    if (std::find(pending.begin(), pending.end(), p->second) == pending.end()) {
                        throw std::runtime_error("bone '" + name + "': its parent '" + parent + "' is neither one of the body's bones nor a new one");
                    }
                    k++;
                    continue;
                }
                const Json& node = (*nodes)[n];
                if (node.has("matrix")) {
                    throw std::runtime_error("bone '" + name + "': its node has a matrix; export translation, rotation and scale");
                }
                if (const Json* sc = node.find("scale")) {
                    for (const Json& v : sc->items()) {
                        if (!(v.as_double() > 0.0)) {
                            throw std::runtime_error("bone '" + name + "': a new bone's scale must be positive");
                        }
                    }
                }
                if (name.empty() || name.size() >= 30) {
                    throw std::runtime_error("bone '" + name + "': a bone's name must be 1 to 29 characters");
                }
                for (char ch : name) {
                    if (static_cast<unsigned char>(ch) < 0x20 || static_cast<unsigned char>(ch) >= 0x7F) {
                        throw std::runtime_error("bone '" + name + "': a bone's name must be printable ASCII");
                    }
                }
                bones.push_back({ name, parent, &doc, n });
                pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(k));
                progress = true;
            }
            if (!progress) {
                throw std::runtime_error("new bones whose parents loop");
            }
        }
    }
    if (bones.empty()) {
        return added;
    }
    size_t total = clump->at("nodes").size() + bones.size();
    if (total > 64) {
        throw std::runtime_error("the skeleton would have " + std::to_string(total) + " bones; the game takes 64 at most");
    }
    // Names, object chunks and the clump's nodes.
    auto add_name = [&](const std::string& n, long long file) {
        Json o = Json::object();
        o.set("name", n);
        o.set("file", file);
        names.push(o);
        return static_cast<long long>(names.size() - 1);
    };
    std::vector<Json> obj_chunks;
    for (NewBone& b : bones) {
        b.id = add_name(b.name, body_file);
        objects[b.name] = b.id;
        object_names[b.id] = b.name;
        Json o = Json::object();
        o.set("type", std::string("Obj"));
        o.set("object", b.id);
        o.set("parent", objects.at(b.parent));
        o.set("model", 0LL);
        o.set("shadow", 0LL);
        o.set("name", b.name);
        obj_chunks.push_back(o);
        clump->find("nodes")->push(Json(b.id));
        added.push_back(b.name);
    }
    chunks.items().insert(chunks.items().begin() + static_cast<std::ptrdiff_t>(last_obj + 1), obj_chunks.begin(), obj_chunks.end());
    // Each animation's names: the external objects before its Anime chunk link its names to the
    // clump's objects; its new ones go after them, under its own name for the parent.
    std::map<std::string, std::map<std::string, long long>> anim_ids; // animation file -> bone -> its name there
    for (size_t i = 0; i < chunks.size(); i++) {
        if (chunks[i].at("type").str() != "Anime") {
            continue;
        }
        std::map<std::string, long long> local; // the clump's object's name -> the animation's
        long long file = -1;
        size_t last_ext = i;
        for (size_t k = i; k-- > 0;) {
            const Json& c = chunks[k];
            const std::string& type = c.at("type").str();
            if (type == "Anime") {
                break;
            }
            if (type != "ExtObj") {
                continue;
            }
            const Json& f = c.at("fields");
            auto linked = object_names.find(f.at("linked_object").as_int());
            if (linked != object_names.end()) {
                local[linked->second] = f.at("object").as_int();
                file = file_of(f.at("object").as_int());
            }
            if (last_ext == i) {
                last_ext = k; // (the last of them)
            }
        }
        if (file < 0) {
            continue; // (an animation of no clump object of this file's)
        }
        std::vector<Json> exts;
        for (const NewBone& b : bones) {
            long long id = add_name(b.name, file);
            local[b.name] = id;
            Json f = Json::object();
            f.set("object", id);
            f.set("parent", local.count(b.parent) ? local.at(b.parent) : 0LL);
            f.set("linked_object", b.id);
            Json e = Json::object();
            e.set("type", std::string("ExtObj"));
            e.set("fields", f);
            exts.push_back(e);
        }
        size_t at = last_ext == i ? i : last_ext + 1;
        chunks.items().insert(chunks.items().begin() + static_cast<std::ptrdiff_t>(at), exts.begin(), exts.end());
        i += exts.size();
        anim_ids[chunks[i].at("data").str()] = std::map<std::string, long long>();
        for (const NewBone& b : bones) {
            anim_ids[chunks[i].at("data").str()][b.name] = local.at(b.name);
        }
    }
    write_if_changed(manifest_path, dumps(manifest));
    // The controllers, values as the game's (through a folder that has the new objects).
    Folder folder(directory);
    for (const auto& [data, ids] : anim_ids) {
        fs::path anim_path = directory / safe_relative(data);
        Json anim = parse(read_text(anim_path));
        std::string stem = anim_path.stem().u8string();
        Json* anim_chunks = anim.find("chunks");
        size_t last_ctrl = 0;
        for (size_t k = 0; k < anim_chunks->size(); k++) {
            const Json* t = (*anim_chunks)[k].find("type");
            if (t && t->is_string() && t->str() == "Controller") {
                last_ctrl = k + 1;
            }
        }
        std::vector<Json> ctrls;
        for (const NewBone& b : bones) {
            long long obj = ids.at(b.name);
            const Json& node = b.doc->gltf.at("nodes")[b.node];
            // The glTF animation for this one (its name, or the longest name it starts with).
            const Json* entry = nullptr;
            if (const Json* animations = b.doc->gltf.find("animations")) {
                for (const Json& e : animations->items()) {
                    std::string label = e.has("name") ? e.at("name").str() : "";
                    if (label == stem || (!entry && label.rfind(stem, 0) == 0)) {
                        entry = &e;
                    }
                }
            }
            Json tracks = Json::object();
            for (const char* path : { "translation", "rotation", "scale" }) {
                Channel c;
                if (entry) {
                    for (const Json& channel : entry->at("channels").items()) {
                        const Json& target = channel.at("target");
                        if (!target.has("node") || static_cast<size_t>(target.at("node").as_int()) != b.node || !target.has("path") || target.at("path").str() != path) {
                            continue;
                        }
                        const Json& sampler = entry->at("samplers")[static_cast<size_t>(channel.at("sampler").as_int())];
                        for (const auto& v : read_accessor(*b.doc, sampler.at("input").as_int())) {
                            Num x = v[0] * I(FPS);
                            c.times.push_back(std::fabs(x.v - std::nearbyint(x.v)) < 1e-3 ? I(pyround(x.v)) / I(FPS) : v[0]);
                        }
                        for (const auto& v : read_accessor(*b.doc, sampler.at("output").as_int())) {
                            c.values.push_back(v);
                        }
                        c.interpolation = sampler.has("interpolation") ? sampler.at("interpolation").str() : "LINEAR";
                        if (c.interpolation == "CUBICSPLINE") {
                            throw std::runtime_error("bone '" + b.name + "': cubic-spline keys aren't read for a new bone; bake its motion");
                        }
                    }
                }
                if (c.times.empty()) { // (its rest pose, held)
                    NV v;
                    const Json* given = node.find(path);
                    std::vector<double> defaults = std::string(path) == "rotation" ? std::vector<double> { 0, 0, 0, 1 } : std::string(path) == "scale" ? std::vector<double> { 1, 1, 1 } : std::vector<double> { 0, 0, 0 };
                    for (size_t k = 0; k < defaults.size(); k++) {
                        v.push_back(given ? num((*given)[k]) : Num(defaults[k]));
                    }
                    if (std::string(path) == "scale" && std::all_of(v.begin(), v.end(), [](Num x) { return std::fabs(x.v - 1.0) < 1e-6; })) {
                        continue; // (1: what the game takes without a track)
                    }
                    c.times = { I(0) };
                    c.values = { v };
                    c.interpolation = "LINEAR";
                }
                auto [track_name, track] = rebuilt_track(folder, obj, path, c, nullptr);
                tracks.set(track_name, track);
                if (track.is_object()) {
                    long long last = track.at("keys")[track.at("keys").size() - 1][0].as_int();
                    anim.set("frames", std::max<long long>(anim.at("frames").as_int(), last + 1));
                }
            }
            Json ctrl = Json::object();
            ctrl.set("type", std::string("Controller"));
            ctrl.set("object", obj);
            ctrl.set("tracks", tracks);
            ctrls.push_back(ctrl);
        }
        anim_chunks->items().insert(anim_chunks->items().begin() + static_cast<std::ptrdiff_t>(last_ctrl), ctrls.begin(), ctrls.end());
        write_if_changed(anim_path, dumps(anim));
    }
    ps2_log("[blender] %s: %zu new bone(s) (%zu now), in %zu animation(s)", directory.filename().u8string().c_str(), bones.size(), total, anim_ids.size());
    return added;
}

} // namespace

std::vector<std::string> gltf_import(const fs::path& directory)
{
    ps2::HostAllocScope host_alloc;
    std::vector<fs::path> gltf_files;
    {
        std::error_code ec;
        for (auto it = fs::directory_iterator(directory / "blender", ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            if (it->path().extension() == ".gltf") {
                gltf_files.push_back(it->path());
            }
        }
        std::sort(gltf_files.begin(), gltf_files.end());
    }
    auto load_doc = [](const fs::path& gltf_path) {
        Doc doc;
        doc.gltf = parse(read_text(gltf_path));
        if (const Json* buffers = doc.gltf.find("buffers")) {
            for (const Json& buffer : buffers->items()) {
                const std::string& uri = buffer.at("uri").str();
                if (uri.rfind("data:", 0) == 0) {
                    doc.buffers.push_back(base64_decode(uri.substr(uri.find(',') + 1)));
                }
                else {
                    std::string data = read_text(gltf_path.parent_path() / safe_relative(uri));
                    doc.buffers.push_back(Bytes(data.begin(), data.end()));
                }
            }
        }
        return doc;
    };
    // Materials Blender added first (ccs.json gains them: the folder below reads it).
    std::map<std::string, long long> added;
    {
        std::vector<std::pair<fs::path, Doc>> docs;
        for (const fs::path& f : gltf_files) {
            docs.emplace_back(f, load_doc(f));
        }
        added = new_materials(directory, docs);
        new_bones(directory, docs);
    }
    Folder folder(directory);
    std::map<std::string, std::string> stems;
    for (const auto& [path, model] : folder.models) {
        stems[stem_of(path)] = path;
    }
    std::vector<std::string> changed;
    std::optional<std::map<std::string, M4>> rest;
    std::error_code ec;
    for (const fs::path& gltf_path : gltf_files) {
        fs::path basis = gltf_path;
        basis.replace_extension(".basis.json");
        if (fs::is_regular_file(basis, ec)) {
            folder.use_basis(basis);
        }
        Doc doc = load_doc(gltf_path);
        if (Json* materials = doc.gltf.find("materials")) { // (the ones made above, by their CCS names)
            for (Json& material : materials->items()) {
                auto made = material.has("name") ? added.find(material.at("name").str()) : added.end();
                if (made != added.end()) {
                    material.set("name", "m" + std::to_string(made->second) + "_" + made->first);
                }
            }
        }
        std::map<long long, long long> skins;
        if (const Json* nodes = doc.gltf.find("nodes")) {
            for (const Json& node : nodes->items()) {
                if (node.has("mesh") && node.has("skin")) {
                    skins[node.at("mesh").as_int()] = node.at("skin").as_int();
                }
            }
        }
        if (!rest) {
            rest = rest_worlds(folder);
        }
        const Json* meshes = doc.gltf.find("meshes");
        for (size_t mesh_index = 0; meshes && mesh_index < meshes->size(); mesh_index++) {
            Mesh mesh(doc, (*meshes)[mesh_index]);
            auto found = stems.find(mesh.name);
            if (found == stems.end()) {
                continue;
            }
            const std::string& path = found->second;
            const Json& model = *folder.model(path);
            long long kind = model.at("kind").as_int() & 0xFFFE;
            auto owner_of = [&](const std::map<long long, long long>& owners) {
                auto o = owners.find(model.at("model").as_int());
                return o != owners.end() ? std::optional<long long>(o->second) : std::nullopt;
            };
            if (kind == 0x0) {
                import_rigid(folder, path, mesh, changed, mesh_correction(folder, doc.gltf, mesh_index, owner_of(folder.owners)));
            }
            else if (kind == 0x8) {
                import_shadow(folder, path, mesh, changed, mesh_correction(folder, doc.gltf, mesh_index, owner_of(folder.shadow_owners)));
            }
            else if (kind == 0x4) {
                auto skin = skins.find(static_cast<long long>(mesh_index));
                if (skin == skins.end()) {
                    throw std::runtime_error(mesh.name + ": skinned model exported without its skin");
                }
                std::vector<std::string> joint_names;
                for (const Json& j : doc.gltf.at("skins")[static_cast<size_t>(skin->second)].at("joints").items()) {
                    const Json& node = doc.gltf.at("nodes")[static_cast<size_t>(j.as_int())];
                    joint_names.push_back(node.has("name") ? node.at("name").str() : "");
                }
                import_skinned(folder, path, mesh, joint_names, skin_matrices(doc, skin->second, *rest), changed);
            }
        }
        import_animations(folder, doc, changed);
    }
    return changed;
}

} // namespace assets
