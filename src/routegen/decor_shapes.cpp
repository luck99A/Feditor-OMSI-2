#include "routegen/decor_shapes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <tuple>

namespace omsi::routegen::decor {
namespace fs = std::filesystem;
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr const char* kFiles[kPictures] = {"f4_deco.bmp", "f4_lejos.bmp", "f4_copa.bmp", "f4_pasto.bmp", "f4_campo.bmp", "f4_barrio.bmp", "f4_arena.bmp", "f4_mar.bmp", "f4_tejas.bmp"};
constexpr const char* kNight = "f4_lejos_n.bmp";

V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
V3 crossed(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double long_of(V3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
V3 up(V3 p, double z) { return {p.x, p.y, p.z + z}; }
V3 aside(V3 p, V2d d, double k) { return {p.x + d.x * k, p.y + d.y * k, p.z}; }

struct Uv {
    double u, v;
};
void face(o3d::WritableMesh& m, const V3 (&p)[4], const Uv (&t)[4], int material) {
    V3 n = crossed(p[2] - p[0], p[3] - p[1]);
    const double l = long_of(n);
    if (l < 1e-9) return;
    n = n * (1 / l);
    const auto at = static_cast<std::uint32_t>(m.vertices.size());
    for (int i = 0; i < 4; ++i) {
        o3d::Vertex v{};
        v.position[0] = static_cast<float>(p[i].x), v.position[1] = static_cast<float>(p[i].y), v.position[2] = static_cast<float>(p[i].z);
        v.normal[0] = static_cast<float>(n.x), v.normal[1] = static_cast<float>(n.y), v.normal[2] = static_cast<float>(n.z);
        v.uv[0] = static_cast<float>(t[i].u), v.uv[1] = static_cast<float>(t[i].v);
        m.vertices.push_back(v);
    }
    const auto mt = static_cast<std::uint16_t>(material);
    if (long_of(p[1] - p[0]) > 1e-6 && long_of(p[2] - p[1]) > 1e-6) m.triangles.push_back({at, at + 1, at + 2, mt});
    if (long_of(p[3] - p[2]) > 1e-6 && long_of(p[0] - p[3]) > 1e-6) m.triangles.push_back({at, at + 2, at + 3, mt});
}

struct Picture8 {
    int w, h;
    std::vector<std::uint8_t> px; // bgr, from the top
    Picture8(int W, int H) : w(W), h(H), px(static_cast<std::size_t>(W * H * 3)) {}
    void set(int x, int y, double r, double g, double b) {
        auto* p = &px[static_cast<std::size_t>((y * w + x) * 3)];
        const auto c = [](double v) { return static_cast<std::uint8_t>((std::clamp)(v, 0.0, 255.0)); };
        p[0] = c(b), p[1] = c(g), p[2] = c(r);
    }
    bool save(const fs::path& f) const {
        std::ofstream o(f, std::ios::binary | std::ios::trunc);
        const int row = (w * 3 + 3) & ~3;
        std::uint8_t hd[54] = {'B', 'M'};
        const auto put = [&](int at, std::uint32_t v) {
            for (int i = 0; i < 4; ++i) hd[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
        };
        put(2, static_cast<std::uint32_t>(54 + row * h)), put(10, 54), put(14, 40), put(18, static_cast<std::uint32_t>(w)), put(22, static_cast<std::uint32_t>(h));
        hd[26] = 1, hd[28] = 24;
        put(34, static_cast<std::uint32_t>(row * h));
        o.write(reinterpret_cast<const char*>(hd), 54);
        std::vector<char> line(static_cast<std::size_t>(row), 0);
        for (int y = h - 1; y >= 0; --y) {
            std::copy_n(&px[static_cast<std::size_t>(y * w * 3)], w * 3, line.begin());
            o.write(line.data(), row);
        }
        return static_cast<bool>(o);
    }
};
double noise(int x, int y, int seed) { // -1..1
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u + static_cast<std::uint32_t>(seed) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<double>((h ^ (h >> 16)) & 0xffff) / 32767.5 - 1.0;
}
double soft(int x, int y, int step, int size, int seed) { // noise that repeats every `size`
    const int n = size / step, x0 = x / step, y0 = y / step;
    const double fx = static_cast<double>(x % step) / step, fy = static_cast<double>(y % step) / step;
    const auto q = [&](int a, int b) { return noise((x0 + a) % n, (y0 + b) % n, seed); };
    return (q(0, 0) * (1 - fx) + q(1, 0) * fx) * (1 - fy) + (q(0, 1) * (1 - fx) + q(1, 1) * fx) * fy;
}

constexpr double kColour[kPaints][3] = {{142, 148, 152}, {70, 76, 80}, {232, 232, 226}, {186, 40, 34}, {192, 74, 46}, {88, 116, 96}, {176, 173, 165}, {196, 184, 160},
                                        {142, 78, 60},   {104, 150, 132}, {226, 178, 40}, {104, 134, 152}, {122, 92, 64}, {52, 88, 140}, {206, 188, 148}, {34, 36, 38}};

bool pictures(const fs::path& dir) {
    static std::mutex mu;
    std::lock_guard<std::mutex> lk(mu);
    std::error_code ec;
    if (fs::exists(dir / kFiles[kTiles], ec) && fs::exists(dir / kNight, ec)) return true;
    fs::create_directories(dir, ec);
    Picture8 plain(32, 16 * kPaints);
    for (int y = 0; y < plain.h; ++y)
        for (int x = 0; x < plain.w; ++x) {
            const double* c = kColour[y / 16];
            const double n = noise(x, y, 1) * 5;
            plain.set(x, y, c[0] + n, c[1] + n, c[2] + n);
        }
    // windows: four kinds of wall side by side in rows of 64, each 8 windows by 4 storeys
    Picture8 day(256, 256), night(256, 256);
    constexpr double wall[4][3] = {{188, 176, 156}, {150, 92, 74}, {204, 204, 200}, {112, 128, 142}};
    for (int y = 0; y < 256; ++y)
        for (int x = 0; x < 256; ++x) {
            const int k = y / 64, wx = x % 32, wy = y % 16, cx = x / 32, cy = y / 16;
            const bool in = k == 3 ? wx > 1 && wy > 2 : wx > 9 && wx < 23 && wy > 3 && wy < 13;
            const double n = noise(x, y, 2) * 5, g = noise(cx, cy, 3) * 16, s = 0.5 + 0.5 * noise(cx, cy, 4);
            if (in) day.set(x, y, 62 + g, 74 + g, 86 + g);
            else day.set(x, y, wall[k][0] + n, wall[k][1] + n, wall[k][2] + n);
            if (in && s > 0.55) night.set(x, y, 250 * s, 206 * s, 130 * s);
            else night.set(x, y, 0, 0, 0);
        }
    const auto spread = [&](const char* name, int size, const double (&c)[3], double fine, double broad, int seed) {
        Picture8 p(size, size);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                const double n = noise(x, y, seed) * fine + (soft(x, y, 32, size, seed + 1) + 0.6 * soft(x, y, 16, size, seed + 2)) * broad;
                p.set(x, y, c[0] + n, c[1] + n, c[2] + n * 0.7);
            }
        return p.save(dir / name);
    };
    Picture8 crown(128, 128), tiles(64, 64), town(128, 128);
    for (int y = 0; y < 128; ++y)
        for (int x = 0; x < 128; ++x) {
            const double n = noise(x / 2, y / 2, 11) * 20 + soft(x, y, 8, 128, 12) * 26;
            crown.set(x, y, 64 + n, 88 + n, 44 + n * 0.7);
            const double t = noise(x, y, 14) * 7 + soft(x, y, 32, 128, 15) * 20;
            town.set(x, y, 124 + t, 130 + t, 104 + t);
        }
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const double n = noise(x / 4, y / 8, 21) * 12 - (y % 8 == 0 ? 26 : 0);
            if (x < 32) tiles.set(x, y, 150 + n, 82 + n, 62 + n);
            else tiles.set(x, y, 98 + n, 98 + n, 102 + n);
        }
    return plain.save(dir / kFiles[kPlain]) && day.save(dir / kFiles[kWindows]) && night.save(dir / kNight) && crown.save(dir / kFiles[kCrown]) && spread(kFiles[kGrass], 128, {104, 120, 70}, 7, 14, 5) &&
           spread(kFiles[kField], 128, {158, 148, 96}, 6, 16, 6) && town.save(dir / kFiles[kTown]) && spread(kFiles[kBeach], 64, {212, 194, 154}, 6, 8, 7) &&
           spread(kFiles[kSea], 128, {44, 72, 88}, 3, 8, 8) && tiles.save(dir / kFiles[kTiles]);
}

double v_of(Paint p) { return (static_cast<double>(p) + 0.5) / static_cast<double>(kPaints); }
unsigned mixed(unsigned s) {
    s = (s ^ (s >> 15)) * 2246822519u;
    s = (s ^ (s >> 13)) * 3266489917u;
    return s ^ (s >> 16);
}
double part_of(unsigned s, int i) { return static_cast<double>(mixed(s + static_cast<unsigned>(i) * 7919u) % 1000u) / 1000.0; }

} // namespace

void begin(o3d::WritableMesh& m) {
    if (!m.materials.empty()) return;
    for (const char* f : kFiles) {
        o3d::Material mt{};
        for (float& d : mt.fixed.diffuse) d = 1.f;
        mt.fixed.power = 5.f;
        mt.texture = f;
        m.materials.push_back(mt);
    }
}

void quad(o3d::WritableMesh& m, V3 a, V3 b, V3 c, V3 d, Paint paint) {
    const double v = v_of(paint), w = 0.3 / static_cast<double>(kPaints), l = long_of(b - a) * 0.2;
    face(m, {a, b, c, d}, {{0, v + w}, {l, v + w}, {l, v - w}, {0, v - w}}, kPlain);
}

void bar(o3d::WritableMesh& m, V3 a, V3 b, double wide, Paint paint) {
    const V3 d = b - a;
    const double l = long_of(d);
    if (l < 1e-6) return;
    const double flat = std::sqrt(d.x * d.x + d.y * d.y);
    const V3 u = flat > 1e-3 * l ? V3{-d.y / flat, d.x / flat, 0} : V3{0, 1, 0};
    const V3 w = crossed(d * (1 / l), u);
    const double r = wide * 0.5;
    const V3 c[4] = {(u + w) * -r, (u - w) * r, (u + w) * r, (u - w) * -r};
    for (int i = 0; i < 4; ++i) {
        const V3 p = c[i], q = c[(i + 1) % 4];
        quad(m, a + p, a + q, b + q, b + p, paint);
    }
}

void block(o3d::WritableMesh& m, V3 c, V2d d, double hl, double hw, double z1, Paint paint) {
    const V2d n{-d.y, d.x};
    const auto at = [&](int a, int b, double z) { return V3{c.x + d.x * hl * a + n.x * hw * b, c.y + d.y * hl * a + n.y * hw * b, z}; };
    constexpr int k[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (int i = 0; i < 4; ++i) {
        const int *p = k[i], *q = k[(i + 1) % 4];
        quad(m, at(p[0], p[1], c.z), at(q[0], q[1], c.z), at(q[0], q[1], z1), at(p[0], p[1], z1), paint);
    }
    quad(m, at(-1, -1, z1), at(1, -1, z1), at(1, 1, z1), at(-1, 1, z1), paint);
    if (c.z > 0.5 || z1 < c.z + 3) quad(m, at(-1, 1, c.z), at(1, 1, c.z), at(1, -1, c.z), at(-1, -1, c.z), paint);
}

void round(o3d::WritableMesh& m, V3 c, double r0, double r1, double z1, int sides, Paint paint, bool lid) {
    const auto at = [&](int i, double r, double z) {
        const double a = 2 * kPi * i / sides;
        return V3{c.x + std::cos(a) * r, c.y + std::sin(a) * r, z};
    };
    for (int i = 0; i < sides; ++i) {
        quad(m, at(i, r0, c.z), at(i + 1, r0, c.z), at(i + 1, r1, z1), at(i, r1, z1), paint);
        if (lid && r1 > 0.05) quad(m, {c.x, c.y, z1}, at(i, r1, z1), at(i + 1, r1, z1), {c.x, c.y, z1}, paint);
    }
}

void ground(o3d::WritableMesh& m, V3 a, V3 b, V3 c, V3 d, Picture what) {
    const auto t = [](V3 p) { return Uv{p.x / 40, p.y / 40}; };
    face(m, {a, b, c, d}, {t(a), t(b), t(c), t(d)}, what);
}

void house(o3d::WritableMesh& m, V3 c, V2d d, double hl, double hw, double high, bool pitched, unsigned seed) {
    const V2d n{-d.y, d.x};
    const auto at = [&](double a, double b, double z) { return V3{c.x + d.x * hl * a + n.x * hw * b, c.y + d.y * hl * a + n.y * hw * b, c.z + z}; };
    const int kind = high > 24 ? static_cast<int>(mixed(seed) % 4) : static_cast<int>(mixed(seed) % 3);
    const double u0 = (mixed(seed + 5) % 8) / 8.0, storeys = (std::max)(1.0, std::round(high / 3.1));
    constexpr double k[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (int i = 0; i < 4; ++i) {
        const double *p = k[i], *q = k[(i + 1) % 4], l = (i % 2 ? hw : hl) * 2, u1 = u0 + (std::max)(1.0, std::round(l / 4.0)) / 8;
        for (double s = 0; s < storeys; s += 4) { // (its kind of wall is four storeys of the picture)
            const double e = (std::min)(storeys, s + 4), v1 = (kind + 1) * 0.25, v0 = v1 - (e - s) / 16;
            const double z0 = s == 0 ? -3 : high * s / storeys, z1 = high * e / storeys;
            face(m, {at(p[0], p[1], z0), at(q[0], q[1], z0), at(q[0], q[1], z1), at(p[0], p[1], z1)}, {{u0, v1 - 0.002}, {u1, v1 - 0.002}, {u1, v0}, {u0, v0}}, kWindows);
        }
    }
    const double su = mixed(seed + 9) % 3 ? 0.02 : 0.52;
    const auto roof = [&](V3 a, V3 b, V3 e, V3 f) { face(m, {a, b, e, f}, {{su, 1}, {su + 0.46, 1}, {su + 0.46, 0}, {su, 0}}, kTiles); };
    if (!pitched) {
        quad(m, at(-1, -1, high), at(1, -1, high), at(1, 1, high), at(-1, 1, high), kConcrete);
        return;
    }
    const double z = high + (std::min)(hw * 0.8, 6.0), in = (std::max)(0.0, 1 - hw / hl * 0.8);
    roof(at(-1.03, -1.06, high), at(1.03, -1.06, high), at(in, 0, z), at(-in, 0, z));
    roof(at(1.03, 1.06, high), at(-1.03, 1.06, high), at(-in, 0, z), at(in, 0, z));
    roof(at(1.03, -1.06, high), at(1.03, 1.06, high), at(in, 0, z), at(in, 0, z));
    roof(at(-1.03, 1.06, high), at(-1.03, -1.06, high), at(-in, 0, z), at(-in, 0, z));
}

void wood(o3d::WritableMesh& m, V3 c, double r, double high, unsigned seed) {
    constexpr int n = 6;
    const double turn = part_of(seed, 0) * kPi, u = part_of(seed, 1);
    const double rr[4] = {r * 0.55, r, r * 0.72, r * 0.12}, zz[4] = {-1, high * 0.38, high * 0.78, high};
    const auto at = [&](int i, int k) {
        const double a = turn + 2 * kPi * (i % n) / n, q = rr[k] * (0.8 + 0.4 * part_of(seed, i % n + k * 7));
        return V3{c.x + std::cos(a) * q, c.y + std::sin(a) * q, c.z + zz[k] * (k == 0 ? 1 : 0.9 + 0.2 * part_of(seed, i % n + k * 13))};
    };
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < n; ++i) {
            const double a = u + i * 0.33, b = a + 0.33, v0 = 1 - k * 0.33, v1 = v0 - 0.33;
            face(m, {at(i, k), at(i + 1, k), at(i + 1, k + 1), at(i, k + 1)}, {{a, v0}, {b, v0}, {b, v1}, {a, v1}}, kCrown);
            for (std::size_t j = m.vertices.size() >= 4 ? m.vertices.size() - 4 : 0; j < m.vertices.size(); ++j) { // (lit as something round)
                auto& v = m.vertices[j];
                const V3 o{v.position[0] - c.x, v.position[1] - c.y, (v.position[2] - c.z - high * 0.4) * (r / (high * 0.5))};
                const double l = (std::max)(1e-6, long_of(o));
                v.normal[0] = static_cast<float>(o.x / l), v.normal[1] = static_cast<float>(o.y / l), v.normal[2] = static_cast<float>(o.z / l);
            }
        }
}

// ---- landmarks ----

bool Mark::operator<(const Mark& o) const { return std::tie(kind, high, size, size2, paint) < std::tie(o.kind, o.high, o.size, o.size2, o.paint); }
std::string Mark::stem() const {
    const auto n = [](double v) { return std::to_string(static_cast<int>(std::lround(v * 2))); };
    return "deco_" + kind + "_" + n(high) + "_" + n(size) + "_" + n(size2) + (paint >= 0 ? "_" + std::to_string(paint) : std::string());
}

namespace {
void lattice(o3d::WritableMesh& m, V3 c, double r0, double r1, double z1, double leg, Paint paint, double field) {
    constexpr int k[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    const auto at = [&](int i, double z) {
        const double r = r0 + (r1 - r0) * (z - c.z) / (z1 - c.z);
        return V3{c.x + k[i % 4][0] * r, c.y + k[i % 4][1] * r, z};
    };
    for (int i = 0; i < 4; ++i) bar(m, at(i, c.z), at(i, z1), leg, paint);
    int side = 0;
    for (double z = c.z; z < z1 - 0.5; ++side) {
        const double e = (std::min)(z1, z + (std::max)(field, (r0 + (r1 - r0) * (z - c.z) / (z1 - c.z)) * 2.2));
        for (int i = 0; i < 4; ++i) bar(m, at(i + side % 2, z), at(i + 1 - side % 2, e), leg * 0.55, paint);
        z = e;
    }
}
} // namespace

void draw(o3d::WritableMesh& m, const Mark& k, V3 at, V2d d) {
    begin(m);
    const V2d r{d.y, -d.x};
    const auto P = [&](double x, double y, double z) { return V3{at.x + r.x * x + d.x * y, at.y + r.y * x + d.y * y, at.z + z}; };
    const double h = k.high;
    const auto col = [&](Paint p) { return k.paint >= 0 ? static_cast<Paint>(k.paint) : p; };
    if (k.kind == "turbine") {
        round(m, P(0, 0, -1), h * 0.026, h * 0.014, at.z + h, 10, kWhite);
        block(m, P(0, -h * 0.02, h - h * 0.012), d, h * 0.05, h * 0.018, at.z + h + h * 0.024, kWhite);
        const V3 hub = P(0, h * 0.04, h + h * 0.006);
        for (int i = 0; i < 3; ++i) {
            const double a = 0.35 + 2 * kPi * i / 3, l = h * 0.6;
            const V3 e = hub + V3{r.x * std::cos(a), r.y * std::cos(a), std::sin(a)} * l;
            bar(m, hub, hub + (e - hub) * 0.45, h * 0.022, kWhite), bar(m, hub + (e - hub) * 0.45, e, h * 0.011, kWhite);
        }
    } else if (k.kind == "lighthouse") {
        const double w = (std::max)(1.6, h * 0.11);
        for (int i = 0; i < 4; ++i)
            round(m, P(0, 0, i ? h * 0.82 * i / 4 : -2), w * (1 - 0.1 * i), w * (0.9 - 0.1 * i), at.z + h * 0.82 * (i + 1) / 4, 12, i % 2 && k.paint != kWhite ? kRed : kWhite, i == 3);
        round(m, P(0, 0, h * 0.82), w * 0.85, w * 0.85, at.z + h * 0.84, 12, kDark);
        round(m, P(0, 0, h * 0.84), w * 0.45, w * 0.45, at.z + h * 0.93, 8, kGlass);
        round(m, P(0, 0, h * 0.93), w * 0.55, 0.05, at.z + h, 8, kRed);
    } else if (k.kind == "chimney") {
        const double w = k.size > 0 ? k.size / 2 : (std::max)(0.8, h * 0.04);
        const Paint p = col(h > 70 ? kConcrete : kBrick);
        round(m, P(0, 0, -2), w * 1.25, w * 0.85, at.z + h * 0.86, 12, p, false);
        round(m, P(0, 0, h * 0.86), w * 0.85, w * 0.8, at.z + h, 12, h > 70 ? kRed : p);
    } else if (k.kind == "watertower") {
        const double w = (std::max)(3.0, h * 0.2);
        round(m, P(0, 0, -2), w * 0.42, w * 0.32, at.z + h * 0.62, 12, col(kConcrete), false);
        round(m, P(0, 0, h * 0.62), w * 0.32, w, at.z + h * 0.76, 12, col(kConcrete), false);
        round(m, P(0, 0, h * 0.76), w, w, at.z + h * 0.94, 12, col(kConcrete), false);
        round(m, P(0, 0, h * 0.94), w, 0.3, at.z + h, 12, kSteel);
    } else if (k.kind == "silo" || k.kind == "tank") {
        const double w = k.size > 0 ? k.size / 2 : h * 0.22;
        round(m, P(0, 0, -1), w, w, at.z + h * 0.92, 16, col(k.kind == "tank" ? kWhite : kConcrete), false);
        round(m, P(0, 0, h * 0.92), w, 0.2, at.z + h, 16, kSteel);
    } else if (k.kind == "crane") { // a building site's
        lattice(m, P(0, 0, 0), 0.9, 0.9, at.z + h, 0.22, kYellow, 3);
        bar(m, P(0, 0, h), P(0, 0, h + 6), 0.5, kYellow);
        for (const double y : {-0.6, 0.6}) bar(m, P(y, -14, h + 0.5), P(y, h * 0.9, h + 0.5), 0.25, kYellow);
        for (double y = -12; y < h * 0.9; y += 3) bar(m, P(-0.6, y, h + 0.5), P(0.6, y + 1.5, h + 0.5), 0.12, kYellow);
        bar(m, P(0, 0, h + 6), P(0, h * 0.62, h + 0.6), 0.1, kDark), bar(m, P(0, 0, h + 6), P(0, -13, h + 0.6), 0.1, kDark);
        block(m, P(0, -12.5, h - 2.4), d, 1.6, 0.9, at.z + h + 0.4, kConcrete);
        block(m, P(1.3, 1, h - 1.8), d, 0.9, 0.7, at.z + h + 0.3, kWhite);
    } else if (k.kind == "portcrane") {
        const Paint p = col(kBlue);
        for (const int x : {-1, 1})
            for (const int y : {-1, 1}) block(m, P(x * 9, y * 13, -1), d, 0.7, 0.7, at.z + h * 0.6, p);
        for (const int x : {-1, 1}) bar(m, P(x * 9, -13, h * 0.6), P(x * 9, 13, h * 0.6), 1.4, p), bar(m, P(x * 9, -13, h * 0.3), P(x * 9, 13, h * 0.3), 0.8, p);
        for (const int y : {-1, 1}) bar(m, P(-9, y * 13, h * 0.6), P(9, y * 13, h * 0.6), 1.4, p);
        for (const int x : {-1, 1}) bar(m, P(x * 3, -28, h * 0.63), P(x * 3, h * 1.0, h * 0.63), 1.2, p), bar(m, P(x * 9, 13, h * 0.6), P(0, 10, h), 0.8, p), bar(m, P(x * 9, -13, h * 0.6), P(0, 10, h), 0.6, p);
        bar(m, P(0, 10, h), P(0, h * 0.95, h * 0.64), 0.3, p), bar(m, P(0, 10, h), P(0, -27, h * 0.64), 0.3, p);
        block(m, P(0, -10, h * 0.64), d, 5, 3, at.z + h * 0.74, kWhite);
    } else if (k.kind == "pylon") {
        const double w = h * 0.09;
        lattice(m, P(0, 0, -0.5), w, 0.5, at.z + h, 0.22, kSteel, 4);
        for (int i = 0; i < 3; ++i) {
            const double z = h * (0.68 + i * 0.12), l = h * (i == 1 ? 0.2 : 0.15);
            for (const int s : {-1, 1}) bar(m, P(0, 0, z + 0.9), P(s * l, 0, z), 0.18, kSteel), bar(m, P(0, 0, z - 0.3), P(s * l, 0, z), 0.18, kSteel);
        }
    } else if (k.kind == "wheel") {
        const double R = h * 0.46, z = h - R;
        for (const int s : {-1, 1}) {
            for (const int e : {-1, 1}) bar(m, P(e * R * 0.5, s * R * 0.16, -1), P(0, s * 1.6, z), (std::max)(0.4, h * 0.012), kWhite);
            for (int i = 0; i < 24; ++i) {
                const double a = 2 * kPi * i / 24, b = 2 * kPi * (i + 1) / 24;
                bar(m, P(std::cos(a) * R, s * 1.0, z + std::sin(a) * R), P(std::cos(b) * R, s * 1.0, z + std::sin(b) * R), 0.22, kWhite);
                if (i % 2 == 0) bar(m, P(0, s * 1.3, z), P(std::cos(a) * R, s * 1.0, z + std::sin(a) * R), 0.09, kSteel);
            }
        }
        bar(m, P(0, -2, z), P(0, 2, z), 1.2, kDark);
        for (int i = 0; i < 24; ++i) {
            const double a = 2 * kPi * i / 24;
            constexpr Paint kCab[4] = {kRed, kYellow, kBlue, kGreen};
            block(m, P(std::cos(a) * R, 0, z + std::sin(a) * R - 2.2), d, 0.85, 0.85, at.z + z + std::sin(a) * R - 0.2, kCab[i % 4]);
        }
    } else if (k.kind == "obelisk") {
        const double w = (std::max)(0.5, h * 0.05);
        block(m, P(0, 0, -1), d, w * 1.2, w * 1.2, at.z + h * 0.03, kStone), block(m, P(0, 0, h * 0.03), d, w * 1.1, w * 1.1, at.z + h * 0.08, kStone);
        const auto ring = [&](double a, double z0, double b, double z1) {
            constexpr int q[4][2] = {{1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
            for (int i = 0; i < 4; ++i) {
                const int *s = q[i], *t = q[(i + 1) % 4];
                quad(m, P(s[0] * a, s[1] * a, z0), P(t[0] * a, t[1] * a, z0), P(t[0] * b, t[1] * b, z1), P(s[0] * b, s[1] * b, z1), col(kStone));
            }
        };
        ring(w, h * 0.08, w * 0.7, h * 0.92), ring(w * 0.7, h * 0.92, 0.02, h);
    } else if (k.kind == "column") { // a figure on its column
        const double w = (std::max)(0.45, h * 0.045);
        block(m, P(0, 0, -1), d, w * 2.6, w * 2.6, at.z + h * 0.05, kStone), block(m, P(0, 0, h * 0.05), d, w * 1.7, w * 1.7, at.z + h * 0.2, kStone);
        round(m, P(0, 0, h * 0.2), w, w * 0.85, at.z + h * 0.82, 12, kStone, false);
        block(m, P(0, 0, h * 0.82), d, w * 1.4, w * 1.4, at.z + h * 0.86, kStone);
        round(m, P(0, 0, h * 0.86), w * 0.7, w * 0.45, at.z + h * 0.95, 8, kCopper), round(m, P(0, 0, h * 0.955), w * 0.28, w * 0.22, at.z + h, 6, kCopper);
    } else if (k.kind == "arch") { // a triumphal one
        const double w = k.size > 0 ? k.size / 2 : h * 0.45, t = w * 0.32;
        for (const int s : {-1, 1}) block(m, P(s * (w - t), 0, -1), d, h * 0.2, t, at.z + h * 0.66, kStone);
        block(m, P(0, 0, h * 0.66), d, h * 0.22, w * 1.03, at.z + h, kStone);
    } else if (k.kind == "floodlight") {
        round(m, P(0, 0, -0.5), 0.35, 0.18, at.z + h, 6, kSteel);
        for (int i = 0; i < 3; ++i) block(m, P(0, 0.2, h - 1.8 + i * 0.8), d, 0.12, 1.6, at.z + h - 1.25 + i * 0.8, kWhite);
    } else if (k.kind == "spire" || k.kind == "dome" || k.kind == "minaret") {
        const double w = k.size / 2;
        const Paint wall = col(k.kind == "minaret" ? kWhite : kStone);
        if (k.kind == "minaret") {
            round(m, P(0, 0, -2), w, w * 0.8, at.z + h * 0.72, 10, wall), round(m, P(0, 0, h * 0.72), w * 1.3, w * 1.3, at.z + h * 0.75, 10, wall);
            round(m, P(0, 0, h * 0.75), w * 0.6, w * 0.55, at.z + h * 0.88, 10, wall), round(m, P(0, 0, h * 0.88), w * 0.7, 0.03, at.z + h, 10, kCopper);
            return;
        }
        const double body = k.kind == "dome" ? h * 0.76 : h * 0.58;
        block(m, P(0, 0, -2), d, w, w, at.z + body, wall);
        block(m, P(0, 0, body), d, w * 1.08, w * 1.08, at.z + body + 0.4, wall);
        for (const double f : {0.84, 0.5}) // the bells' openings, and a clock's dark face lower down
            for (int i = 0; i < 4; ++i) {
                const V2d n = i == 0 ? d : i == 1 ? r : i == 2 ? V2d{-d.x, -d.y} : V2d{-r.x, -r.y};
                const V3 c = aside(P(0, 0, body * f), n, w);
                const double hw = f > 0.6 ? w * 0.34 : w * 0.24, hh = f > 0.6 ? body * 0.075 : w * 0.24;
                block(m, up(c, -hh), n, 0.06, hw, c.z + hh, kDark);
            }
        if (k.kind == "spire") {
            const auto q = [&](int i) { return P((i % 4 == 0 || i % 4 == 3) ? w : -w, (i % 4 < 2) ? -w : w, body + 0.4); };
            for (int i = 0; i < 4; ++i) quad(m, q(i + 1), q(i), P(0, 0, h), P(0, 0, h), k.paint == kBrick ? kDark : kCopper);
        } else {
            round(m, P(0, 0, body + 0.4), w * 0.85, w * 0.8, at.z + h * 0.82, 10, wall, false);
            for (int i = 0; i < 3; ++i) {
                const double a = kPi / 2 * i / 3, b = kPi / 2 * (i + 1) / 3;
                round(m, P(0, 0, h * 0.82 + std::sin(a) * h * 0.12), w * 0.9 * std::cos(a), w * 0.9 * std::cos(b) + 0.02, at.z + h * 0.82 + std::sin(b) * h * 0.12, 10, kCopper, false);
            }
        }
        bar(m, P(0, 0, h * 0.93), P(0, 0, h + 1.2), 0.12, kDark);
    } else if (k.kind == "ship" || k.kind == "boatload") {
        const bool load = k.kind == "boatload"; // a boat on its trailer, escort lights and all, as it travels by night
        const double L = k.size > 0 ? k.size : 45, W = (std::min)(L * 0.22, 11.0), keel = load ? 1.6 : 2.2, deck = keel + h * 0.55;
        const auto hull = [&](double y0, double y1, double w0, double w1) { // one slice of the hull, bow tapering
            for (const int s : {-1, 1}) {
                quad(m, P(s * w0 * 0.35, y0, keel), P(s * w1 * 0.35, y1, keel + (y1 > L * 0.3 ? 1.2 : 0)), P(s * w1, y1, deck), P(s * w0, y0, deck), col(kWhite));
                quad(m, P(s * w0, y0, deck), P(s * w1, y1, deck), P(s * w1 * 0.92, y1, deck + h * 0.16), P(s * w0 * 0.92, y0, deck + h * 0.16), kDark); // the window band
            }
            quad(m, P(-w0 * 0.35, y0, keel), P(w0 * 0.35, y0, keel), P(w1 * 0.35, y1, keel), P(-w1 * 0.35, y1, keel), kRed); // antifouling below
        };
        hull(-L / 2, -L * 0.18, W / 2, W / 2), hull(-L * 0.18, L * 0.22, W / 2, W * 0.46), hull(L * 0.22, L / 2, W * 0.46, W * 0.05);
        quad(m, P(-W / 2, -L / 2, keel), P(W / 2, -L / 2, keel), P(W / 2, -L / 2, deck + h * 0.16), P(-W / 2, -L / 2, deck + h * 0.16), col(kWhite)); // stern
        block(m, P(0, -L * 0.08, deck + h * 0.16), d, L * 0.2, W * 0.36, at.z + deck + h * 0.42, col(kWhite));                              // superstructure, half built
        block(m, P(0, -L * 0.3, deck + h * 0.42), d, L * 0.07, W * 0.3, at.z + deck + h * 0.62, kSteel);                                     // frames still bare
        for (int i = 0; i < 5; ++i) bar(m, P(-W * 0.3, -L * 0.36 + i * L * 0.03, deck + h * 0.42), P(W * 0.3, -L * 0.36 + i * L * 0.03, deck + h * 0.62), 0.12, kYellow);
        if (!load) { // on its blocks in the yard, scaffolding and a crane over it
            for (int i = 0; i < 6; ++i)
                for (const int s : {-1, 1}) block(m, P(s * W * 0.34, -L / 2 + L * (i + 0.5) / 6, -0.5), d, 0.8, 0.8, at.z + keel, kConcrete);
            for (const int s : {-1, 1})
                for (int i = 0; i < 7; ++i) bar(m, P(s * (W / 2 + 1.2), -L / 2 + L * i / 6, 0), P(s * (W / 2 + 1.2), -L / 2 + L * i / 6, deck + h * 0.3), 0.09, kYellow);
            for (const int s : {-1, 1}) bar(m, P(s * (W / 2 + 1.2), -L / 2, deck + h * 0.3), P(s * (W / 2 + 1.2), L / 2, deck + h * 0.3), 0.09, kYellow);
            lattice(m, P(W / 2 + 6, -L * 0.2, 0), 0.9, 0.9, at.z + deck + h * 0.9, 0.2, kYellow, 3);
            bar(m, P(W / 2 + 6, -L * 0.2, deck + h * 0.9), P(-W / 2, L * 0.1, deck + h * 0.9), 0.25, kYellow);
            bar(m, P(0, -L * 0.05, deck + h * 0.9), P(0, -L * 0.05, deck + h * 0.45), 0.08, kDark);
        } else { // trailer, tractor and the escort van with its orange lights
            block(m, P(0, 0, 0.7), d, L * 0.52, 1.3, at.z + 1.5, kDark);
            for (int i = 0; i < 6; ++i)
                for (const int s : {-1, 1}) round(m, P(s * 1.35, -L * 0.42 + i * L * 0.15, 0.55), 0.55, 0.55, at.z + 0.6, 8, kBlack);
            block(m, P(0, L * 0.62, 0.4), d, 3.2, 1.25, at.z + 3.1, kRed);   // tractor
            block(m, P(0, L * 0.62 + 2.2, 2.2), d, 1.1, 1.15, at.z + 3.6, kGlass);
            block(m, P(0, -L * 0.68, 0.3), d, 2.6, 1.0, at.z + 2.3, kYellow); // escort van
            for (const double y : {L * 0.62, -L * 0.68}) block(m, P(0, y, 3.7), d, 0.5, 0.5, at.z + 4.1, kOrange);
        }
    } else if (k.kind == "truck") {
        const int type = static_cast<int>(k.size2); // 0 box 1 reefer 2 plants 3 trailer alone 4 tractor alone 5 workshop
        const Paint cab = col(kBlue);
        const auto wheels = [&](double y0, int n) {
            for (int i = 0; i < n; ++i)
                for (const int s : {-1, 1}) round(m, P(s * 1.05, y0 + i * 1.35, 0.5), 0.5, 0.5, at.z + 0.55, 8, kBlack);
        };
        if (type != 3) { // cab
            const double tilt = type == 5 ? 0.9 : 0; // in the workshop, cab tipped forward over the engine
            block(m, P(0, 6.4, 0.5 + tilt), d, 1.15, 1.22, at.z + 3.0 + tilt, cab);
            block(m, P(0, 7.3, 2.0 + tilt), d, 0.35, 1.1, at.z + 2.95 + tilt, kGlass);
            block(m, P(0, 5.2, 0.4), d, 0.5, 1.1, at.z + 1.0, kDark);
            wheels(6.3, 1), wheels(3.4, 2);
            if (type == 5) block(m, P(0, 5.6, 0.6), d, 0.9, 0.9, at.z + 1.5, kSteel); // the engine, bare
        }
        if (type == 4) { // tractor alone, fifth wheel bare
            round(m, P(0, 2.2, 1.15), 0.75, 0.75, at.z + 1.3, 10, kDark);
        } else { // the trailer / body
            const double y1 = type == 3 ? 6.8 : 4.4, y0 = -7.6;
            if (type == 2) { // plants: open sides, green rows under a net
                block(m, P(0, (y0 + y1) / 2, 0.9), d, (y1 - y0) / 2, 1.25, at.z + 1.25, kSteel);
                for (int i = 0; i < 9; ++i)
                    for (const int s : {-1, 0, 1}) wood(m, P(s * 0.75, y0 + 0.8 + i * 1.25, 1.2), 0.62, 1.5, static_cast<unsigned>(i * 7 + s + 3));
                for (const int s : {-1, 1}) bar(m, P(s * 1.25, y0, 3.1), P(s * 1.25, y1, 3.1), 0.07, kGreen);
            } else {
                block(m, P(0, (y0 + y1) / 2, 1.05), d, (y1 - y0) / 2, 1.28, at.z + 3.95, type == 1 ? kWhite : col(kSteel));
                if (type == 1) block(m, P(0, y1 + 0.18, 2.6), d, 0.18, 0.95, at.z + 3.7, kGlass); // the reefer unit on the front
                for (int i = 0; i < 6; ++i) bar(m, P(-1.3, y0 + 1 + i * 1.9, 1.2), P(-1.3, y0 + 1 + i * 1.9, 3.9), 0.06, kDark);
            }
            wheels(y0 + 0.9, 3);
            if (type == 3) for (const int s : {-1, 1}) bar(m, P(s * 1.0, y1 - 0.6, 0), P(s * 1.0, y1 - 0.6, 1.1), 0.09, kDark); // landing legs
        }
    } else if (k.kind == "waste") {
        const int type = static_cast<int>(k.size2); // 0 compactor 1 sweeper 2 skips of a collection centre
        if (type == 2) {
            for (int i = 0; i < 4; ++i) { // open skips in a row, full of what the town threw away
                const double y = -6 + i * 4.0;
                block(m, P(0, y, 0.15), d, 1.7, 1.15, at.z + 1.7, i % 2 ? kGreen : kOrange);
                block(m, P(0, y, 1.55), d, 1.55, 1.0, at.z + 1.95, kDark);
            }
        } else {
            block(m, P(0, 3.6, 0.5), d, 1.05, 1.18, at.z + 2.9, kWhite); // cab
            block(m, P(0, 4.45, 1.95), d, 0.32, 1.05, at.z + 2.85, kGlass);
            block(m, P(0, 3.6, 2.95), d, 0.7, 0.7, at.z + 3.3, kOrange); // beacon
            for (const double y : {3.5, -1.8, -3.1})
                for (const int s : {-1, 1}) round(m, P(s * 1.02, y, 0.5), 0.5, 0.5, at.z + 0.55, 8, kBlack);
            if (type == 0) { // the compactor body, SEA green, hopper open at the back with bins beside it
                block(m, P(0, -0.9, 1.0), d, 3.1, 1.28, at.z + 3.85, col(kGreen));
                block(m, P(0, -4.6, 0.9), d, 0.75, 1.22, at.z + 3.4, kDark);
                for (const int s : {-1, 1}) block(m, P(s * 1.9, -5.6, 0.1), d, 0.55, 0.45, at.z + 1.25, s < 0 ? kGreen : kYellow);
            } else { // the sweeper: tank, brushes down, water tank and suction hose
                block(m, P(0, -0.7, 0.9), d, 2.9, 1.22, at.z + 3.2, col(kGreen));
                round(m, P(0, -3.9, 1.9), 0.95, 0.95, at.z + 2.0, 10, kSteel);
                for (const int s : {-1, 1}) {
                    round(m, P(s * 1.45, 2.2, 0.05), 0.55, 0.75, at.z + 0.35, 10, kYellow); // gutter brushes
                    bar(m, P(s * 0.9, 1.6, 0.8), P(s * 1.45, 2.2, 0.3), 0.09, kDark);
                }
                block(m, P(0, 0.8, 0.25), d, 1.1, 1.15, at.z + 0.75, kDark); // suction box under the belly
            }
        }
    } else if (k.kind == "festa") { // a rione party: stalls, bunting and the little stage
        for (int i = 0; i < 4; ++i) { // food stalls in a row, awnings up
            const double y = -9 + i * 6.0;
            block(m, P(-4.5, y, 0.1), d, 2.2, 1.4, at.z + 2.2, kWhite);
            block(m, P(-4.5, y, 2.2), d, 2.5, 1.7, at.z + 2.75, i % 2 ? kRed : kGreen);
            block(m, P(-2.9, y, 0.9), d, 1.9, 0.35, at.z + 1.15, kWood); // counter
        }
        block(m, P(4.5, 0, 0.6), d, 3.4, 2.6, at.z + 1.1, kDark);        // stage
        block(m, P(4.5, 3.2, 1.1), d, 0.25, 2.6, at.z + 4.4, kBlue);     // its backdrop
        for (const int s : {-1, 1}) block(m, P(4.5 + s * 3.0, 2.6, 1.1), d, 0.55, 0.55, at.z + 3.1, kBlack); // speakers
        for (int row = 0; row < 3; ++row) { // bunting across the square, bulb by bulb
            const double y = -8 + row * 8.0;
            for (const int s : {-1, 1}) bar(m, P(s * 7.5, y, 0), P(s * 7.5, y, 5.2), 0.07, kSteel);
            for (int i = 0; i < 14; ++i) {
                const double x0 = -7.5 + i * 15.0 / 14, x1 = -7.5 + (i + 1) * 15.0 / 14;
                const auto sag = [&](double x) { return 5.2 - 0.9 * (1 - (x / 7.5) * (x / 7.5)); };
                constexpr Paint kFlags[5] = {kRed, kYellow, kGreen, kBlue, kOrange};
                bar(m, P(x0, y, sag(x0)), P(x1, y, sag(x1)), 0.03, kDark);
                quad(m, P(x0 + 0.15, y, sag(x0)), P(x1 - 0.15, y, sag(x1)), P((x0 + x1) / 2, y, sag((x0 + x1) / 2) - 0.55),
                     P((x0 + x1) / 2, y, sag((x0 + x1) / 2) - 0.55), kFlags[i % 5]);
            }
        }
    } else if (k.kind == "roadwork" || k.kind == "crossing" || k.kind == "market" || k.kind == "beach" || k.kind == "depotbus" ||
               k.kind == "ambulance" || k.kind == "tanker" || k.kind == "delivery" || k.kind == "prune" || k.kind == "tow" || k.kind == "xmas" ||
               k.kind == "schoolbus") {
        const auto cone = [&](double x, double y) { round(m, P(x, y, 0), 0.32, 0.05, at.z + 0.75, 8, kOrange); };
        const auto bus = [&](double x, double y, Paint paint, bool broken) { // a parked bus, doors shut, maybe broken
            block(m, P(x, y, 0.55), d, 5.4, 1.28, at.z + 3.15, paint);
            block(m, P(x, y + 5.35, 0.75), d, 0.18, 1.15, at.z + 2.9, kGlass);
            for (int i = 0; i < 5; ++i) block(m, P(x - 1.3, y - 3.6 + i * 1.9, 1.75), d, 0.8, 0.05, at.z + 2.75, kGlass);
            for (const double wy : {y + 3.6, y - 3.4})
                for (const int s : {-1, 1}) round(m, P(x + s * 1.05, wy, 0.5), 0.5, 0.5, at.z + 0.55, 8, kBlack);
            if (broken) { block(m, P(x, y + 5.9, 0.4), d, 0.5, 1.0, at.z + 1.5, kDark); cone(x + 2.2, y - 7.5); }
        };
        if (k.kind == "roadwork") { // cones, barriers, the temporary light, alternating one-way
            for (int i = 0; i < 7; ++i) cone(-2.6 + i * 0.15, -9 + i * 3.0);
            for (const double y : {-9.5, 9.5}) {
                block(m, P(-1.2, y, 0.5), d, 0.12, 2.6, at.z + 1.15, kOrange);
                block(m, P(-1.2, y, 0.85), d, 0.13, 2.6, at.z + 1.0, kWhite);
            }
            round(m, P(2.8, -10.5, 0), 0.09, 0.07, at.z + 3.1, 6, kDark); // temporary traffic light
            block(m, P(2.8, -10.5, 2.0), d, 0.22, 0.22, at.z + 3.15, kBlack);
            for (int i = 0; i < 3; ++i) round(m, P(2.55, -10.5, 2.85 - i * 0.38), 0.11, 0.11, at.z + 2.96 - i * 0.38, 8, i == 0 ? kRed : i == 1 ? kYellow : kGreen);
            block(m, P(-3.4, -3, 0.2), d, 2.6, 1.1, at.z + 1.5, kYellow); // mini excavator
            bar(m, P(-3.4, -1.2, 1.5), P(-3.4, 1.6, 3.0), 0.32, kYellow), bar(m, P(-3.4, 1.6, 3.0), P(-3.4, 3.6, 0.6), 0.24, kYellow);
            block(m, P(-3.4, 4.2, 0.1), d, 1.6, 1.5, at.z + 0.9, kSand); // spoil heap
        } else if (k.kind == "crossing") { // level crossing: barriers, lights, St Andrew's cross
            for (const int s : {-1, 1}) {
                round(m, P(s * 3.6, s * 4.2, 0), 0.09, 0.07, at.z + 3.4, 6, kSteel);
                bar(m, P(s * 3.6, s * 4.2, 3.4), P(s * 2.9, s * 4.2, 4.3), 0.09, kWhite), bar(m, P(s * 3.6, s * 4.2, 4.3), P(s * 2.9, s * 4.2, 3.4), 0.09, kWhite);
                for (const int q : {-1, 1}) round(m, P(s * 3.6 + q * 0.28, s * 4.2, 2.9), 0.14, 0.14, at.z + 3.05, 8, kRed);
                block(m, P(s * 3.6, s * 4.2, 0.1), d, 0.5, 0.5, at.z + 1.1, kConcrete);
                bar(m, P(s * 3.6, s * 4.2, 1.1), P(-s * 3.2, s * 4.2, 1.35), 0.14, kRed); // barrier down
                bar(m, P(s * 1.2, s * 4.2, 1.22), P(-s * 1.0, s * 4.2, 1.3), 0.15, kWhite);
            }
        } else if (k.kind == "market") { // weekly market stalls
            for (int i = 0; i < 6; ++i) {
                const double y = -12.5 + i * 5.0;
                block(m, P(0, y, 0.1), d, 2.1, 1.7, at.z + 1.05, kWood);
                block(m, P(0, y, 1.05), d, 1.9, 1.5, at.z + 1.45, i % 3 == 0 ? kGreen : i % 3 == 1 ? kOrange : kYellow); // fruit and veg
                block(m, P(0, y, 2.45), d, 2.5, 2.1, at.z + 2.95, i % 2 ? kWhite : kRed);                                  // awning
                for (const int sx : {-1, 1})
                    for (const int sy : {-1, 1}) bar(m, P(sx * 1.9, y + sy * 2.3, 0), P(sx * 1.9, y + sy * 2.3, 2.6), 0.06, kSteel);
            }
        } else if (k.kind == "beach") { // bathing season: umbrellas and loungers in rows
            constexpr Paint kBrolly[5] = {kBlue, kWhite, kRed, kYellow, kGreen};
            for (int row = 0; row < 3; ++row)
                for (int i = 0; i < 6; ++i) {
                    const double x = -9 + row * 7.0, y = -12.5 + i * 5.0;
                    bar(m, P(x, y, 0), P(x, y, 2.3), 0.05, kWhite);
                    round(m, P(x, y, 2.05), 1.65, 0.06, at.z + 2.55, 10, kBrolly[(i + row) % 5]);
                    block(m, P(x + 1.6, y, 0.18), d, 0.85, 0.32, at.z + 0.42, kWhite);
                }
        } else if (k.kind == "depotbus") { // dynamic depot: parked buses, wash gantry, fuel pump, workshop door
            bus(-4.2, 0, col(kBlue), false), bus(0, 1.5, col(kBlue), false), bus(4.2, 0, kWhite, false);
            for (const int s : {-1, 1}) block(m, P(s * 2.1, 11.5, 0), d, 0.35, 0.35, at.z + 4.6, kSteel);
            block(m, P(0, 11.5, 4.35), d, 0.4, 2.45, at.z + 4.85, kBlue); // wash gantry
            for (const int s : {-1, 1}) block(m, P(s * 1.75, 11.5, 0.4), d, 0.28, 0.28, at.z + 4.35, kGreen);
            // fuel island: diesel, CNG, hydrogen and electric, each with its pump and sign
            block(m, P(7.6, 8, 0.1), d, 0.55, 0.45, at.z + 1.55, kRed); // diesel pump
            block(m, P(7.6, 8, 1.55), d, 0.5, 0.4, at.z + 1.95, kWhite);
            bar(m, P(7.6, 8.45, 1.2), P(6.9, 8.45, 0.7), 0.06, kBlack); // hose
            block(m, P(7.6, 11.5, 0.1), d, 0.55, 0.45, at.z + 1.55, kGreen); // CNG pump
            block(m, P(7.6, 11.5, 1.55), d, 0.5, 0.4, at.z + 1.95, kWhite);
            bar(m, P(7.6, 11.95, 1.2), P(6.9, 11.95, 0.7), 0.06, kBlack);
            round(m, P(10.6, 11.5, 1.1), 1.15, 1.15, at.z + 2.3, 12, kGreen); // methane tank
            block(m, P(10.6, 11.5, 0.1), d, 1.3, 1.3, at.z + 1.15, kConcrete);
            block(m, P(7.6, 15, 0.1), d, 0.55, 0.45, at.z + 1.55, kBlue); // hydrogen pump
            block(m, P(7.6, 15, 1.55), d, 0.5, 0.4, at.z + 1.95, kWhite);
            bar(m, P(7.6, 15.45, 1.2), P(6.9, 15.45, 0.7), 0.06, kBlack);
            for (int i = 0; i < 3; ++i) round(m, P(10.2 + i * 0.85, 15, 0.1), 0.38, 0.38, at.z + 3.4, 10, kBlue); // hydrogen bottles
            block(m, P(9.4, 15, 3.45), d, 1.6, 0.5, at.z + 3.75, kSteel);
            for (const auto& [y, paint] : {std::pair<double, Paint>{8, kRed}, {11.5, kGreen}, {15, kBlue}}) {
                round(m, P(8.6, y, 0), 0.08, 0.06, at.z + 3.4, 6, kSteel); // sign pole
                block(m, P(8.6, y, 2.6), d, 0.85, 0.08, at.z + 3.45, paint);
            }
            // wash hall inside the depot: building, big brushes, a bus going through, foam
            block(m, P(-11.5, 0, 0.1), d, 13, 3.2, at.z + 5.6, kConcrete);
            block(m, P(-11.5, 0, 5.6), d, 13.4, 3.6, at.z + 6.3, kBlue);
            block(m, P(-8.15, 0, 0.3), d, 10.5, 0.14, at.z + 4.9, kDark); // open front
            for (const double y : {-6.5, 0.0, 6.5}) {
                round(m, P(-9.6, y, 0.2), 0.85, 0.85, at.z + 4.4, 12, kBlue);  // rotating brushes
                round(m, P(-9.6, y, 0.2), 0.55, 0.55, at.z + 4.4, 10, kWhite);
            }
            bus(-11.5, 0, col(kBlue), false); // the bus inside being washed
            for (int i = 0; i < 8; ++i) round(m, P(-8.6, -7 + i * 2.0, 0.12), 0.5, 0.5, at.z + 0.3, 8, kWhite); // foam on the floor
            for (int i = 0; i < 3; ++i) { // electric chargers, cable plugged into the bus
                block(m, P(-7.8, -8 + i * 8.0, 0.1), d, 0.45, 0.35, at.z + 1.7, kBlue);
                bar(m, P(-7.8, -8 + i * 8.0, 1.5), P(-6.2, -8 + i * 8.0, 1.2), 0.07, kBlack);
            }
            block(m, P(9.5, -8, 0.1), d, 3.2, 2.2, at.z + 4.2, kSteel); // workshop
            block(m, P(9.5, -8, 0.6), d, 2.9, 2.05, at.z + 3.6, kDark); // door open, one inside being maintained
            bus(9.5, -8, kYellow, true);
            if (k.size2 > 0) { // trolleybus depot: wires over every parking row, into the wash and the workshop
                for (const double x : {-4.2, 0.0, 4.2, 9.5}) {
                    for (const int s : {-1, 1}) {
                        bar(m, P(x + s * 0.65, -17, 5.9), P(x + s * 0.65, 17, 5.9), 0.045, kDark);
                        bar(m, P(x + s * 0.65, -17, 6.55), P(x + s * 0.65, 17, 6.55), 0.03, kDark);
                    }
                    for (const double y : {-15.0, -8.0, 0.0, 8.0, 15.0}) {
                        bar(m, P(x - 0.65, y, 5.9), P(x - 0.65, y, 6.55), 0.02, kDark);
                        bar(m, P(x + 0.65, y, 5.9), P(x + 0.65, y, 6.55), 0.02, kDark);
                    }
                }
                for (const double y : {-15.0, 0.0, 15.0}) { // span wires and poles across the yard
                    bar(m, P(-8.5, y, 7.05), P(13.5, y, 7.05), 0.035, kDark);
                    for (const double x : {-8.5, 13.5}) round(m, P(x, y, 0), 0.14, 0.11, at.z + 7.2, 8, kSteel);
                }
                for (const double x : {-4.2, 0.0, 4.2}) // trolley poles up on the parked buses, shoes on the wires
                    for (const int s : {-1, 1}) bar(m, P(x + s * 0.45, -4.6, 3.2), P(x + s * 0.65, -8.6, 5.88), 0.05, kDark);
                block(m, P(-8.5, 12, 0.1), d, 1.4, 1.0, at.z + 2.6, kGreen); // substation cabinet feeding the wires
                block(m, P(-8.5, 12, 2.6), d, 1.5, 1.1, at.z + 2.85, kDark);
            }
        } else if (k.kind == "ambulance") {
            block(m, P(0, 0, 0.45), d, 3.1, 1.12, at.z + 2.75, kWhite);
            block(m, P(0, 3.25, 0.65), d, 0.75, 1.05, at.z + 2.2, kWhite);
            block(m, P(0, 3.95, 1.45), d, 0.28, 0.95, at.z + 2.15, kGlass);
            block(m, P(0, -0.4, 1.55), d, 2.9, 1.14, at.z + 1.95, kOrange); // stripe
            block(m, P(-1.14, -0.4, 2.05), d, 0.5, 0.04, at.z + 2.55, kRed), block(m, P(-1.14, -0.4, 2.22), d, 0.16, 0.04, at.z + 2.38, kRed);
            for (const int s : {-1, 1}) block(m, P(s * 0.55, 2.6, 2.8), d, 0.35, 0.3, at.z + 3.05, kBlue); // blue lights
            for (const double y : {2.9, -2.2})
                for (const int s : {-1, 1}) round(m, P(s * 0.98, y, 0.45), 0.45, 0.45, at.z + 0.5, 8, kBlack);
        } else if (k.kind == "tanker" || k.kind == "delivery") { // fuel tanker at the pumps / supermarket delivery
            block(m, P(0, 5.6, 0.5), d, 1.1, 1.2, at.z + 3.0, k.kind == "tanker" ? kRed : kWhite);
            block(m, P(0, 6.45, 1.95), d, 0.32, 1.08, at.z + 2.9, kGlass);
            for (const double y : {5.5, 2.6, -4.6, -5.9})
                for (const int s : {-1, 1}) round(m, P(s * 1.05, y, 0.5), 0.5, 0.5, at.z + 0.55, 8, kBlack);
            if (k.kind == "tanker") {
                round(m, P(0, -2.6, 1.05), 1.22, 1.22, at.z + 1.1, 14, kSteel);
                block(m, P(0, -2.6, 2.15), d, 4.6, 0.5, at.z + 2.5, kRed);
                for (int i = 0; i < 3; ++i) block(m, P(3.4, -4 + i * 3.4, 0.1), d, 0.55, 0.45, at.z + 1.55, kWhite); // pumps
                block(m, P(3.4, -0.6, 4.6), d, 5.6, 2.6, at.z + 5.0, kRed);                                            // canopy
                for (const double y : {-5.2, 4.0}) block(m, P(5.6, y, 0), d, 0.22, 0.22, at.z + 4.6, kSteel);
            } else {
                block(m, P(0, -1.6, 1.0), d, 5.6, 1.28, at.z + 3.95, kWhite);
                block(m, P(0, -7.5, 0.25), d, 0.7, 1.2, at.z + 0.55, kSteel); // tail lift down, pallets beside it
                for (int i = 0; i < 3; ++i) block(m, P(2.4, -6.6 + i * 1.5, 0.1), d, 0.62, 0.62, at.z + 1.15, kWood);
            }
        } else if (k.kind == "prune") { // municipal maintenance: pruning platform, cones, cut branches
            block(m, P(0, 2.8, 0.45), d, 1.0, 1.05, at.z + 2.6, kOrange);
            block(m, P(0, -1.6, 0.8), d, 3.2, 1.15, at.z + 1.7, kGreen);
            for (const double y : {2.7, -2.6})
                for (const int s : {-1, 1}) round(m, P(s * 0.98, y, 0.45), 0.45, 0.45, at.z + 0.5, 8, kBlack);
            bar(m, P(0, -0.6, 1.7), P(2.8, -2.2, 6.4), 0.22, kYellow);
            block(m, P(3.1, -2.4, 6.15), d, 0.75, 0.55, at.z + 7.15, kSteel); // basket up in the crown
            wood(m, P(5.2, -2.6, 0), 2.6, 8.5, 7);
            for (int i = 0; i < 5; ++i) cone(-2.4, -7 + i * 3.2);
            block(m, P(-3.6, 3.6, 0.1), d, 1.7, 1.4, at.z + 1.0, kGreen); // cut branches
        } else if (k.kind == "tow") { // broken bus: the mechanic's van, the mechanics at work, the tow truck with its bar
            bus(0, 2.0, col(kBlue), true); // broken, engine cover open at the back, warning cone out
            // the "vacca": tow truck ahead of the bus, rigid tow bar hooked to its front
            block(m, P(0, 15.5, 0.5), d, 1.15, 1.2, at.z + 3.0, kYellow); // cab
            block(m, P(0, 16.35, 1.95), d, 0.32, 1.08, at.z + 2.9, kGlass);
            block(m, P(0, 12.6, 0.7), d, 1.9, 1.15, at.z + 1.6, kDark); // bed
            bar(m, P(0, 13.2, 1.6), P(0, 11.0, 3.6), 0.2, kYellow);      // crane arm
            bar(m, P(0, 11.0, 3.6), P(0, 10.2, 1.1), 0.07, kDark);       // cable and hook
            for (const int s : {-1, 1}) bar(m, P(s * 0.55, 10.4, 0.85), P(s * 0.55, 7.6, 0.85), 0.09, kOrange); // the tow bar (il palo)
            block(m, P(0, 7.6, 0.6), d, 0.3, 0.75, at.z + 1.1, kOrange);  // coupling on the bus front
            for (const double y : {15.4, 12.4})
                for (const int s : {-1, 1}) round(m, P(s * 1.05, y, 0.5), 0.5, 0.5, at.z + 0.55, 8, kBlack);
            for (const int s : {-1, 1}) block(m, P(s * 0.55, 15.5, 3.05), d, 0.35, 0.3, at.z + 3.35, kOrange); // beacons
            // the mechanic's van beside the bus, side door open, tools out
            block(m, P(4.6, 1.0, 0.4), d, 2.3, 1.0, at.z + 2.45, kWhite);
            block(m, P(4.6, 3.6, 0.55), d, 0.7, 0.95, at.z + 1.95, kWhite);
            block(m, P(4.6, 4.25, 1.3), d, 0.3, 0.88, at.z + 1.9, kGlass);
            block(m, P(3.58, 0.6, 0.5), d, 1.5, 0.06, at.z + 2.2, kDark); // open side door
            block(m, P(4.6, 1.0, 1.35), d, 2.1, 1.02, at.z + 1.7, kOrange); // stripe
            for (const double y : {3.3, -0.9})
                for (const int s : {-1, 1}) round(m, P(4.6 + s * 0.92, y, 0.42), 0.42, 0.42, at.z + 0.47, 8, kBlack);
            block(m, P(4.6, 1.0, 2.5), d, 0.4, 0.4, at.z + 2.8, kOrange); // beacon
            // the mechanics: one at the engine, one with the toolbox, one under with the jack
            const auto mechanic = [&](double x, double y, bool kneeling) {
                const double tall = kneeling ? 1.05 : 1.72;
                block(m, P(x, y, 0), d, 0.22, 0.22, at.z + tall - 0.38, kBlue); // overalls
                block(m, P(x, y, tall - 0.75), d, 0.24, 0.24, at.z + tall - 0.45, kOrange); // hi-vis
                round(m, P(x, y, tall - 0.34), 0.17, 0.17, at.z + tall, 8, kSand);
                round(m, P(x, y, tall - 0.06), 0.21, 0.21, at.z + tall + 0.02, 8, kYellow); // cap
            };
            mechanic(1.7, -4.6, false), mechanic(2.6, -1.5, true), mechanic(-1.8, 4.5, true);
            block(m, P(3.1, -1.5, 0.05), d, 0.55, 0.3, at.z + 0.42, kRed); // toolbox
            block(m, P(3.1, -1.5, 0.42), d, 0.5, 0.26, at.z + 0.55, kDark);
            block(m, P(-1.5, 3.2, 0.05), d, 0.4, 0.4, at.z + 0.55, kRed); // jack
            round(m, P(2.9, -4.2, 0.5), 0.5, 0.5, at.z + 0.56, 10, kBlack); // spare wheel
            for (int i = 0; i < 4; ++i) cone(-2.4, -8.5 + i * 3.2);
            bus(0, -15.5, kWhite, false); // the replacement bus behind, passengers change here
        } else if (k.kind == "xmas") { // Christmas lights across the street and the town tree
            for (int row = 0; row < 3; ++row) {
                const double y = -10 + row * 10.0;
                for (int i = 0; i < 16; ++i) {
                    const double x0 = -7 + i * 14.0 / 16, x1 = -7 + (i + 1) * 14.0 / 16;
                    const auto sag = [&](double x) { return 6.4 - 1.1 * (1 - (x / 7) * (x / 7)); };
                    constexpr Paint kBulbs[4] = {kYellow, kRed, kBlue, kGreen};
                    bar(m, P(x0, y, sag(x0)), P(x1, y, sag(x1)), 0.025, kDark);
                    round(m, P((x0 + x1) / 2, y, sag((x0 + x1) / 2) - 0.32), 0.13, 0.13, at.z + sag((x0 + x1) / 2) - 0.1, 6, kBulbs[i % 4]);
                }
            }
            round(m, P(9.5, 0, 0), 2.3, 0.25, at.z + 8.6, 12, kGreen, false); // the tree
            round(m, P(9.5, 0, 8.6), 0.32, 0.05, at.z + 9.7, 6, kYellow);
            for (int i = 0; i < 14; ++i) {
                const double a = i * 2.4, z = 1.2 + i * 0.52, r = 2.15 - i * 0.13;
                round(m, P(9.5 + std::cos(a) * r, std::sin(a) * r, z), 0.16, 0.16, at.z + z + 0.2, 6, i % 2 ? kRed : kYellow);
            }
        } else if (k.kind == "schoolbus") { // school run: bus at the gate, children waiting
            bus(0, 0, kYellow, false);
            for (int i = 0; i < 9; ++i) {
                const double x = 3.1 + (i % 3) * 0.85, y = -3.4 + (i / 3) * 2.6 + (i % 2) * 0.5;
                constexpr Paint kKids[5] = {kRed, kBlue, kGreen, kOrange, kYellow};
                block(m, P(x, y, 0), d, 0.21, 0.21, at.z + 1.05, kKids[i % 5]);
                round(m, P(x, y, 1.08), 0.17, 0.17, at.z + 1.42, 8, kSand);
                block(m, P(x + 0.3, y, 0.35), d, 0.24, 0.16, at.z + 0.95, kDark); // backpack
            }
        }
    } else if (k.kind == "accident" || k.kind == "flood" || k.kind == "fallentree" || k.kind == "tractor" || k.kind == "quarry" ||
               k.kind == "campsite" || k.kind == "hotel" || k.kind == "station" || k.kind == "parkride" || k.kind == "ztl" || k.kind == "roundabout") {
        const auto cone = [&](double x, double y) { round(m, P(x, y, 0), 0.32, 0.05, at.z + 0.75, 8, kOrange); };
        const auto car = [&](double x, double y, double turn, Paint paint, bool bent) {
            const V2d cd{std::cos(turn), std::sin(turn)};
            block(m, P(x, y, 0.35), cd, 2.05, 0.88, at.z + 1.02, paint);
            block(m, P(x, y - 0.15, 1.02), cd, 1.05, 0.8, at.z + 1.52, kGlass);
            for (const double wy : {-1.35, 1.35})
                for (const int s : {-1, 1}) round(m, P(x + s * 0.82, y + wy, 0.33), 0.33, 0.33, at.z + 0.38, 8, kBlack);
            if (bent) block(m, P(x, y + 2.15, 0.3), cd, 0.35, 0.8, at.z + 0.85, kDark);
        };
        if (k.kind == "accident") { // two cars met, police and ambulance lights, cones round it
            car(-1.1, 2.6, 0.35, kRed, true), car(1.2, -2.4, -0.5, kBlue, true);
            for (int i = 0; i < 6; ++i) cone(-3.4 + (i % 3) * 3.4, i < 3 ? 6.5 : -6.5);
            car(3.6, 7.8, 0.0, kWhite, false);
            block(m, P(3.6, 7.65, 1.55), d, 0.55, 0.75, at.z + 1.85, kBlue);
            block(m, P(-3.8, -8.2, 0.45), d, 2.6, 1.1, at.z + 2.7, kWhite); // ambulance behind
            block(m, P(-3.8, -8.2, 1.5), d, 2.5, 1.12, at.z + 1.9, kOrange);
            for (const int s : {-1, 1}) block(m, P(-3.8 + s * 0.55, -5.9, 2.75), d, 0.35, 0.3, at.z + 3.0, kBlue);
        } else if (k.kind == "flood") { // flooded street: water across, barriers, a car that tried
            quad(m, P(-7, -11, 0.16), P(7, -11, 0.16), P(7, 11, 0.16), P(-7, 11, 0.16), kBlue);
            quad(m, P(-7, -11, 0.2), P(7, -11, 0.2), P(7, 11, 0.2), P(-7, 11, 0.2), kGlass);
            car(0.8, 1.5, 0.22, kYellow, false);
            for (const double y : {-12.5, 12.5}) {
                block(m, P(0, y, 0.55), d, 0.14, 3.4, at.z + 1.2, kOrange);
                block(m, P(0, y, 0.9), d, 0.15, 3.4, at.z + 1.05, kWhite);
                cone(-3.2, y), cone(3.2, y);
            }
        } else if (k.kind == "fallentree") { // fallen tree across the road, crew cutting it
            bar(m, P(-6.5, 0, 0.55), P(5.5, 1.8, 0.75), 0.42, kWood);
            wood(m, P(6.8, 2.2, 0), 3.0, 4.5, 11);
            for (int i = 0; i < 5; ++i) bar(m, P(-3 + i * 1.8, 0.5 + i * 0.3, 0.7), P(-2.2 + i * 1.8, 3.2, 2.2), 0.14, kWood);
            for (int i = 0; i < 5; ++i) cone(-4.5 + i * 2.2, -4.6);
            block(m, P(-5.5, -7.5, 0.45), d, 1.0, 1.05, at.z + 2.6, kOrange); // crew truck
            block(m, P(-5.5, -11, 0.8), d, 2.2, 1.15, at.z + 1.8, kGreen);
        } else if (k.kind == "tractor") { // tractor with trailer, slow in the farm country
            block(m, P(0, 2.6, 0.85), d, 1.5, 1.05, at.z + 2.15, kGreen);
            block(m, P(0, 2.2, 2.15), d, 0.95, 0.95, at.z + 3.25, kGlass);
            for (const int s : {-1, 1}) {
                round(m, P(s * 1.05, 1.35, 0.85), 0.85, 0.85, at.z + 0.92, 10, kBlack);
                round(m, P(s * 0.9, 4.15, 0.5), 0.5, 0.5, at.z + 0.56, 8, kBlack);
            }
            block(m, P(0, -2.9, 0.75), d, 2.7, 1.25, at.z + 2.15, kWood); // trailer of hay / plants
            for (int i = 0; i < 6; ++i) wood(m, P(-0.6 + (i % 2) * 1.2, -5 + i * 0.85, 1.9), 0.62, 1.3, static_cast<unsigned>(i + 2));
            for (const int s : {-1, 1}) round(m, P(s * 1.1, -4.6, 0.5), 0.5, 0.5, at.z + 0.56, 8, kBlack);
            block(m, P(0, 2.2, 3.3), d, 0.3, 0.3, at.z + 3.62, kOrange);
        } else if (k.kind == "quarry") { // Versilia marble: white blocks, sawmill, loader, truck
            for (int i = 0; i < 7; ++i) block(m, P(-7 + (i % 4) * 4.4, -5 + (i / 4) * 5.5, 0.1), d, 1.9, 1.35, at.z + 1.9 + (i % 3) * 0.5, kWhite);
            for (int i = 0; i < 4; ++i) block(m, P(6.5, -6 + i * 3.4, 0.1), d, 1.5, 0.28, at.z + 2.6, kWhite); // sawn slabs standing
            block(m, P(-2, 7.5, 0.6), d, 1.7, 1.35, at.z + 3.0, kYellow);                                      // wheel loader
            bar(m, P(-2, 9.2, 2.6), P(-2, 12.2, 1.2), 0.35, kYellow);
            block(m, P(-2, 12.9, 0.25), d, 0.85, 1.5, at.z + 1.25, kSteel);
            for (const double y : {6.2, 8.9})
                for (const int s : {-1, 1}) round(m, P(-2 + s * 1.3, y, 0.75), 0.75, 0.75, at.z + 0.82, 10, kBlack);
            block(m, P(5.5, 8.5, 0.1), d, 4.2, 2.4, at.z + 4.6, kConcrete); // sawmill shed
            block(m, P(5.5, 8.5, 4.6), d, 4.5, 2.7, at.z + 5.5, kSteel);
        } else if (k.kind == "campsite") { // tents, caravans, pines
            for (int i = 0; i < 5; ++i) {
                const double x = -8 + (i % 3) * 7.0, y = -6 + (i / 3) * 10.0;
                if (i % 2) {
                    block(m, P(x, y, 0.55), d, 2.4, 1.15, at.z + 2.55, kWhite); // caravan
                    block(m, P(x, y, 1.6), d, 2.2, 1.17, at.z + 2.1, kGlass);
                } else {
                    quad(m, P(x - 1.7, y - 1.6, 0), P(x + 1.7, y - 1.6, 0), P(x, y, 2.0), P(x, y, 2.0), i ? kGreen : kOrange);
                    quad(m, P(x + 1.7, y + 1.6, 0), P(x - 1.7, y + 1.6, 0), P(x, y, 2.0), P(x, y, 2.0), i ? kGreen : kOrange);
                }
                wood(m, P(x + 3.4, y + 2.6, 0), 1.9, 7.5, static_cast<unsigned>(i + 4));
            }
        } else if (k.kind == "hotel") { // hotel / restaurant / shops: awnings, tables, sign
            for (int i = 0; i < 4; ++i) {
                const double y = -7.5 + i * 5.0;
                block(m, P(-3.4, y, 2.7), d, 2.3, 1.7, at.z + 3.25, i % 2 ? kRed : kGreen); // awning
                for (const int s : {-1, 1}) bar(m, P(-1.9, y + s * 2.1, 0), P(-1.9, y + s * 2.1, 2.8), 0.06, kSteel);
                round(m, P(-2.6, y, 0.72), 0.55, 0.55, at.z + 0.78, 10, kWhite); // table
                for (const int s : {-1, 1}) block(m, P(-2.6 + s * 0.95, y, 0.05), d, 0.28, 0.28, at.z + 0.62, kWood);
            }
            block(m, P(2.8, 0, 3.4), d, 3.6, 0.35, at.z + 4.5, kBlue); // sign
            for (const int s : {-1, 1}) bar(m, P(2.8, s * 3.2, 0), P(2.8, s * 3.2, 3.5), 0.09, kSteel);
        } else if (k.kind == "station") { // railway station: platform, canopy, train waiting
            block(m, P(-3.2, 0, 0.1), d, 14, 1.9, at.z + 0.95, kConcrete);
            block(m, P(-3.2, 0, 3.6), d, 9, 2.5, at.z + 4.05, kSteel);
            for (const double y : {-7.5, 0, 7.5}) block(m, P(-3.2, y, 0.95), d, 0.18, 0.18, at.z + 3.6, kSteel);
            block(m, P(2.6, 0, 0.75), d, 13.5, 1.45, at.z + 3.9, kBlue); // train
            block(m, P(2.6, 0, 2.15), d, 13.2, 1.47, at.z + 3.15, kGlass);
            block(m, P(2.6, 0, 1.15), d, 13.2, 1.47, at.z + 1.65, kRed);
            for (const double y : {-11, -4, 4, 11})
                for (const int s : {-1, 1}) round(m, P(2.6 + s * 0.75, y, 0.42), 0.42, 0.42, at.z + 0.48, 8, kBlack);
            block(m, P(-6.4, 0, 0.1), d, 5.5, 2.2, at.z + 4.6, kBrick); // station building
            block(m, P(-6.4, 0, 4.6), d, 5.9, 2.6, at.z + 5.7, kRed);
        } else if (k.kind == "parkride") { // park and ride: rows of cars, bus bay, sign
            constexpr Paint kCars[6] = {kWhite, kBlue, kRed, kSteel, kBlack, kGreen};
            for (int row = 0; row < 3; ++row)
                for (int i = 0; i < 5; ++i) car(-7 + row * 5.6, -10 + i * 5.0, 0.0, kCars[(i + row * 2) % 6], false);
            round(m, P(8.6, 10.5, 0), 0.09, 0.07, at.z + 3.6, 6, kSteel);
            block(m, P(8.6, 10.5, 2.5), d, 0.75, 0.08, at.z + 3.9, kBlue); // P sign
        } else if (k.kind == "ztl") { // pedestrian zone / ZTL gate: camera, sign, bollards, planters
            for (const int s : {-1, 1}) round(m, P(s * 4.6, 0, 0), 0.11, 0.09, at.z + 5.4, 6, kSteel);
            bar(m, P(-4.6, 0, 5.3), P(4.6, 0, 5.3), 0.16, kSteel);
            block(m, P(0, 0, 4.55), d, 0.42, 0.42, at.z + 5.25, kBlack); // camera
            block(m, P(4.6, 0.35, 3.1), d, 0.85, 0.07, at.z + 4.25, kWhite);
            round(m, P(4.6, 0.42, 3.45), 0.42, 0.42, at.z + 3.52, 14, kRed);
            for (int i = 0; i < 5; ++i) round(m, P(-4 + i * 2.0, 2.6, 0), 0.16, 0.16, at.z + 0.95, 8, kSteel);
            for (const int s : {-1, 1}) {
                block(m, P(s * 5.6, 2.6, 0.1), d, 1.1, 0.8, at.z + 0.75, kConcrete);
                wood(m, P(s * 5.6, 2.6, 0.6), 0.95, 2.2, 3);
            }
        } else if (k.kind == "roundabout") { // roundabout island / motorway junction signs
            round(m, P(0, 0, 0.05), 6.2, 6.2, at.z + 0.32, 24, kConcrete);
            round(m, P(0, 0, 0.32), 5.4, 4.6, at.z + 1.0, 24, kGreen, false);
            wood(m, P(0, 0, 0.7), 2.0, 5.5, 9);
            for (int i = 0; i < 8; ++i) {
                const double a = i * kPi / 4;
                cone(std::cos(a) * 6.9, std::sin(a) * 6.9);
            }
            for (const int s : {-1, 1}) {
                round(m, P(s * 10.5, -8, 0), 0.1, 0.08, at.z + 4.6, 6, kSteel);
                block(m, P(s * 10.5, -8, 3.3), d, 1.7, 0.08, at.z + 4.6, kGreen); // direction sign
            }
        }
    } else if (k.kind == "people") {
        const int type = static_cast<int>(k.size2); // 0 tourists 1 students 2 carnival 3 beach 4 queue for the next bus
        const int n = type == 2 ? 16 : type == 4 ? 12 : 8;
        constexpr Paint kClothes[6] = {kRed, kBlue, kGreen, kYellow, kOrange, kWhite};
        for (int i = 0; i < n; ++i) {
            const double x = -2.6 + (i % 4) * 1.7 + ((i * 37) % 10) * 0.07, y = -4.5 + (i / 4) * 2.9 + ((i * 53) % 10) * 0.09;
            const double tall = type == 1 ? 1.42 : 1.72;
            block(m, P(x, y, 0), d, 0.22, 0.22, at.z + tall - 0.38, kClothes[i % 6]);
            round(m, P(x, y, tall - 0.34), 0.17, 0.17, at.z + tall, 8, kSand);
            if (type == 0) { // suitcase on wheels and a hat
                block(m, P(x + 0.52, y, 0.08), d, 0.3, 0.2, at.z + 0.78, kClothes[(i + 2) % 6]);
                bar(m, P(x + 0.52, y, 0.78), P(x + 0.3, y, 1.05), 0.035, kDark);
                round(m, P(x, y, tall - 0.06), 0.3, 0.3, at.z + tall + 0.02, 10, kSand);
            } else if (type == 1) {
                block(m, P(x + 0.32, y, 0.4), d, 0.26, 0.18, at.z + 1.05, kClothes[(i + 3) % 6]); // backpack
            } else if (type == 2) { // carnival: mask, confetti at their feet
                block(m, P(x - 0.19, y, tall - 0.3), d, 0.16, 0.04, at.z + tall - 0.12, kWhite);
                for (int c = 0; c < 4; ++c) quad(m, P(x - 0.7 + c * 0.45, y - 0.8, 0.03), P(x - 0.45 + c * 0.45, y - 0.8, 0.03),
                                                  P(x - 0.45 + c * 0.45, y - 0.55, 0.03), P(x - 0.7 + c * 0.45, y - 0.55, 0.03), kClothes[(i + c) % 6]);
            } else if (type == 3) { // beach: towel over the shoulder, beach bag, umbrella
                block(m, P(x + 0.3, y, 0.55), d, 0.34, 0.14, at.z + 1.45, kClothes[(i + 1) % 6]);
                block(m, P(x - 0.5, y, 0.1), d, 0.32, 0.24, at.z + 0.62, kYellow);
                if (i % 3 == 0) bar(m, P(x - 0.75, y, 0), P(x - 0.55, y, 2.1), 0.045, kWhite), round(m, P(x - 0.55, y, 1.9), 1.05, 0.05, at.z + 2.35, 10, kBlue);
            }
        }
        if (type == 4) block(m, P(3.4, 0, 0.1), d, 0.55, 0.4, at.z + 2.6, kBlue); // the stop sign they wait under
    } else if (k.kind == "volunteers") { // each association in its own livery: 0 CRI 1 Croce Verde 2 ANPAS 3 Misericordia 4 Pubblica Assistenza
        const int who = static_cast<int>(k.size2);
        const Paint main = who == 1 ? kGreen : who == 3 ? kYellow : who == 2 || who == 4 ? kOrange : kRed;
        const Paint second = who == 2 || who == 3 ? kBlue : kWhite;
        quad(m, P(-11, -14, 0.06), P(11, -14, 0.06), P(11, 14, 0.06), P(-11, 14, 0.06), kYellow); // the yellow zone
        quad(m, P(-10.2, -13.2, 0.09), P(10.2, -13.2, 0.09), P(10.2, 13.2, 0.09), P(-10.2, 13.2, 0.09), kConcrete);
        block(m, P(-6.5, 0, 0.1), d, 11, 3.4, at.z + 5.2, kWhite); // headquarters
        block(m, P(-6.5, 0, 5.2), d, 11.4, 3.8, at.z + 6.1, main);
        block(m, P(-2.95, 0, 3.1), d, 1.5, 0.1, at.z + 4.6, main); // the cross / sign on the front, in its colours
        block(m, P(-2.95, 0, 3.55), d, 0.55, 0.1, at.z + 4.15, second);
        block(m, P(-2.95, 0, 3.55), d, 1.5, 0.11, at.z + 4.0, main);
        block(m, P(-2.95, 0, 4.75), d, 4.6, 0.1, at.z + 5.15, second); // name band over the doors
        for (const double y : {-8.0, 0.0, 8.0}) block(m, P(-2.9, y, 0.2), d, 3.4, 0.12, at.z + 3.9, kDark); // ambulance bay doors
        for (int i = 0; i < 3; ++i) { // ambulances in a row, ready to go
            const double x = 4.6, y = -8.5 + i * 8.5;
            block(m, P(x, y, 0.45), d, 3.1, 1.12, at.z + 2.75, kWhite);
            block(m, P(x, y + 3.25, 0.65), d, 0.75, 1.05, at.z + 2.2, kWhite);
            block(m, P(x, y + 3.95, 1.45), d, 0.28, 0.95, at.z + 2.15, kGlass);
            block(m, P(x, y - 0.4, 1.55), d, 2.9, 1.14, at.z + 1.95, main); // the livery stripe
            block(m, P(x, y - 0.4, 1.95), d, 2.9, 1.15, at.z + 2.18, second);
            block(m, P(x, y - 0.4, 0.55), d, 2.9, 1.14, at.z + 0.95, main); // skirt in the same colour
            block(m, P(x - 1.14, y - 0.4, 2.3), d, 0.5, 0.04, at.z + 2.68, main); // cross / emblem on the side
            block(m, P(x - 1.14, y - 0.4, 2.47), d, 0.16, 0.04, at.z + 2.51, main);
            block(m, P(x, y + 4.05, 1.0), d, 0.14, 0.95, at.z + 1.35, main); // bonnet band
            for (const int s : {-1, 1}) block(m, P(x + s * 0.55, y + 2.6, 2.8), d, 0.35, 0.3, at.z + 3.05, kBlue);
            for (const double wy : {y + 2.9, y - 2.2})
                for (const int s : {-1, 1}) round(m, P(x + s * 0.98, wy, 0.45), 0.45, 0.45, at.z + 0.5, 8, kBlack);
        }
        for (int i = 0; i < 6; ++i) { // volunteers in orange, by the ambulances
            const double x = 1.2 + (i % 2) * 1.4, y = -10 + i * 3.8;
            block(m, P(x, y, 0), d, 0.22, 0.22, at.z + 1.34, who == 0 ? kRed : kOrange); // CRI red, the others orange
            block(m, P(x, y, 0.75), d, 0.24, 0.24, at.z + 0.92, kYellow); // hi-vis band
            round(m, P(x, y, 1.38), 0.17, 0.17, at.z + 1.72, 8, kSand);
            round(m, P(x, y, 1.66), 0.21, 0.21, at.z + 1.8, 8, main); // cap
        }
        round(m, P(9.8, 12.5, 0), 0.09, 0.07, at.z + 4.2, 6, kSteel); // flag pole with the cross flag
        block(m, P(9.8, 11.6, 3.35), d, 0.85, 0.05, at.z + 4.15, kWhite);
        block(m, P(9.8, 11.6, 3.6), d, 0.5, 0.06, at.z + 3.9, main);
    } else if (k.kind == "catenary") { // trolleybus/tram overhead wires along the whole route, poles both sides
        for (const int s : {-1, 1}) {
            round(m, P(s * 5.2, 0, 0), 0.14, 0.11, at.z + 7.2, 8, kSteel);
            bar(m, P(s * 5.2, 0, 7.0), P(s * 0.9, 0, 6.1), 0.06, kSteel); // bracket arm
        }
        bar(m, P(-5.2, 0, 7.05), P(5.2, 0, 7.05), 0.035, kDark); // span wire
        for (const int s : {-1, 1}) {
            bar(m, P(s * 0.65, -19, 5.9), P(s * 0.65, 19, 5.9), 0.045, kDark);   // contact wires, the pair
            bar(m, P(s * 0.65, -19, 6.55), P(s * 0.65, 19, 6.55), 0.03, kDark);  // messenger wire above
            for (const double y : {-14.0, -7.0, 0.0, 7.0, 14.0}) bar(m, P(s * 0.65, y, 5.9), P(s * 0.65, y, 6.55), 0.02, kDark);
            bar(m, P(s * 0.72, -19, 0.04), P(s * 0.72, 19, 0.04), 0.09, kSteel); // tram rails in the road
        }
        quad(m, P(-1.15, -19, 0.02), P(1.15, -19, 0.02), P(1.15, 19, 0.02), P(-1.15, 19, 0.02), kConcrete); // track slab
    } else if (k.kind == "eboard") { // electronic departure board at the main stops
        for (const int s : {-1, 1}) round(m, P(s * 1.05, 0, 0), 0.09, 0.07, at.z + 3.5, 8, kSteel);
        block(m, P(0, 0, 1.55), d, 1.95, 0.16, at.z + 3.55, kDark); // cabinet
        block(m, P(0, -0.1, 1.7), d, 1.8, 0.05, at.z + 3.4, kBlack); // screen
        for (int row = 0; row < 4; ++row) { // departure lines: line number, destination, minutes
            const double z = 3.12 - row * 0.38;
            block(m, P(-0.68, -0.14, z), d, 0.22, 0.03, at.z + z + 0.2, kOrange);
            block(m, P(0.05, -0.14, z), d, 0.75, 0.03, at.z + z + 0.2, kYellow);
            block(m, P(0.72, -0.14, z), d, 0.2, 0.03, at.z + z + 0.2, row == 0 ? kGreen : kOrange);
        }
        block(m, P(0, -0.1, 3.42), d, 1.8, 0.05, at.z + 3.68, kBlue); // header band with the clock
        round(m, P(0.68, -0.16, 3.48), 0.13, 0.13, at.z + 3.62, 12, kWhite);
        block(m, P(0, 0, 3.62), d, 0.25, 0.5, at.z + 3.95, kDark); // solar panel on top
        block(m, P(-1.55, 0, 0.55), d, 0.1, 0.55, at.z + 2.6, kBlue); // stop flag beside it
        round(m, P(-1.55, 0, 0), 0.07, 0.06, at.z + 2.7, 6, kSteel);
    } else if (k.kind == "carro") { // Viareggio Carnival float on the Viali a Mare, tribune, masked crowd, confetti
        const int theme = static_cast<int>(k.size2) % 3;
        const Paint main = theme == 0 ? kRed : theme == 1 ? kBlue : kGreen;
        const Paint second = theme == 0 ? kYellow : theme == 1 ? kOrange : kYellow;
        block(m, P(0, 0, 0.7), d, 13, 2.6, at.z + 2.2, main); // the float base, papier-mache
        block(m, P(0, 0, 2.2), d, 11.5, 2.3, at.z + 3.6, second);
        for (const double y : {-4.5, 4.5})
            for (const int s : {-1, 1}) round(m, P(s * 2.2, y, 0.7), 0.7, 0.7, at.z + 0.77, 12, kBlack);
        // the great figure: Burlamacco-like head, hat, arms, moving parts
        round(m, P(0, 2.5, 5.4), 2.5, 2.5, at.z + 9.6, 18, kSand);
        round(m, P(-0.95, 4.75, 7.4), 0.42, 0.42, at.z + 8.1, 10, kWhite), round(m, P(0.95, 4.75, 7.4), 0.42, 0.42, at.z + 8.1, 10, kWhite);
        round(m, P(-0.95, 5.1, 7.55), 0.18, 0.18, at.z + 7.95, 8, kBlack), round(m, P(0.95, 5.1, 7.55), 0.18, 0.18, at.z + 7.95, 8, kBlack);
        round(m, P(0, 5.0, 6.6), 0.45, 0.45, at.z + 7.1, 10, kRed); // nose
        block(m, P(0, 4.9, 5.9), d, 0.32, 1.15, at.z + 6.25, kRed); // smile
        round(m, P(0, 2.5, 9.55), 2.7, 2.7, at.z + 9.85, 18, kRed); // hat brim
        round(m, P(0, 2.5, 9.8), 1.75, 1.35, at.z + 12.2, 16, kWhite);
        block(m, P(0, 2.5, 10.15), d, 0.55, 1.8, at.z + 10.75, kRed);
        for (const int s : {-1, 1}) {
            bar(m, P(s * 2.2, 1.5, 5.2), P(s * 5.6, 3.4, 8.2), 0.55, main); // arms raised
            round(m, P(s * 5.9, 3.6, 8.0), 0.75, 0.75, at.z + 8.85, 10, kSand);
        }
        block(m, P(0, -3.5, 3.6), d, 4.5, 2.0, at.z + 7.6, second); // rear tower / second figure base
        round(m, P(0, -3.5, 7.4), 1.55, 1.55, at.z + 10.2, 16, kSand);
        round(m, P(0, -3.5, 10.1), 1.7, 1.7, at.z + 10.4, 16, main);
        for (int i = 0; i < 10; ++i) { // masked figures dancing on the float
            const double x = -2.0 + (i % 2) * 4.0, y = -5.5 + (i / 2) * 2.7;
            block(m, P(x, y, 3.6), d, 0.24, 0.24, at.z + 5.0, i % 2 ? second : main);
            round(m, P(x, y, 5.0), 0.2, 0.2, at.z + 5.4, 8, kWhite);
        }
        block(m, P(0, 8.6, 0.45), d, 1.0, 1.05, at.z + 2.5, kGreen); // tractor pulling it
        block(m, P(0, 8.6, 2.5), d, 0.8, 0.8, at.z + 3.5, kGlass);
        for (const int s : {-1, 1}) {
            round(m, P(s * 0.95, 7.8, 0.8), 0.8, 0.8, at.z + 0.87, 10, kBlack);
            round(m, P(s * 0.8, 10.1, 0.5), 0.5, 0.5, at.z + 0.56, 8, kBlack);
        }
        bar(m, P(0, 7.4, 0.8), P(0, 6.4, 0.9), 0.12, kDark); // tow bar
        // tribune on the pavement, crowd in masks, barriers, confetti everywhere
        for (int row = 0; row < 4; ++row) block(m, P(-8.6 - row * 1.15, 0, 0.25 + row * 0.62), d, 15, 0.55, at.z + 0.85 + row * 0.62, kSteel);
        constexpr Paint kCrowd[6] = {kRed, kBlue, kGreen, kYellow, kOrange, kWhite};
        for (int i = 0; i < 42; ++i) {
            const bool tribune = i < 24;
            const double x = tribune ? -8.6 - (i / 8) * 1.15 : 5.2 + (i % 3) * 1.5;
            const double y = -8.5 + (i % 8) * 2.4 + ((i * 37) % 10) * 0.08;
            const double z = tribune ? 0.85 + (i / 8) * 0.62 : 0;
            block(m, P(x, y, z), d, 0.22, 0.22, at.z + z + 1.34, kCrowd[i % 6]);
            round(m, P(x, y, z + 1.38), 0.17, 0.17, at.z + z + 1.72, 8, kWhite); // mask
        }
        for (int i = 0; i < 9; ++i) { // barriers along the corso
            const double y = -12 + i * 3.0;
            block(m, P(4.3, y, 0.55), d, 0.08, 1.45, at.z + 1.15, kSteel);
            block(m, P(4.3, y, 0.12), d, 0.5, 0.08, at.z + 0.65, kSteel);
        }
        for (int i = 0; i < 60; ++i) { // confetti on the ground
            const double x = -6 + ((i * 53) % 130) / 10.0, y = -13 + ((i * 71) % 260) / 10.0;
            quad(m, P(x, y, 0.05), P(x + 0.32, y, 0.05), P(x + 0.32, y + 0.22, 0.05), P(x, y + 0.22, 0.05), kCrowd[i % 6]);
        }
    } else if (k.kind == "lago") { // Torre del Lago: pineta, lake, boats, jetty, Puccini open-air theatre
        quad(m, P(-16, -20, 0.05), P(16, -20, 0.05), P(16, 20, 0.05), P(-16, 20, 0.05), kBlue); // the lake
        quad(m, P(-16, -20, 0.09), P(16, -20, 0.09), P(16, 20, 0.09), P(-16, 20, 0.09), kGlass);
        for (int i = 0; i < 14; ++i) { // umbrella pines of the pineta along the shore
            const double x = -19.5 + (i % 2) * 2.5, y = -19 + i * 2.9;
            bar(m, P(x, y, 0), P(x + 0.7, y, 7.5), 0.28, kWood);
            round(m, P(x + 0.7, y, 7.3), 3.4, 1.1, at.z + 9.2, 14, kGreen, false);
            round(m, P(x + 0.7, y, 8.6), 2.5, 0.8, at.z + 10.0, 12, kGreen, false);
        }
        const auto boat = [&](double x, double y, double turn, Paint paint, bool sail) {
            const V2d cd{std::cos(turn), std::sin(turn)};
            block(m, P(x, y, 0.12), cd, 2.6, 0.85, at.z + 0.85, paint); // hull
            block(m, P(x, y + 2.75, 0.3), cd, 0.65, 0.5, at.z + 0.9, paint); // bow
            block(m, P(x, y, 0.85), cd, 1.7, 0.65, at.z + 1.0, kWhite);
            if (sail) {
                bar(m, P(x, y + 0.4, 0.9), P(x, y + 0.4, 6.4), 0.07, kSteel);
                quad(m, P(x, y + 0.4, 6.3), P(x, y + 0.4, 1.2), P(x, y - 2.3, 1.2), P(x, y - 2.3, 1.2), kWhite);
                quad(m, P(x, y + 0.55, 5.6), P(x, y + 0.55, 1.2), P(x, y + 2.5, 1.2), P(x, y + 2.5, 1.2), kRed);
            } else {
                block(m, P(x, y - 0.4, 1.0), cd, 1.15, 0.6, at.z + 2.0, kWhite); // cabin
                block(m, P(x, y - 0.4, 1.55), cd, 1.0, 0.62, at.z + 1.95, kGlass);
            }
        };
        boat(-6, -11, 0.3, kWhite, true), boat(3, -4, -0.4, kBlue, true), boat(-2, 7, 0.15, kRed, false), boat(8, 12, -0.25, kWhite, false), boat(9, -14, 0.5, kGreen, true);
        for (int i = 0; i < 7; ++i) block(m, P(-13.5 + i * 1.7, 2.5, 0.35), d, 0.14, 0.8, at.z + 0.55, kWood); // jetty planks
        for (const double x : {-13.5, -9.5, -5.5})
            for (const int s : {-1, 1}) round(m, P(x, 2.5 + s * 0.75, -0.2), 0.11, 0.11, at.z + 0.75, 6, kWood);
        // Puccini open-air theatre on the shore: stage, backdrop, rows of seats
        block(m, P(13.5, -3, 0.1), d, 7.5, 2.6, at.z + 1.1, kConcrete);
        block(m, P(15.9, -3, 1.1), d, 7.5, 0.35, at.z + 7.6, kBlue);
        block(m, P(15.9, -3, 6.9), d, 7.5, 0.4, at.z + 7.65, kYellow);
        for (int row = 0; row < 5; ++row)
            for (int i = 0; i < 9; ++i) block(m, P(10.6 - row * 0.95, -6.6 + i * 0.9, 0.25 + row * 0.42), d, 0.32, 0.32, at.z + 0.75 + row * 0.42, kRed);
        for (int i = 0; i < 12; ++i) { // reeds at the water edge
            const double y = -18 + i * 3.2;
            bar(m, P(-15.6, y, 0), P(-15.3, y + 0.3, 1.9), 0.05, kGreen);
            round(m, P(-15.3, y + 0.3, 1.85), 0.11, 0.11, at.z + 2.25, 6, kWood);
        }
    } else if (k.kind == "sagra") { // village festa: long tables, food stalls, band, procession
        for (int row = 0; row < 3; ++row) { // tavolate with benches, people eating
            const double x = -7 + row * 5.2;
            block(m, P(x, 0, 0.72), d, 13, 0.75, at.z + 0.8, kWhite);
            for (const int s : {-1, 1}) block(m, P(x + s * 1.05, 0, 0.42), d, 13, 0.28, at.z + 0.5, kWood);
            for (int i = 0; i < 10; ++i) {
                const double y = -5.8 + i * 1.3, side = i % 2 ? 1.05 : -1.05;
                block(m, P(x + side, y, 0.5), d, 0.22, 0.22, at.z + 1.28, i % 3 ? kBlue : kRed);
                round(m, P(x + side, y, 1.32), 0.17, 0.17, at.z + 1.66, 8, kSand);
                round(m, P(x, y + 0.4, 0.82), 0.2, 0.2, at.z + 0.88, 8, kWhite); // plates
            }
        }
        for (int i = 0; i < 3; ++i) { // food stalls: porchetta, fritto, vino
            const double y = -8 + i * 8.0;
            block(m, P(8.5, y, 0.1), d, 3.4, 1.5, at.z + 2.5, kWhite);
            block(m, P(8.5, y, 2.5), d, 3.8, 1.9, at.z + 3.1, i == 1 ? kGreen : kRed);
            block(m, P(6.95, y, 1.0), d, 3.0, 0.1, at.z + 2.0, kDark);
            for (int j = 0; j < 4; ++j) block(m, P(7.0, y - 1.2 + j * 0.8, 2.05), d, 0.3, 0.18, at.z + 2.5, kYellow);
        }
        block(m, P(0, 13.5, 0.1), d, 4.5, 6.5, at.z + 1.0, kWood); // band stage
        block(m, P(0, 16.6, 1.0), d, 4.5, 0.25, at.z + 4.6, kBlue);
        for (int i = 0; i < 8; ++i) { // the band with brass
            const double x = -5 + (i % 4) * 3.3, y = 12.3 + (i / 4) * 2.2;
            block(m, P(x, y, 1.0), d, 0.22, 0.22, at.z + 2.34, kBlue);
            round(m, P(x, y, 2.38), 0.17, 0.17, at.z + 2.72, 8, kSand);
            bar(m, P(x, y - 0.25, 2.25), P(x, y - 1.15, 2.35), 0.09, kYellow); // trumpet/trombone
            round(m, P(x, y - 1.3, 2.28), 0.24, 0.24, at.z + 2.5, 10, kYellow);
        }
        for (int i = 0; i < 10; ++i) { // procession with banner and candles
            const double y = -15.5 + i * 1.5;
            block(m, P(-11.5, y, 0), d, 0.22, 0.22, at.z + 1.34, i < 2 ? kWhite : kDark);
            round(m, P(-11.5, y, 1.38), 0.17, 0.17, at.z + 1.72, 8, kSand);
            bar(m, P(-11.1, y, 0.9), P(-11.1, y, 1.75), 0.035, kWhite);
            round(m, P(-11.1, y, 1.78), 0.09, 0.09, at.z + 1.95, 6, kYellow);
        }
        for (const int s : {-1, 1}) bar(m, P(-12.3, -16.5 + (s > 0 ? 3 : 0), 0), P(-12.3, -16.5 + (s > 0 ? 3 : 0), 3.4), 0.06, kWood);
        block(m, P(-12.3, -15, 1.7), d, 3.0, 0.07, at.z + 3.35, kRed); // procession banner
        for (int i = 0; i < 6; ++i) { // bunting strings over the square
            const double y = -12.5 + i * 5.0;
            for (int j = 0; j < 12; ++j) {
                const double x = -11 + j * 2.0;
                quad(m, P(x, y, 5.6 - 0.5 * (1 - (x / 11) * (x / 11))), P(x + 0.7, y, 5.55 - 0.5 * (1 - (x / 11) * (x / 11))),
                     P(x + 0.35, y, 4.9 - 0.5 * (1 - (x / 11) * (x / 11))), P(x + 0.35, y, 4.9 - 0.5 * (1 - (x / 11) * (x / 11))),
                     j % 3 ? kRed : kGreen);
            }
        }
    } else if (k.kind == "casello") { // A11/A12 toll station: lanes, booths, Telepass, barriers, canopy
        quad(m, P(-13, -16, 0.05), P(13, -16, 0.05), P(13, 16, 0.05), P(-13, 16, 0.05), kConcrete);
        for (int lane = 0; lane < 5; ++lane) {
            const double x = -9.6 + lane * 4.8;
            quad(m, P(x - 1.7, -16, 0.08), P(x + 1.7, -16, 0.08), P(x + 1.7, 16, 0.08), P(x - 1.7, 16, 0.08), kDark);
            for (const int s : {-1, 1}) quad(m, P(x + s * 1.55, -16, 0.11), P(x + s * 1.7, -16, 0.11), P(x + s * 1.7, 16, 0.11), P(x + s * 1.55, 16, 0.11), kWhite);
            if (lane < 4) { // booth between lanes
                block(m, P(x + 2.4, 0, 0.25), d, 3.6, 0.85, at.z + 2.9, kWhite);
                block(m, P(x + 2.4, 0, 1.5), d, 3.2, 0.87, at.z + 2.55, kGlass);
                block(m, P(x + 2.4, 0, 2.9), d, 3.9, 1.05, at.z + 3.25, kBlue);
            }
            const bool telepass = lane == 0 || lane == 4;
            bar(m, P(x - 1.7, 5.5, 1.0), P(x + (telepass ? 1.7 : 0.4), 5.5, telepass ? 4.6 : 1.0), 0.09, telepass ? kGreen : kRed); // barrier, up for Telepass
            round(m, P(x, -6, 0), 0.09, 0.07, at.z + 5.4, 6, kSteel); // lane sign pole
            block(m, P(x, -6, 4.35), d, 1.5, 0.08, at.z + 5.45, telepass ? kYellow : kBlue);
            if (telepass) block(m, P(x, -6.08, 4.7), d, 1.1, 0.04, at.z + 5.1, kBlack); // TELEPASS band
            for (int i = 0; i < 4; ++i) round(m, P(x - 1.9, -13 + i * 3.2, 0), 0.3, 0.05, at.z + 0.72, 8, kOrange); // cones
        }
        for (const int s : {-1, 1}) for (const double y : {-7.0, 7.0}) round(m, P(s * 12.4, y, 0), 0.22, 0.18, at.z + 7.6, 8, kSteel);
        block(m, P(0, 0, 7.35), d, 15, 13.2, at.z + 7.95, kBlue); // great canopy
        block(m, P(0, -7.6, 6.4), d, 1.05, 12.8, at.z + 7.4, kGreen); // motorway sign band
        block(m, P(-6, -7.68, 6.65), d, 0.62, 1.7, at.z + 7.15, kWhite);
        block(m, P(6, -7.68, 6.65), d, 0.62, 1.7, at.z + 7.15, kWhite);
        // a car and a truck paying, one leaving
        block(m, P(-4.8, -1, 0.35), d, 2.05, 0.88, at.z + 1.02, kRed);
        block(m, P(-4.8, -1.15, 1.02), d, 1.05, 0.8, at.z + 1.52, kGlass);
        block(m, P(4.8, 1, 0.5), d, 2.2, 1.15, at.z + 3.2, kWhite);
        block(m, P(4.8, 4.2, 0.65), d, 1.0, 1.1, at.z + 2.7, kBlue);
        block(m, P(-9.6, 10, 0.35), d, 2.05, 0.88, at.z + 1.02, kSteel);
        block(m, P(-9.6, 9.85, 1.02), d, 1.05, 0.8, at.z + 1.52, kGlass);
    } else if (k.kind == "porto") { // Darsena: quay, fishing boats, nets, crates, lighthouse, fish market
        quad(m, P(-18, -22, 0.05), P(6, -22, 0.05), P(6, 22, 0.05), P(-18, 22, 0.05), kBlue); // harbour water
        quad(m, P(-18, -22, 0.09), P(6, -22, 0.09), P(6, 22, 0.09), P(-18, 22, 0.09), kGlass);
        block(m, P(9, 0, 0.1), d, 44, 3.2, at.z + 1.0, kConcrete); // quay
        for (int i = 0; i < 9; ++i) round(m, P(6.4, -20 + i * 5.0, 1.0), 0.28, 0.28, at.z + 1.75, 8, kDark); // bollards
        const auto peschereccio = [&](double x, double y, Paint paint) {
            block(m, P(x, y, 0.15), d, 9.5, 1.7, at.z + 1.9, paint); // hull
            block(m, P(x, y + 5.4, 0.5), d, 1.7, 1.15, at.z + 2.0, paint); // bow
            block(m, P(x, y, 1.9), d, 8.6, 1.55, at.z + 2.15, kWhite);
            block(m, P(x, y + 1.8, 2.15), d, 2.2, 1.25, at.z + 4.3, kWhite); // wheelhouse
            block(m, P(x, y + 1.8, 3.45), d, 2.0, 1.27, at.z + 4.05, kGlass);
            bar(m, P(x, y - 1.2, 2.1), P(x, y - 1.2, 8.6), 0.1, kWood); // mast
            bar(m, P(x, y - 1.2, 8.4), P(x, y + 4.8, 2.2), 0.035, kDark);
            bar(m, P(x, y - 1.2, 8.4), P(x, y - 4.9, 2.2), 0.035, kDark);
            for (const int s : {-1, 1}) bar(m, P(x, y - 1.2, 6.8), P(x + s * 3.4, y - 2.6, 3.4), 0.07, kSteel); // outriggers
            round(m, P(x, y - 3.6, 2.15), 1.05, 1.05, at.z + 3.1, 12, kGreen); // net drum
            for (int i = 0; i < 5; ++i) round(m, P(x - 1.85, y - 4 + i * 2.0, 1.15), 0.34, 0.34, at.z + 1.85, 8, kBlack); // tyre fenders
            for (const int s : {-1, 1}) block(m, P(x + s * 0.7, y + 1.8, 4.35), d, 0.32, 0.3, at.z + 4.7, kOrange);
        };
        peschereccio(1.5, -13, kBlue), peschereccio(1.5, 0, kRed), peschereccio(1.5, 13, kGreen), peschereccio(-9, -6, kWhite), peschereccio(-9, 9, kBlue);
        for (int i = 0; i < 12; ++i) { // fish crates stacked on the quay
            const double x = 8.6 + (i % 3) * 1.15, y = -15 + (i / 3) * 7.5;
            block(m, P(x, y, 1.0), d, 0.75, 0.5, at.z + 1.42, i % 2 ? kBlue : kWhite);
            block(m, P(x, y, 1.42), d, 0.75, 0.5, at.z + 1.84, i % 2 ? kWhite : kBlue);
        }
        for (int i = 0; i < 6; ++i) { // nets drying on frames, fishermen mending them
            const double y = -16 + i * 6.4;
            for (const int s : {-1, 1}) bar(m, P(11.8, y + s * 1.8, 1.0), P(11.8, y + s * 1.8, 3.3), 0.06, kWood);
            quad(m, P(11.8, y - 1.8, 3.25), P(11.8, y + 1.8, 3.25), P(11.8, y + 1.8, 1.25), P(11.8, y - 1.8, 1.25), kGreen);
            block(m, P(12.7, y, 1.0), d, 0.22, 0.22, at.z + 2.34, kYellow);
            round(m, P(12.7, y, 2.38), 0.17, 0.17, at.z + 2.72, 8, kSand);
        }
        block(m, P(13.5, 17, 1.0), d, 6.5, 3.0, at.z + 4.6, kWhite); // fish market hall
        block(m, P(13.5, 17, 4.6), d, 7.0, 3.5, at.z + 5.5, kBlue);
        block(m, P(10.4, 17, 1.6), d, 5.6, 0.12, at.z + 3.9, kDark);
        round(m, P(-15.5, 19, 0), 1.5, 1.05, at.z + 11.5, 14, kWhite); // lighthouse
        for (int i = 0; i < 3; ++i) round(m, P(-15.5, 19, 2.2 + i * 3.4), 1.42 - i * 0.13, 1.42 - i * 0.13, at.z + 3.9 + i * 3.4, 14, kRed);
        round(m, P(-15.5, 19, 11.5), 0.85, 0.85, at.z + 12.7, 12, kGlass);
        round(m, P(-15.5, 19, 12.7), 1.0, 0.08, at.z + 13.8, 12, kRed);
        for (int i = 0; i < 8; ++i) { // gulls over the harbour
            const double x = -12 + i * 2.6, y = -14 + (i * 37 % 26), z = 9.5 + (i % 3);
            bar(m, P(x - 0.85, y, z), P(x, y, z + 0.3), 0.045, kWhite);
            bar(m, P(x, y, z + 0.3), P(x + 0.85, y, z), 0.045, kWhite);
        }
    } else if (k.kind == "aeroporto") { // airport: runway, terminal, tower, a plane taking off
        quad(m, P(-7, -34, 0.05), P(7, -34, 0.05), P(7, 34, 0.05), P(-7, 34, 0.05), kDark); // runway
        for (int i = 0; i < 12; ++i) quad(m, P(-0.35, -32 + i * 5.8, 0.09), P(0.35, -32 + i * 5.8, 0.09), P(0.35, -29.2 + i * 5.8, 0.09), P(-0.35, -29.2 + i * 5.8, 0.09), kWhite);
        for (int i = 0; i < 6; ++i) quad(m, P(-5.6 + i * 1.9, -33.4, 0.09), P(-4.5 + i * 1.9, -33.4, 0.09), P(-4.5 + i * 1.9, -28.5, 0.09), P(-5.6 + i * 1.9, -28.5, 0.09), kWhite); // threshold
        for (int i = 0; i < 14; ++i)
            for (const int s : {-1, 1}) round(m, P(s * 7.6, -32 + i * 5.0, 0.1), 0.16, 0.16, at.z + 0.42, 6, kYellow); // runway lights
        const auto plane = [&](double x, double y, double z, double climb, Paint paint) {
            const V2d up{0, std::cos(climb)}, fwd{0, 1};
            (void)up; (void)fwd;
            block(m, P(x, y, z), d, 11, 1.55, at.z + z + 3.1, kWhite); // fuselage
            block(m, P(x, y + 11.8, z + climb * 11), d, 1.8, 1.25, at.z + z + climb * 11 + 2.7, kWhite); // nose up
            block(m, P(x, y, z + 1.9), d, 10.2, 1.57, at.z + z + 2.45, kGlass); // windows band
            block(m, P(x, y, z + 0.65), d, 10.2, 1.57, at.z + z + 1.25, paint); // livery stripe
            for (const int s : {-1, 1}) {
                quad(m, P(x + s * 1.2, y + 1.5, z + 1.5), P(x + s * 10.5, y - 2.6, z + 2.5), P(x + s * 10.5, y - 4.1, z + 2.5), P(x + s * 1.2, y - 1.6, z + 1.5), kWhite); // wing
                round(m, P(x + s * 4.6, y + 0.4, z + 0.35), 0.95, 0.95, at.z + z + 1.55, 12, paint); // engine
                quad(m, P(x + s * 0.7, y - 10.6, z + 2.6), P(x + s * 4.6, y - 12.4, z + 3.1), P(x + s * 4.6, y - 13.3, z + 3.1), P(x + s * 0.7, y - 12.2, z + 2.6), kWhite);
            }
            quad(m, P(x, y - 10.4, z + 2.9), P(x, y - 12.8, z + 8.6), P(x, y - 14.2, z + 8.6), P(x, y - 12.6, z + 2.9), paint); // tail fin
            if (z < 2)
                for (const double wy : {y + 8.5, y - 1.5})
                    for (const int s : {-1, 1}) round(m, P(x + s * 0.8, wy, 0.45), 0.45, 0.45, at.z + 0.52, 8, kBlack); // gear down
        };
        plane(0, 6, 7.5, 0.32, kBlue);    // taking off, nose up, gear up
        plane(0, -22, 0.4, 0.0, kRed);    // on the runway, next to go
        block(m, P(15, -6, 0.1), d, 17, 4.2, at.z + 6.2, kWhite); // terminal
        block(m, P(15, -6, 6.2), d, 17.6, 4.8, at.z + 7.0, kBlue);
        block(m, P(10.7, -6, 1.2), d, 15.5, 0.14, at.z + 5.4, kGlass);
        for (int i = 0; i < 4; ++i) block(m, P(11.8, -12.5 + i * 4.4, 2.6), d, 0.5, 1.6, at.z + 3.4, kSteel); // jet bridges
        round(m, P(17.5, 10, 0), 1.5, 1.1, at.z + 15.5, 12, kWhite); // control tower
        round(m, P(17.5, 10, 15.5), 2.3, 2.3, at.z + 17.6, 14, kGlass);
        round(m, P(17.5, 10, 17.6), 2.5, 0.25, at.z + 18.3, 14, kBlue);
        bar(m, P(17.5, 10, 18.3), P(17.5, 10, 20.6), 0.07, kSteel);
        block(m, P(13, 12, 0.1), d, 5.5, 2.6, at.z + 4.4, kSteel); // hangar
        block(m, P(10.35, 12, 0.4), d, 4.8, 0.12, at.z + 4.1, kDark);
        for (int i = 0; i < 5; ++i) { // luggage carts and a fuel truck on the apron
            block(m, P(9.5, -14 + i * 3.4, 0.35), d, 1.15, 0.8, at.z + 1.35, kWhite);
            block(m, P(9.5, -14 + i * 3.4, 1.35), d, 1.0, 0.7, at.z + 1.95, i % 2 ? kRed : kBlue);
        }
    } else if (k.kind == "stalliblu") { // Mover Viareggio paid parking: blue stalls, parcometro, P sign
        for (int i = 0; i < 8; ++i) { // blue-lined stalls in a row
            const double y = -17.5 + i * 5.0;
            quad(m, P(-2.4, y, 0.06), P(2.4, y, 0.06), P(2.4, y + 4.6, 0.06), P(-2.4, y + 4.6, 0.06), kDark);
            for (const double x : {-2.4, 2.4}) quad(m, P(x - 0.09, y, 0.1), P(x + 0.09, y, 0.1), P(x + 0.09, y + 4.6, 0.1), P(x - 0.09, y + 4.6, 0.1), kBlue);
            quad(m, P(-2.4, y, 0.1), P(2.4, y, 0.1), P(2.4, y + 0.18, 0.1), P(-2.4, y + 0.18, 0.1), kBlue);
            if (i % 3 != 2) { // a parked car in most stalls
                const Paint paint = i % 4 == 0 ? kRed : i % 4 == 1 ? kWhite : i % 4 == 2 ? kBlue : kSteel;
                block(m, P(0, y + 2.3, 0.3), d, 4.1, 0.85, at.z + 0.98, paint);
                block(m, P(0, y + 2.15, 0.98), d, 2.0, 0.78, at.z + 1.48, kGlass);
                for (const double wy : {y + 0.9, y + 3.7})
                    for (const int s : {-1, 1}) round(m, P(s * 0.82, wy, 0.32), 0.32, 0.32, at.z + 0.38, 8, kBlack);
            }
        }
        // parcometro Mover with solar panel and ticket slot
        block(m, P(3.4, 0, 0), d, 0.55, 0.42, at.z + 1.55, kBlue);
        block(m, P(3.4, -0.24, 0.95), d, 0.42, 0.05, at.z + 1.42, kGlass);
        block(m, P(3.4, -0.24, 0.62), d, 0.3, 0.05, at.z + 0.78, kWhite);
        quad(m, P(3.05, -0.3, 1.72), P(3.75, -0.3, 1.72), P(3.75, 0.3, 1.95), P(3.05, 0.3, 1.95), kDark);
        // blue P sign with zone band
        round(m, P(3.4, -9, 0), 0.07, 0.07, at.z + 3.1, 6, kSteel);
        block(m, P(3.4, -9, 2.15), d, 0.95, 0.07, at.z + 3.1, kBlue);
        block(m, P(3.4, -9.06, 2.42), d, 0.55, 0.04, at.z + 2.95, kWhite);
        block(m, P(3.4, -9, 1.55), d, 0.95, 0.07, at.z + 2.1, kWhite);
        block(m, P(3.4, -9.06, 1.72), d, 0.7, 0.04, at.z + 1.95, kBlue);
        // a driver paying at the parcometro, ticket in hand
        block(m, P(3.4, -1.1, 0), d, 0.22, 0.22, at.z + 1.34, kRed);
        round(m, P(3.4, -1.1, 1.38), 0.17, 0.17, at.z + 1.72, 8, kSand);
        block(m, P(3.15, -0.75, 1.05), d, 0.28, 0.04, at.z + 1.25, kWhite);
    } else if (k.kind == "stallibianchi") { // free white stalls: no parcometro, just the white lines
        for (int i = 0; i < 8; ++i) {
            const double y = -17.5 + i * 5.0;
            quad(m, P(-2.4, y, 0.06), P(2.4, y, 0.06), P(2.4, y + 4.6, 0.06), P(-2.4, y + 4.6, 0.06), kDark);
            for (const double x : {-2.4, 2.4}) quad(m, P(x - 0.09, y, 0.1), P(x + 0.09, y, 0.1), P(x + 0.09, y + 4.6, 0.1), P(x - 0.09, y + 4.6, 0.1), kWhite);
            quad(m, P(-2.4, y, 0.1), P(2.4, y, 0.1), P(2.4, y + 0.18, 0.1), P(-2.4, y + 0.18, 0.1), kWhite);
            if (i % 4 != 3) {
                const Paint paint = i % 4 == 0 ? kSteel : i % 4 == 1 ? kGreen : kWhite;
                block(m, P(0, y + 2.3, 0.3), d, 4.1, 0.85, at.z + 0.98, paint);
                block(m, P(0, y + 2.15, 0.98), d, 2.0, 0.78, at.z + 1.48, kGlass);
                for (const double wy : {y + 0.9, y + 3.7})
                    for (const int s : {-1, 1}) round(m, P(s * 0.82, wy, 0.32), 0.32, 0.32, at.z + 0.38, 8, kBlack);
            }
        }
        round(m, P(3.4, -9, 0), 0.07, 0.07, at.z + 3.1, 6, kSteel); // plain P sign, no zone band
        block(m, P(3.4, -9, 2.15), d, 0.95, 0.07, at.z + 3.1, kBlue);
        block(m, P(3.4, -9.06, 2.42), d, 0.55, 0.04, at.z + 2.95, kWhite);
    } else if (k.kind == "stalligialli") { // yellow reserved stalls: disabled and law enforcement
        const auto stall = [&](double y, Paint line) {
            quad(m, P(-2.6, y, 0.06), P(2.6, y, 0.06), P(2.6, y + 5.2, 0.06), P(-2.6, y + 5.2, 0.06), kDark);
            for (const double x : {-2.6, 2.6}) quad(m, P(x - 0.11, y, 0.1), P(x + 0.11, y, 0.1), P(x + 0.11, y + 5.2, 0.1), P(x - 0.11, y + 5.2, 0.1), line);
            quad(m, P(-2.6, y, 0.1), P(2.6, y, 0.1), P(2.6, y + 0.22, 0.1), P(-2.6, y + 0.22, 0.1), line);
            quad(m, P(-2.6, y + 4.98, 0.1), P(2.6, y + 4.98, 0.1), P(2.6, y + 5.2, 0.1), P(-2.6, y + 5.2, 0.1), line);
            for (int i = 0; i < 4; ++i) // yellow hatching at the side
                quad(m, P(2.75, y + 0.4 + i * 1.25, 0.09), P(3.55, y + 1.05 + i * 1.25, 0.09), P(3.55, y + 1.35 + i * 1.25, 0.09), P(2.75, y + 0.7 + i * 1.25, 0.09), kYellow);
        };
        // disabled stall: blue square with white wheelchair symbol painted on the ground
        stall(-11, kYellow);
        quad(m, P(-1.15, -8.6, 0.11), P(1.15, -8.6, 0.11), P(1.15, -6.3, 0.11), P(-1.15, -6.3, 0.11), kBlue);
        round(m, P(-0.25, -7.15, 0.13), 0.62, 0.62, at.z + 0.16, 14, kWhite); // wheel
        round(m, P(-0.25, -7.15, 0.17), 0.42, 0.42, at.z + 0.19, 14, kBlue);
        quad(m, P(-0.32, -7.5, 0.13), P(-0.05, -7.5, 0.13), P(0.35, -6.55, 0.13), P(0.1, -6.55, 0.13), kWhite); // back and leg
        round(m, P(0.05, -6.45, 0.13), 0.24, 0.24, at.z + 0.16, 10, kWhite); // head
        block(m, P(0, -9.9, 0.3), d, 3.9, 0.85, at.z + 0.98, kSteel); // car with disabled badge
        block(m, P(0, -10.05, 0.98), d, 1.9, 0.78, at.z + 1.48, kGlass);
        block(m, P(0.55, -9.0, 1.05), d, 0.42, 0.05, at.z + 1.42, kBlue);
        // law-enforcement stall: police car, blue with white stripe and light bar
        stall(-4.5, kYellow);
        block(m, P(0, -2.0, 0.3), d, 4.3, 0.88, at.z + 1.0, kBlue);
        block(m, P(0, -2.0, 0.62), d, 4.32, 0.9, at.z + 0.86, kWhite);
        block(m, P(0, -2.15, 1.0), d, 2.1, 0.8, at.z + 1.52, kGlass);
        block(m, P(0, -2.15, 1.54), d, 0.5, 1.15, at.z + 1.78, kDark); // light bar
        block(m, P(-0.42, -2.15, 1.56), d, 0.46, 0.5, at.z + 1.76, kBlue);
        block(m, P(0.42, -2.15, 1.56), d, 0.46, 0.5, at.z + 1.76, kRed);
        for (const double wy : {-3.5, -0.5})
            for (const int s : {-1, 1}) round(m, P(s * 0.85, wy, 0.33), 0.33, 0.33, at.z + 0.39, 8, kBlack);
        // second reserved stall empty, with the upright signs
        stall(2.0, kYellow);
        round(m, P(3.6, -8.5, 0), 0.07, 0.07, at.z + 3.1, 6, kSteel);
        block(m, P(3.6, -8.5, 2.15), d, 0.95, 0.07, at.z + 3.1, kBlue); // disabled sign
        block(m, P(3.6, -8.56, 2.4), d, 0.55, 0.04, at.z + 2.95, kWhite);
        round(m, P(3.6, -1.8, 0), 0.07, 0.07, at.z + 3.1, 6, kSteel);
        block(m, P(3.6, -1.8, 2.15), d, 0.95, 0.07, at.z + 3.1, kWhite); // reserved sign
        block(m, P(3.6, -1.86, 2.55), d, 0.7, 0.04, at.z + 2.8, kBlue);
        block(m, P(3.6, -1.86, 2.25), d, 0.7, 0.04, at.z + 2.45, kRed);
    } else if (k.kind == "terminal") { // bus terminal bays like Piazza D'Azeglio: numbered stalli per line
        quad(m, P(-16, -30, 0.05), P(16, -30, 0.05), P(16, 30, 0.05), P(-16, 30, 0.05), kConcrete);
        for (int bay = 0; bay < 9; ++bay) { // stalli 1-9, sawtooth bays along the platform
            const double y = -26.4 + bay * 6.6;
            quad(m, P(-13, y, 0.08), P(9, y, 0.08), P(9, y + 5.4, 0.08), P(-13, y + 5.4, 0.08), kDark);
            for (const double yy : {y, y + 5.4})
                quad(m, P(-13, yy - 0.11, 0.11), P(9, yy - 0.11, 0.11), P(9, yy + 0.11, 0.11), P(-13, yy + 0.11, 0.11), kYellow);
            // bay number painted on the ground: white plate with dark bars for the digit
            quad(m, P(6.2, y + 1.7, 0.12), P(8.2, y + 1.7, 0.12), P(8.2, y + 3.7, 0.12), P(6.2, y + 3.7, 0.12), kWhite);
            for (int bar_i = 0; bar_i <= bay % 3; ++bar_i)
                quad(m, P(6.55 + bar_i * 0.5, y + 2.05, 0.14), P(6.85 + bar_i * 0.5, y + 2.05, 0.14),
                     P(6.85 + bar_i * 0.5, y + 3.35, 0.14), P(6.55 + bar_i * 0.5, y + 3.35, 0.14), kDark);
            if (bay % 3 != 2) { // a bus waiting in most bays, era livery
                block(m, P(-2, y + 2.7, 0.35), d, 11.5, 1.28, at.z + 3.05, col());
                block(m, P(-2, y + 2.7, 1.65), d, 10.6, 1.3, at.z + 2.65, kGlass);
                block(m, P(3.85, y + 2.7, 2.15), d, 0.95, 1.05, at.z + 2.95, kDark); // destination box
                block(m, P(3.9, y + 2.7, 2.3), d, 0.7, 0.06, at.z + 2.8, kYellow);
                for (const double wx : {-5.8, 2.2})
                    for (const int s : {-1, 1}) round(m, P(wx, y + 2.7 + s * 1.28, 0.5), 0.5, 0.5, at.z + 0.56, 10, kBlack);
            }
            // stallo sign pole with number plate
            round(m, P(10.6, y + 2.7, 0), 0.08, 0.08, at.z + 3.4, 6, kSteel);
            block(m, P(10.6, y + 2.7, 2.5), d, 1.0, 0.08, at.z + 3.4, kBlue);
            block(m, P(10.6, y + 2.63, 2.72), d, 0.6, 0.04, at.z + 3.18, kWhite);
        }
        block(m, P(12.6, 0, 0.15), d, 58, 2.6, at.z + 0.35, kConcrete); // platform
        for (int i = 0; i < 6; ++i) { // shelter posts and roof over the platform
            round(m, P(13.6, -25 + i * 10.0, 0.35), 0.09, 0.09, at.z + 3.6, 6, kSteel);
        }
        block(m, P(12.6, 0, 3.55), d, 58, 3.4, at.z + 3.85, kBlue);
        for (int i = 0; i < 5; ++i) // benches and waiting passengers
            block(m, P(13.2, -20 + i * 10.0, 0.55), d, 2.6, 0.5, at.z + 0.95, kWood);
        for (int i = 0; i < 14; ++i) {
            const double y = -24 + i * 3.7;
            block(m, P(11.9, y, 0.35), d, 0.22, 0.22, at.z + 1.69, i % 3 ? kBlue : kRed);
            round(m, P(11.9, y, 1.73), 0.17, 0.17, at.z + 2.07, 8, kSand);
        }
        // big timetable board: Viareggio P.za D'Azeglio departures with stallo column
        for (const int s : {-1, 1}) round(m, P(14.8, s * 2.6, 0), 0.09, 0.09, at.z + 3.2, 6, kSteel);
        block(m, P(14.8, 0, 1.1), d, 5.6, 0.14, at.z + 3.2, kWhite);
        block(m, P(14.8, 0, 2.75), d, 5.6, 0.16, at.z + 3.2, kBlue);
        for (int i = 0; i < 7; ++i)
            block(m, P(14.8, 0, 1.3 + i * 0.2), d, 5.0, 0.16, at.z + 1.4 + i * 0.2, i % 2 ? kSteel : kWhite);
    } else if (k.kind == "palina") { // AT stop sign like P.za D'Azeglio + yellow BUS bay marking
        // BUS written in yellow on the road, with the dashed yellow bay line
        for (int i = 0; i < 5; ++i)
            quad(m, P(-7.5, -13 + i * 6.5, 0.07), P(-7.15, -13 + i * 6.5, 0.07), P(-7.15, -9.5 + i * 6.5, 0.07), P(-7.5, -9.5 + i * 6.5, 0.07), kYellow);
        const auto letter = [&](double y, int kind) { // B=0 U=1 S=2, block letters on the asphalt
            const double x = -5.6, w = 2.6, h = 3.6;
            const auto seg = [&](double x0, double y0, double x1, double y1) {
                quad(m, P(x + x0, y + y0, 0.09), P(x + x1, y + y0, 0.09), P(x + x1, y + y1, 0.09), P(x + x0, y + y1, 0.09), kYellow);
            };
            if (kind == 0) { seg(0, 0, 0.45, h); seg(0, h - 0.45, w, h); seg(0, h / 2 - 0.22, w - 0.3, h / 2 + 0.22); seg(0, 0, w, 0.45); seg(w - 0.45, 0, w, h); }
            if (kind == 1) { seg(0, 0, 0.45, h); seg(w - 0.45, 0, w, h); seg(0, 0, w, 0.45); }
            if (kind == 2) { seg(0, h - 0.45, w, h); seg(0, h / 2, 0.45, h); seg(0, h / 2 - 0.22, w, h / 2 + 0.22); seg(w - 0.45, 0, w, h / 2); seg(0, 0, w, 0.45); }
        };
        letter(7.5, 0), letter(3.4, 1), letter(-0.7, 2); // BUS
        // palina: pole, big AT sign with teal header and line boxes, timetable cases below
        round(m, P(0, 0, 0), 0.09, 0.09, at.z + 4.4, 8, kSteel);
        block(m, P(0, 0, 2.55), d, 1.85, 0.09, at.z + 4.4, kWhite);
        block(m, P(0, -0.06, 3.95), d, 1.7, 0.04, at.z + 4.32, kGreen); // teal header with stop name
        block(m, P(0, -0.06, 3.58), d, 1.7, 0.04, at.z + 3.86, kGreen); // Linee urbane band
        for (int i = 0; i < 4; ++i) // line number boxes 21 31 33 35
            block(m, P(-0.66 + i * 0.44, -0.06, 3.08), d, 0.42, 0.04, at.z + 3.5, kGreen);
        block(m, P(-0.66, -0.06, 2.62), d, 0.42, 0.04, at.z + 3.04, kGreen); // VBN box
        for (int i = 1; i < 4; ++i)
            block(m, P(-0.66 + i * 0.44, -0.06, 2.62), d, 0.42, 0.04, at.z + 3.04, kWhite);
        block(m, P(0, -0.06, 2.62), d, 0.75, 0.04, at.z + 2.78, kBlue); // at-bus.it
        for (int i = 0; i < 3; ++i) { // timetable cases under the sign
            block(m, P(0, 0, 0.55 + i * 0.68), d, 0.72, 0.07, at.z + 1.18 + i * 0.68, kSteel);
            block(m, P(0, -0.05, 0.62 + i * 0.68), d, 0.62, 0.03, at.z + 1.11 + i * 0.68, kWhite);
            for (int r = 0; r < 4; ++r)
                block(m, P(0, -0.07, 0.72 + i * 0.68 + r * 0.1), d, 0.5, 0.02, at.z + 0.76 + i * 0.68 + r * 0.1, kBlue);
        }
    } else if (k.kind == "odeon") { // Viareggio seafront from Luciano's photo: Cinema Odeon, Bar Italia, palms, shops
        block(m, P(6, -4, 0.1), d, 22, 7, at.z + 8.2, kWhite); // Odeon white block
        block(m, P(9.5, -4, 8.2), d, 15, 5.2, at.z + 12.6, kConcrete); // old hall behind, weathered
        quad(m, P(6.9, -11.5, 12.6), P(12.1, -11.5, 12.6), P(9.5, -11.5, 14.6), P(9.5, -11.5, 14.6), kConcrete);
        for (int i = 0; i < 7; ++i) block(m, P(2.42, -12.5 + i * 2.85, 5.6), d, 2.2, 0.12, at.z + 7.4, kGlass); // upper windows
        block(m, P(2.42, -9, 6.55), d, 1.7, 0.13, at.z + 7.05, kYellow); // ESTOCK signs
        block(m, P(2.42, -3.4, 6.55), d, 1.7, 0.13, at.z + 7.05, kYellow);
        block(m, P(2.35, -4, 4.55), d, 9.5, 0.18, at.z + 5.35, kYellow); // ODEON sign band
        for (int i = 0; i < 5; ++i) block(m, P(2.22, -7.6 + i * 1.8, 4.72), d, 1.05, 0.06, at.z + 5.2, kBlue);
        block(m, P(2.42, -4, 0.25), d, 17, 0.14, at.z + 4.4, kDark); // dark cinema entrance
        for (int i = 0; i < 8; ++i) bar(m, P(2.3, -11.5 + i * 2.15, 4.4), P(2.3, -11.5 + i * 2.15, 2.9), 0.035, kWhite); // icicle lights
        // Liberty building beside it: green tiled roof, arched windows, shops
        block(m, P(6, 13.5, 0.1), d, 13, 7, at.z + 8.6, kSand);
        block(m, P(6, 13.5, 8.6), d, 14, 8, at.z + 9.3, kGreen);
        quad(m, P(2.2, 6.8, 9.3), P(9.8, 6.8, 9.3), P(6, 6.8, 11.6), P(6, 6.8, 11.6), kGreen);
        for (int i = 0; i < 4; ++i) {
            block(m, P(2.42, 9.2 + i * 2.9, 5.4), d, 2.0, 0.12, at.z + 7.9, kGlass);
            round(m, P(2.42, 9.2 + i * 2.9, 7.9), 1.0, 0.12, at.z + 8.45, 10, kGlass);
            block(m, P(2.42, 9.2 + i * 2.9, 0.4), d, 2.3, 0.14, at.z + 4.2, kDark); // shopfronts
            block(m, P(2.35, 9.2 + i * 2.9, 4.25), d, 2.5, 0.16, at.z + 4.75, kGreen);
        }
        // Bar Italia with umbrellas on the left
        block(m, P(5, -19.5, 0.1), d, 9, 6, at.z + 6.4, kWhite);
        block(m, P(5, -19.5, 6.4), d, 9.6, 6.6, at.z + 7.1, kRed);
        block(m, P(1.95, -19.5, 3.3), d, 5.5, 0.14, at.z + 4.15, kRed);
        for (int i = 0; i < 3; ++i) {
            round(m, P(-1.5, -22 + i * 3.2, 2.35), 1.7, 0.25, at.z + 2.75, 12, i == 1 ? kRed : kSand);
            bar(m, P(-1.5, -22 + i * 3.2, 0), P(-1.5, -22 + i * 3.2, 2.5), 0.05, kSteel);
            block(m, P(-1.5, -22 + i * 3.2, 0.55), d, 0.9, 0.9, at.z + 0.85, kWhite);
        }
        // palms along the seafront
        for (const double y : {-16.0, 2.0, 20.0}) {
            bar(m, P(-3.5, y, 0), P(-3.1, y, 8.6), 0.22, kWood);
            for (int i = 0; i < 8; ++i) {
                const double a = i * 0.785;
                bar(m, P(-3.1, y, 8.6), P(-3.1 + 2.6 * std::cos(a), y + 2.6 * std::sin(a), 7.7), 0.09, kGreen);
            }
        }
        // white gazebo tent in front of the shops
        for (const double x : {-0.5, 2.5})
            for (const double y : {4.5, 8.5}) bar(m, P(x, y, 0), P(x, y, 2.9), 0.06, kSteel);
        quad(m, P(-0.9, 4.1, 2.9), P(2.9, 4.1, 2.9), P(1.0, 6.5, 4.1), P(1.0, 6.5, 4.1), kWhite);
        quad(m, P(-0.9, 8.9, 2.9), P(2.9, 8.9, 2.9), P(1.0, 6.5, 4.1), P(1.0, 6.5, 4.1), kWhite);
    } else if (k.kind == "bikesharing") { // Viareggio bike sharing from Luciano's photo
        quad(m, P(-2.2, -6.5, 0.05), P(2.2, -6.5, 0.05), P(2.2, 6.5, 0.05), P(-2.2, 6.5, 0.05), kDark);
        const auto bici = [&](double y) { // white sharing bike, blue mudguard and basket
            for (const double wy : {y - 0.62, y + 0.62}) {
                round(m, P(0, wy, 0.34), 0.34, 0.05, at.z + 0.4, 14, kBlack);
                round(m, P(0, wy, 0.34), 0.26, 0.06, at.z + 0.4, 14, kSteel);
            }
            bar(m, P(0, y - 0.62, 0.38), P(0, y + 0.05, 0.95), 0.045, kWhite);
            bar(m, P(0, y + 0.62, 0.38), P(0, y + 0.05, 0.95), 0.045, kWhite);
            bar(m, P(0, y + 0.05, 0.95), P(0, y - 0.35, 1.02), 0.045, kWhite);
            bar(m, P(0, y - 0.35, 1.02), P(0, y - 0.62, 0.38), 0.04, kWhite);
            block(m, P(0, y - 0.42, 1.02), d, 0.34, 0.16, at.z + 1.14, kBlack); // saddle
            bar(m, P(-0.3, y + 0.58, 1.08), P(0.3, y + 0.58, 1.08), 0.035, kBlack); // handlebar
            block(m, P(0, y + 0.78, 0.72), d, 0.34, 0.42, at.z + 1.02, kBlue); // front basket
            quad(m, P(-0.16, y - 0.95, 0.55), P(0.16, y - 0.95, 0.55), P(0.16, y - 0.25, 0.95), P(-0.16, y - 0.25, 0.95), kBlue); // rear mudguard
        };
        for (int i = 0; i < 8; ++i) { // docking posts, white with blue band
            const double y = -5.6 + i * 1.6;
            block(m, P(1.15, y, 0), d, 0.34, 0.3, at.z + 1.12, kWhite);
            block(m, P(0.98, y, 0.15), d, 0.3, 0.04, at.z + 0.95, kBlue);
            block(m, P(1.15, y, 1.12), d, 0.3, 0.26, at.z + 1.24, kDark);
            if (i == 1 || i == 3 || i == 6) bici(y - 0.1);
        }
        // totem with the blue V
        block(m, P(0.4, 7.6, 0), d, 0.85, 0.22, at.z + 2.9, kWhite);
        block(m, P(0.4, 7.47, 2.05), d, 0.7, 0.04, at.z + 2.82, kBlue);
        round(m, P(0.4, 7.44, 2.32), 0.26, 0.03, at.z + 2.72, 14, kWhite);
        block(m, P(0.4, 7.47, 1.55), d, 0.7, 0.04, at.z + 1.95, kBlue);
        for (int i = 0; i < 4; ++i) block(m, P(0.4, 7.47, 0.55 + i * 0.24), d, 0.6, 0.04, at.z + 0.68 + i * 0.24, kSteel);
        block(m, P(0.4, 7.47, 0.05), d, 0.7, 0.04, at.z + 0.5, kBlue);
        // zebra crossing beside the station
        for (int i = 0; i < 6; ++i)
            quad(m, P(-9.5, -3.2 + i * 1.3, 0.06), P(-3.4, -3.2 + i * 1.3, 0.06), P(-3.4, -2.55 + i * 1.3, 0.06), P(-9.5, -2.55 + i * 1.3, 0.06), kWhite);
        round(m, P(-3.2, 4.6, 0), 0.07, 0.07, at.z + 3.0, 6, kSteel); // crossing sign
        block(m, P(-3.2, 4.6, 2.1), d, 0.9, 0.07, at.z + 3.0, kBlue);
        block(m, P(-3.2, 4.54, 2.32), d, 0.5, 0.04, at.z + 2.82, kWhite);
    } else if (k.kind == "abyachts") { // AB Yachts seafront from Luciano's photo
        block(m, P(10, -8, 0.1), d, 34, 9, at.z + 9.5, kSand); // long shipyard building
        block(m, P(10, -8, 9.5), d, 35, 9.8, at.z + 10.6, kRed); // dark red roof band
        block(m, P(5.35, -8, 8.55), d, 12, 0.16, at.z + 10.35, kRed); // AB YACHTS sign band
        for (int i = 0; i < 8; ++i) block(m, P(5.22, -12.9 + i * 1.4, 8.95), d, 0.85, 0.06, at.z + 10.05, kWhite);
        for (int i = 0; i < 9; ++i) block(m, P(5.42, -22 + i * 3.6, 3.2), d, 2.6, 0.12, at.z + 7.6, kGlass);
        // entrance pavilion with green tiled canopy
        block(m, P(4, -2, 0.1), d, 9, 5.5, at.z + 4.6, kSand);
        block(m, P(4, -2, 4.6), d, 10.5, 7, at.z + 5.3, kGreen);
        block(m, P(1.2, -2, 0.4), d, 7.5, 0.14, at.z + 4.3, kGlass);
        // liberty palazzo beside it
        block(m, P(8, 15, 0.1), d, 18, 8, at.z + 9.2, kSand);
        block(m, P(8, 15, 9.2), d, 19, 8.8, at.z + 10.1, kRed);
        block(m, P(8, 15, 10.1), d, 3.2, 3.2, at.z + 11.8, kSand); // little tower
        block(m, P(8, 15, 11.8), d, 3.8, 3.8, at.z + 12.5, kRed);
        for (int i = 0; i < 5; ++i) {
            block(m, P(3.92, 8.6 + i * 3.2, 5.6), d, 1.7, 0.12, at.z + 8.2, kGlass);
            round(m, P(3.92, 8.6 + i * 3.2, 8.2), 0.85, 0.12, at.z + 8.7, 10, kGlass);
            block(m, P(3.92, 8.6 + i * 3.2, 0.5), d, 2.2, 0.14, at.z + 4.0, kDark);
        }
        block(m, P(3.85, 15, 4.6), d, 7, 0.3, at.z + 5.15, kSand); // balcony
        // tall palms in a row, as in the photo
        for (const double y : {-20.0, -13.0, 4.0, 11.0, 20.0}) {
            bar(m, P(-2.5, y, 0), P(-2.1, y, 11.5), 0.26, kWood);
            for (int i = 0; i < 9; ++i) {
                const double a = i * 0.698;
                bar(m, P(-2.1, y, 11.5), P(-2.1 + 3.1 * std::cos(a), y + 3.1 * std::sin(a), 10.4), 0.1, kGreen);
            }
        }
        // ornate seafront lamp post with four lanterns
        round(m, P(-4.5, -6, 0), 0.12, 0.09, at.z + 8.8, 8, kDark);
        for (const int s : {-1, 1}) {
            bar(m, P(-4.5, -6, 8.5), P(-4.5 + s * 1.7, -6, 9.1), 0.06, kDark);
            bar(m, P(-4.5, -6, 8.5), P(-4.5, -6 + s * 1.7, 9.1), 0.06, kDark);
            round(m, P(-4.5 + s * 1.7, -6, 8.75), 0.3, 0.12, at.z + 9.15, 8, kDark);
            round(m, P(-4.5, -6 + s * 1.7, 8.75), 0.3, 0.12, at.z + 9.15, 8, kDark);
        }
    } else if (k.kind == "lungomare") { // Viareggio seafront avenue from Luciano's photo
        for (int i = 0; i < 7; ++i) { // zebra crossing across the avenue
            const double y = -4.2 + i * 1.4;
            quad(m, P(-11, y, 0.06), P(11, y, 0.06), P(11, y + 0.75, 0.06), P(-11, y + 0.75, 0.06), kWhite);
        }
        for (const int side : {-1, 1}) {
            for (int i = 0; i < 5; ++i) { // palm rows both sides, going far
                const double y = -28 + i * 14.0, x = side * 13.5;
                bar(m, P(x, y, 0), P(x + side * 0.4, y, 10.5), 0.24, kWood);
                for (int j = 0; j < 9; ++j) {
                    const double a = j * 0.698;
                    bar(m, P(x + side * 0.4, y, 10.5), P(x + side * 0.4 + 2.9 * std::cos(a), y + 2.9 * std::sin(a), 9.5), 0.1, kGreen);
                }
            }
            for (int i = 0; i < 3; ++i) { // ornate lamp posts
                const double y = -21 + i * 21.0, x = side * 12.2;
                round(m, P(x, y, 0), 0.11, 0.08, at.z + 8.6, 8, kDark);
                for (const int s : {-1, 1}) {
                    bar(m, P(x, y, 8.3), P(x + s * 1.6, y, 8.9), 0.06, kDark);
                    round(m, P(x + s * 1.6, y, 8.55), 0.28, 0.12, at.z + 8.95, 8, kDark);
                }
            }
        }
        // liberty frontage on the inland side
        block(m, P(-19, -14, 0.1), d, 26, 7, at.z + 10.5, kSand);
        block(m, P(-19, -14, 10.5), d, 27, 7.8, at.z + 11.3, kRed);
        for (int i = 0; i < 6; ++i) {
            block(m, P(-15.42, -24 + i * 4.1, 6.2), d, 2.4, 0.12, at.z + 9.4, kGlass);
            round(m, P(-15.42, -24 + i * 4.1, 9.4), 1.2, 0.12, at.z + 10.0, 10, kGlass);
            block(m, P(-15.42, -24 + i * 4.1, 0.5), d, 2.8, 0.14, at.z + 4.4, kDark);
            block(m, P(-15.3, -24 + i * 4.1, 4.5), d, 3.0, 0.5, at.z + 5.0, kWhite); // shop awnings
        }
        // blue AT bus waiting at the stop on the sea side
        block(m, P(9.2, 16, 0.35), d, 11.5, 1.28, at.z + 3.05, kBlue);
        block(m, P(9.2, 16, 1.65), d, 10.6, 1.3, at.z + 2.65, kGlass);
        block(m, P(9.2, 16, 0.55), d, 11.52, 1.3, at.z + 1.05, kWhite);
        for (const double wy : {12.2, 19.4})
            for (const int s : {-1, 1}) round(m, P(9.2 + s * 1.28, wy, 0.5), 0.5, 0.5, at.z + 0.56, 10, kBlack);
    } else if (k.kind == "canopy") { // a filling station's, a station's: on its four posts
        const double a = k.size / 2, b = k.size2 / 2;
        block(m, P(0, 0, h - 0.6), d, a, b, at.z + h, col(kWhite));
        for (const int x : {-1, 1})
            for (const int y : {-1, 1}) block(m, P(x * (b - 0.6), y * (a - 0.8), -1), d, 0.16, 0.16, at.z + h - 0.6, kSteel);
    } else if (k.kind == "postbox") { // Britain's
        round(m, P(0, 0, 0), 0.27, 0.27, at.z + 0.2, 10, kBlack), round(m, P(0, 0, 0.2), 0.24, 0.24, at.z + 1.4, 10, kRed), round(m, P(0, 0, 1.4), 0.29, 0.08, at.z + 1.6, 10, kRed);
        block(m, P(0, -0.23, 1.2), d, 0.02, 0.13, at.z + 1.25, kBlack);
    } else if (k.kind == "phonebox") {
        block(m, P(0, 0, 0), d, 0.45, 0.45, at.z + 0.35, kRed), block(m, P(0, 0, 0.35), d, 0.4, 0.4, at.z + 2.05, kGlass), block(m, P(0, 0, 2.05), d, 0.46, 0.46, at.z + 2.4, kRed);
        for (const int x : {-1, 1})
            for (const int y : {-1, 1}) bar(m, P(x * 0.41, y * 0.41, 0.3), P(x * 0.41, y * 0.41, 2.1), 0.09, kRed);
        for (int i = 1; i < 6; ++i)
            for (const int s : {-1, 1}) bar(m, P(-0.41, s * 0.41, 0.35 + i * 0.29), P(0.41, s * 0.41, 0.35 + i * 0.29), 0.04, kRed), bar(m, P(s * 0.41, -0.41, 0.35 + i * 0.29), P(s * 0.41, 0.41, 0.35 + i * 0.29), 0.04, kRed);
    }
}

// ---- bridges ----

Bridge bridge_of(const std::string& s) {
    const auto has = [&](const char* w) { return s.find(w) != std::string::npos; };
    if (has("cable-stayed") || has("cable_stayed")) return Bridge::stayed;
    if (has("suspension")) return Bridge::suspension;
    if (has("truss") || has("cantilever")) return Bridge::truss;
    if (has("arch")) return Bridge::arch;
    return Bridge::none;
}

Paint paint_of(const std::string& c, Paint none) {
    static const std::pair<const char*, Paint> kNames[] = {{"orange", kOrange}, {"red", kRed}, {"green", kGreen}, {"white", kWhite}, {"blue", kBlue}, {"yellow", kYellow}, {"black", kBlack},
                                                           {"brown", kBrick}, {"grey", kSteel}, {"gray", kSteel}, {"silver", kSteel}, {"beige", kSand}};
    for (const auto& [n, p] : kNames)
        if (c.find(n) != std::string::npos) return p;
    if (c.size() == 7 && c[0] == '#') {
        const long v = std::strtol(c.c_str() + 1, nullptr, 16);
        const double q[3] = {static_cast<double>(v >> 16 & 255), static_cast<double>(v >> 8 & 255), static_cast<double>(v & 255)};
        double least = 1e18;
        for (int i = 0; i < kPaints; ++i) {
            double d = 0;
            for (int j = 0; j < 3; ++j) d += (q[j] - kColour[i][j]) * (q[j] - kColour[i][j]);
            if (d < least) least = d, none = static_cast<Paint>(i);
        }
    }
    return none;
}

void draw_bridge(const std::vector<Deck>& way, const BridgeLook& look, const Sink& into) {
    if (way.size() < 3) return;
    const double L = way.back().s;
    const auto at = [&](double s) {
        s = (std::clamp)(s, 0.0, L);
        std::size_t i = 1;
        while (i + 1 < way.size() && way[i].s < s) ++i;
        const Deck &a = way[i - 1], &b = way[i];
        const double t = b.s > a.s ? (s - a.s) / (b.s - a.s) : 0;
        Deck o = a;
        o.p = a.p + (b.p - a.p) * t, o.half = a.half + (b.half - a.half) * t, o.under = a.under + (b.under - a.under) * t, o.s = s;
        o.right = norm(V2d{a.right.x + (b.right.x - a.right.x) * t, a.right.y + (b.right.y - a.right.y) * t});
        return o;
    };
    const Paint paint = look.paint;
    // a bar and a block that go to the mesh of where they stand
    const auto beam = [&](V3 a, V3 b, double w, Paint p) {
        V3 c = (a + b) * 0.5;
        auto& m = into(c); // (c: that mesh's own middle now)
        begin(m), bar(m, a - c, b - c, w, p);
    };
    const auto leg = [&](V3 a, V2d d, double hl, double hw, double z1, Paint p) {
        V3 c = a;
        auto& m = into(c);
        begin(m), block(m, a - c, d, hl, hw, z1 - c.z, p);
    };
    const auto side = [&](const Deck& k, int s, double out, double z) { return V3{k.p.x + k.right.x * s * (k.half + out), k.p.y + k.right.y * s * (k.half + out), k.p.z + z}; };

    if (look.kind == Bridge::suspension || look.kind == Bridge::stayed) {
        std::vector<double> tw = look.towers;
        std::erase_if(tw, [&](double s) { return s < L * 0.06 || s > L * 0.94; });
        std::sort(tw.begin(), tw.end());
        for (std::size_t i = 1; i < tw.size();) // (one drawn by its two legs)
            if (tw[i] - tw[i - 1] < (std::max)(25.0, L * 0.06)) tw.erase(tw.begin() + static_cast<std::ptrdiff_t>(i));
            else ++i;
        if (tw.empty()) tw = look.kind == Bridge::stayed && L < 220 ? std::vector<double>{L * 0.4} : std::vector<double>{L * 0.22, L * 0.78};
        double span = 0;
        for (std::size_t i = 1; i < tw.size(); ++i) span = (std::max)(span, tw[i] - tw[i - 1]);
        if (span <= 0) span = (std::max)(tw[0], L - tw[0]) * 1.5;
        const double high = look.high > 0 ? look.high : (std::clamp)(span * (look.kind == Bridge::stayed ? 0.24 : 0.118), 9.0, 190.0);
        const double thick = (std::clamp)(high * 0.022, 0.45, 3.2), out = thick + 0.5;
        const auto top = [&](const Deck& k, int s) { return side(k, s, out - (look.kind == Bridge::stayed ? k.half * 0.25 : 0.0), high); };
        for (const double s : tw) {
            const Deck k = at(s);
            const V2d d{-k.right.y, k.right.x};
            for (const int q : {-1, 1}) {
                const V3 foot = side(k, q, out, 0), head = top(k, q);
                leg({foot.x, foot.y, k.under - 4}, d, thick * 1.5, thick * 1.2, k.p.z - 1.0, k.p.z - k.under > 8 ? kConcrete : paint);
                for (int i = 0; i < 4; ++i) { // (slimmer as it goes up)
                    const V3 a = foot + (head - foot) * (i / 4.0), b = foot + (head - foot) * ((i + 1) / 4.0);
                    leg({(a.x + b.x) / 2, (a.y + b.y) / 2, a.z - (i ? 0.0 : 1.2)}, d, thick * (1.2 - i * 0.14), thick * (1.0 - i * 0.1), b.z, paint);
                }
            }
            // (over what drives there: nothing lower than 7 m)
            for (int i = 0; i < 4; ++i) {
                const double z = (std::max)(7.5, high * (0.3 + 0.225 * i));
                if (z > high) break;
                const double f = z / high;
                const V3 a = side(k, -1, out, 0) + (top(k, -1) - side(k, -1, out, 0)) * f, b = side(k, 1, out, 0) + (top(k, 1) - side(k, 1, out, 0)) * f;
                beam(up(a, -thick * 0.6), up(b, -thick * 0.6), thick * 1.3, paint);
            }
        }
        if (look.kind == Bridge::stayed) {
            for (std::size_t i = 0; i < tw.size(); ++i) {
                const Deck k = at(tw[i]);
                for (const int dir : {-1, 1}) {
                    const std::size_t j = i + static_cast<std::size_t>(dir);
                    const double end = dir < 0 ? (i == 0 ? 0 : (tw[i - 1] + tw[i]) / 2) : (j >= tw.size() ? L : (tw[j] + tw[i]) / 2), reach = std::fabs(end - tw[i]);
                    const int n = (std::clamp)(static_cast<int>(reach / 12), 3, 16);
                    for (int c = 1; c <= n; ++c) {
                        const Deck e = at(tw[i] + dir * reach * (c - 0.2) / n);
                        for (const int q : {-1, 1}) {
                            const V3 a = up(top(k, q), -high * 0.4 * (1 - static_cast<double>(c) / n)), b = side(e, q, 0.35, 0.2);
                            for (int t = 0; t < 2; ++t) beam(a + (b - a) * (t / 2.0), a + (b - a) * ((t + 1) / 2.0), 0.18, kWhite);
                        }
                    }
                }
            }
            return;
        }
        // the main cables and what hangs from them
        const double wide = (std::clamp)(high * 0.007, 0.16, 0.95), hang = (std::max)(8.0, L / 150);
        std::vector<double> knots{0.0};
        knots.insert(knots.end(), tw.begin(), tw.end());
        knots.push_back(L);
        for (std::size_t i = 0; i + 1 < knots.size(); ++i) {
            const double s0 = knots[i], s1 = knots[i + 1], l = s1 - s0;
            const bool first = i == 0, last = i + 2 == knots.size();
            const auto cable = [&](double s) { // over the road
                const double t = (s - s0) / l, a = first ? 0.5 : high, b = last ? 0.5 : high, sag = first || last ? high * 0.16 : high - 2.5;
                return a + (b - a) * t - 4 * sag * t * (1 - t);
            };
            const int n = (std::max)(2, static_cast<int>(std::lround(l / hang)));
            for (int k = 0; k < n; ++k) {
                const double a = s0 + l * k / n, b = s0 + l * (k + 1) / n;
                const Deck p = at(a), q = at(b);
                for (const int e : {-1, 1}) {
                    beam(side(p, e, out, (std::max)(0.3, cable(a))), side(q, e, out, (std::max)(0.3, cable(b))), wide, paint);
                    if (k && cable(a) > 1.2) beam(side(p, e, out, -0.6), side(p, e, out, cable(a)), (std::max)(0.07, wide * 0.22), paint);
                }
            }
        }
        for (double s = 0; s + 1 < L; s += hang * 2) { // the stiff ribs beside the road
            const Deck p = at(s), q = at((std::min)(L, s + hang * 2));
            for (const int e : {-1, 1}) beam(side(p, e, 0.3, -0.75), side(q, e, 0.3, -0.75), 0.9, paint);
        }
        return;
    }
    if (look.kind == Bridge::truss) {
        const double high = (std::clamp)(L * 0.1, 7.2, 13.0), field = high * 0.95;
        const int n = (std::max)(3, static_cast<int>(std::lround(L / field)));
        for (int i = 0; i < n; ++i) {
            const Deck p = at(L * i / n), q = at(L * (i + 1) / n);
            const bool a = i > 0, b = i + 1 < n;
            for (const int e : {-1, 1}) {
                beam(side(p, e, 0.55, -0.4), side(q, e, 0.55, -0.4), 0.55, paint);
                if (a && b) beam(side(p, e, 0.55, high), side(q, e, 0.55, high), 0.5, paint);
                if (a) beam(side(p, e, 0.55, -0.4), side(p, e, 0.55, high), 0.32, paint);
                if (i % 2 == 0 && b) beam(side(p, e, 0.55, -0.4), side(q, e, 0.55, high), 0.42, paint);
                else if (a) beam(side(p, e, 0.55, high), side(q, e, 0.55, -0.4), 0.42, paint);
                else beam(side(p, e, 0.55, -0.4), side(q, e, 0.55, high), 0.42, paint);
            }
            if (a) beam(side(p, -1, 0.55, high), side(p, 1, 0.55, high), 0.4, paint);
            if (a && b) beam(side(p, -1, 0.55, high), side(q, 1, 0.55, high), 0.22, paint);
        }
        return;
    }
    // arches: under the road where there is room for them, over it where there is not
    double room = 0;
    for (const auto& k : way) room = (std::max)(room, k.p.z - k.under);
    if (L > 60 && room < L * 0.13 && room < 14) {
        const double rise = (std::clamp)(L * 0.17, 9.0, 60.0), w = (std::clamp)(L * 0.008, 0.6, 1.8);
        const int n = (std::clamp)(static_cast<int>(L / 9), 8, 40);
        const auto z = [&](double s) { return rise * 4 * (s / L) * (1 - s / L); };
        for (int i = 0; i < n; ++i) {
            const double a = L * i / n, b = L * (i + 1) / n;
            const Deck p = at(a), q = at(b);
            for (const int e : {-1, 1}) {
                beam(side(p, e, w, z(a) - 0.3), side(q, e, w, z(b) - 0.3), w, paint);
                if (i && z(a) > 1.5) beam(side(p, e, w, -0.5), side(p, e, w, z(a)), 0.16, paint);
            }
            if (i && z(a) > 7.5) beam(side(p, -1, w, z(a)), side(p, 1, w, z(a)), w * 0.6, paint);
        }
        return;
    }
    const int spans = room < 14 ? (std::max)(1, static_cast<int>(std::lround(L / (std::clamp)(room * 2.4, 9.0, 30.0)))) : (std::max)(1, static_cast<int>(std::lround(L / 160)));
    const bool stone = room < 14;
    const double l = L / spans, w = stone ? 0.9 : (std::clamp)(l * 0.012, 0.6, 2.2);
    for (int k = 0; k < spans; ++k) {
        const double s0 = l * k;
        const int n = stone ? 8 : 18;
        const auto z = [&](double t, const Deck& d) { // over its foot
            const double foot = (std::max)(d.under - 0.5, d.p.z - (stone ? l * 0.55 : l * 0.4) - 1.2);
            return foot + (d.p.z - 1.3 - foot) * (stone ? std::sqrt((std::max)(0.0, 1 - (2 * t - 1) * (2 * t - 1))) : 4 * t * (1 - t));
        };
        for (int i = 0; i < n; ++i) {
            const double a = static_cast<double>(i) / n, b = static_cast<double>(i + 1) / n;
            const Deck p = at(s0 + l * a), q = at(s0 + l * b);
            const double za = z(a, p), zb = z(b, q);
            for (const int e : {-1, 1}) {
                V3 A = side(p, e, 0.12, 0), B = side(q, e, 0.12, 0);
                if (stone) { // the wall over the arch, seen from outside
                    V3 c = (A + B) * 0.5;
                    auto& m = into(c);
                    begin(m);
                    const V3 a0{A.x - c.x, A.y - c.y, za - c.z}, b0{B.x - c.x, B.y - c.y, zb - c.z}, a1{A.x - c.x, A.y - c.y, p.p.z - 0.25 - c.z}, b1{B.x - c.x, B.y - c.y, q.p.z - 0.25 - c.z};
                    if (e > 0) quad(m, a0, b0, b1, a1, kStone);
                    else quad(m, b0, a0, a1, b1, kStone);
                    if (e < 0) { // the vault
                        const V3 A2 = side(p, 1, 0.12, 0), B2 = side(q, 1, 0.12, 0);
                        quad(m, a0, b0, {B2.x - c.x, B2.y - c.y, b0.z}, {A2.x - c.x, A2.y - c.y, a0.z}, kStone);
                    }
                } else {
                    A = side(p, e, -p.half * 0.35, 0), B = side(q, e, -q.half * 0.35, 0);
                    beam({A.x, A.y, za}, {B.x, B.y, zb}, w, paint);
                    if (i) beam({A.x, A.y, za}, {A.x, A.y, p.p.z - 1.0}, w * 0.4, paint);
                }
            }
        }
        if (stone && k > 0) {
            const Deck p = at(s0);
            leg({p.p.x, p.p.y, p.under - 3}, {-p.right.y, p.right.x}, 1.0, p.half + 0.5, z(0, p) + 0.8, kStone);
        }
    }
}

bool write(const fs::path& dir, const std::string& stem, o3d::WritableMesh mesh, bool abs) {
    if (mesh.triangles.empty() || !pictures(dir / "texture")) return false;
    std::error_code ec;
    fs::create_directories(dir / "model", ec);
    mesh.z_up = true;
    std::vector<int> to(mesh.materials.size(), -1);
    std::vector<o3d::Material> used;
    for (auto& t : mesh.triangles) {
        int& k = to[t.material];
        if (k < 0) k = static_cast<int>(used.size()), used.push_back(mesh.materials[t.material]);
        t.material = static_cast<std::uint16_t>(k);
    }
    mesh.materials = std::move(used);
    if (!o3d::write_o3d_file(dir / "model" / (stem + ".o3d"), mesh)) return false;
    std::ofstream o(dir / (stem + ".sco"), std::ios::trunc);
    o << "[friendlyname]\n" << stem << "\n\n[groups]\n2\nBuildings\nFeditor\n\n[mesh]\n" << stem << ".o3d\n\n";
    for (const auto& t : mesh.materials)
        if (t.texture == kFiles[kWindows]) o << "[matl]\n" << t.texture << "\n0\n\n[matl_nightmap]\n" << kNight << "\n\n";
    o << "[fixed]\n\n[nocollision]\n\n" << (abs ? "[absheight]\n\n" : "");
    return static_cast<bool>(o);
}

} // namespace omsi::routegen::decor
