#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// Signed-distance solids, the modelling clay of the figure renderer. Units are metres at life size. Figure space is
// x ahead, y to the figure's right, z up.
namespace figures {

inline constexpr float kPi = 3.14159265358979f;

struct V {
    float x = 0.f;
    float y = 0.f;
    float z = 0.f;
};
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator-(V a) { return {-a.x, -a.y, -a.z}; }
inline V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V a) { return std::sqrt(dot(a, a)); }
inline V unit(V a, V fallback = {1.f, 0.f, 0.f}) {
    const float l = len(a);
    return l > 1e-6f ? a * (1.f / l) : fallback;
}
inline V mix(V a, V b, float t) { return a + (b - a) * t; }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

// Three axes and an origin: local (x, y, z) goes to o + x * f + y * r + z * u.
struct Frame {
    V o{};
    V f{1.f, 0.f, 0.f};
    V r{0.f, 1.f, 0.f};
    V u{0.f, 0.f, 1.f};
    V dir(V l) const { return f * l.x + r * l.y + u * l.z; }
    V at(V l) const { return o + dir(l); }
    Frame in(const Frame &parent) const { return {parent.at(o), parent.dir(f), parent.dir(r), parent.dir(u)}; }
};

// Lean ahead (pitch), to the right (roll), and turn to the right (yaw), in radians.
inline Frame turned(V origin, float pitch, float roll, float yaw) {
    const auto rotate = [&](V v) {
        // yaw about z, clockwise seen from above with y to the right
        v = {v.x * std::cos(yaw) - v.y * std::sin(yaw), v.x * std::sin(yaw) + v.y * std::cos(yaw), v.z};
        // roll about x: up leans to the right
        v = {v.x, v.y * std::cos(roll) + v.z * std::sin(roll), -v.y * std::sin(roll) + v.z * std::cos(roll)};
        // pitch about y: up leans ahead
        return V{v.x * std::cos(pitch) + v.z * std::sin(pitch), v.y, -v.x * std::sin(pitch) + v.z * std::cos(pitch)};
    };
    return {origin, rotate({1.f, 0.f, 0.f}), rotate({0.f, 1.f, 0.f}), rotate({0.f, 0.f, 1.f})};
}

enum class Pattern : std::uint8_t { Plain, Lames, Rivets, Fur, Cloth, Metal, Wood };

struct Material {
    V color{};
    Pattern pattern = Pattern::Plain;
    V second{};
    float shine = 0.f;
};

struct Solid {
    enum class Shape : std::uint8_t { Cone, Ellipsoid, Box } shape = Shape::Cone;
    // Cone: from a (radius ra) to b (radius rb). Others: centre a with axes and half sizes.
    V a{};
    V b{};
    float ra = 0.1f;
    float rb = 0.1f;
    V fx{1.f, 0.f, 0.f};
    V fy{0.f, 1.f, 0.f};
    V fz{0.f, 0.f, 1.f};
    V half{0.1f, 0.1f, 0.1f};
    float round = 0.02f;
    int material = 0;
    // Solids of one group melt together; different groups meet in a crisp, inked line.
    int group = 0;

    float distance(V p) const {
        if (shape == Shape::Cone) {
            const V pa = p - a;
            const V ba = b - a;
            const float h = std::clamp(dot(pa, ba) / std::max(dot(ba, ba), 1e-9f), 0.f, 1.f);
            return len(pa - ba * h) - (ra + (rb - ra) * h);
        }
        const V d = p - a;
        const V q{dot(d, fx), dot(d, fy), dot(d, fz)};
        if (shape == Shape::Ellipsoid) {
            const V k{q.x / half.x, q.y / half.y, q.z / half.z};
            const float k0 = len(k);
            const V m{k.x / half.x, k.y / half.y, k.z / half.z};
            const float k1 = len(m);
            return k1 > 1e-6f ? k0 * (k0 - 1.f) / k1 : -std::min({half.x, half.y, half.z});
        }
        const V e{std::abs(q.x) - half.x + round, std::abs(q.y) - half.y + round, std::abs(q.z) - half.z + round};
        const V o{std::max(e.x, 0.f), std::max(e.y, 0.f), std::max(e.z, 0.f)};
        return len(o) + std::min(std::max({e.x, e.y, e.z}), 0.f) - round;
    }

    // Bounding ball.
    V centre() const { return shape == Shape::Cone ? (a + b) * 0.5f : a; }
    float reach() const { return shape == Shape::Cone ? len(b - a) * 0.5f + std::max(ra, rb) : len(half); }

    // Where p sits on the solid, for patterns: along its axis, and around or across it.
    V pattern(V p) const {
        if (shape == Shape::Cone) {
            const V axis = unit(b - a);
            const V side = unit(cross(axis, std::abs(axis.z) < 0.9f ? V{0.f, 0.f, 1.f} : V{1.f, 0.f, 0.f}));
            const V d = p - a;
            return {dot(d, side), dot(d, cross(axis, side)), dot(d, axis)};
        }
        const V d = p - a;
        return {dot(d, fx), dot(d, fy), dot(d, fz)};
    }
};

struct Model {
    std::vector<Material> materials;
    std::vector<Solid> solids;
    int groups = 0;

    int material(V color, Pattern pattern = Pattern::Plain, V second = {}, float shine = 0.f) {
        materials.push_back({color, pattern, second, shine});
        return static_cast<int>(materials.size()) - 1;
    }
    int group() { return groups++; }
    void cone(V a, V b, float ra, float rb, int mat, int grp) {
        Solid s;
        s.shape = Solid::Shape::Cone;
        s.a = a;
        s.b = b;
        s.ra = ra;
        s.rb = rb;
        s.material = mat;
        s.group = grp;
        solids.push_back(s);
    }
    void ball(const Frame &f, V half, int mat, int grp) {
        Solid s;
        s.shape = Solid::Shape::Ellipsoid;
        s.a = f.o;
        s.fx = f.f;
        s.fy = f.r;
        s.fz = f.u;
        s.half = half;
        s.material = mat;
        s.group = grp;
        solids.push_back(s);
    }
    void box(const Frame &f, V half, float round, int mat, int grp) {
        Solid s;
        s.shape = Solid::Shape::Box;
        s.a = f.o;
        s.fx = f.f;
        s.fy = f.r;
        s.fz = f.u;
        s.half = half;
        s.round = std::min({round, half.x, half.y, half.z});
        s.material = mat;
        s.group = grp;
        solids.push_back(s);
    }
};

} // namespace figures
