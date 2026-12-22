#pragma once

#include "core/defs/UnitType.h"
#include "core/math/Vec2.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace tq {

// The far-view medallion shows a drawn arm symbol instead of a type character (V12).
enum class ArmIcon : std::uint8_t { Horse, Gun, Spear, Sword, Banner };

// Chosen from what the unit type already says, so no new data field is needed: generals carry a banner, cavalry a
// horse head, units with a range a musket, pike lines a spear, and every other foot unit a sword.
inline ArmIcon armIcon(const UnitType &type) {
    if (type.general) {
        return ArmIcon::Banner;
    }
    if (type.cls == UnitClass::Cavalry) {
        return ArmIcon::Horse;
    }
    if (type.range > 0.f) {
        return ArmIcon::Gun;
    }
    if (type.ai == AiRole::PikeLine) {
        return ArmIcon::Spear;
    }
    return ArmIcon::Sword;
}

using IconTri = std::array<Vec2, 3>;

namespace icon_detail {

inline void fan(std::vector<IconTri> &tris, Vec2 centre, std::initializer_list<Vec2> ring) {
    const std::vector<Vec2> points(ring);
    for (std::size_t i = 0; i < points.size(); ++i) {
        tris.push_back({centre, points[i], points[(i + 1) % points.size()]});
    }
}

inline void quad(std::vector<IconTri> &tris, Vec2 a, Vec2 b, Vec2 c, Vec2 d) {
    tris.push_back({a, b, c});
    tris.push_back({a, c, d});
}

// A straight bar of the given thickness from a to b.
inline void bar(std::vector<IconTri> &tris, Vec2 a, Vec2 b, float thickness) {
    const Vec2 along = b - a;
    const float length = std::hypot(along.x, along.y);
    if (length <= 0.f) {
        return;
    }
    const Vec2 side{-along.y / length * thickness * 0.5f, along.x / length * thickness * 0.5f};
    quad(tris, a + side, b + side, b - side, a - side);
}

} // namespace icon_detail

// The symbol as triangles in a unit box: x and y in [-1, 1], y down. The medallion scales it to its inner radius.
inline std::vector<IconTri> armIconShape(ArmIcon icon) {
    using namespace icon_detail;
    std::vector<IconTri> tris;
    switch (icon) {
    case ArmIcon::Horse:
        // A horse head and neck in profile, facing left; star-shaped around the centre, so one fan fills it.
        fan(tris, {0.12f, 0.05f},
            {{0.12f, -0.82f},
             {0.28f, -0.5f},
             {0.52f, 0.f},
             {0.58f, 0.78f},
             {-0.06f, 0.78f},
             {-0.06f, 0.24f},
             {-0.36f, 0.24f},
             {-0.72f, 0.12f},
             {-0.78f, -0.08f},
             {-0.16f, -0.5f}});
        break;
    case ArmIcon::Gun:
        // A matchlock held level: a heavy barrel and a broad stock dropping at the left.
        bar(tris, {-0.3f, -0.12f}, {0.9f, -0.12f}, 0.24f);
        quad(tris, {-0.9f, 0.5f}, {-0.3f, -0.24f}, {-0.3f, 0.06f}, {-0.6f, 0.62f});
        bar(tris, {0.05f, 0.f}, {0.05f, 0.3f}, 0.14f);
        break;
    case ArmIcon::Spear:
        // An upright shaft with a broad leaf blade.
        bar(tris, {0.f, -0.3f}, {0.f, 0.9f}, 0.16f);
        quad(tris, {0.f, -0.92f}, {0.24f, -0.46f}, {0.f, -0.24f}, {-0.24f, -0.46f});
        break;
    case ArmIcon::Sword:
        // Two crossed swords, each with a guard.
        bar(tris, {-0.74f, 0.74f}, {0.74f, -0.74f}, 0.17f);
        bar(tris, {0.74f, 0.74f}, {-0.74f, -0.74f}, 0.17f);
        bar(tris, {-0.62f, 0.3f}, {-0.3f, 0.62f}, 0.14f);
        bar(tris, {0.62f, 0.3f}, {0.3f, 0.62f}, 0.14f);
        break;
    case ArmIcon::Banner:
        // A pole with a swallowtail flag.
        bar(tris, {-0.46f, -0.84f}, {-0.46f, 0.84f}, 0.14f);
        quad(tris, {-0.4f, -0.8f}, {0.7f, -0.8f}, {0.32f, -0.48f}, {-0.4f, -0.48f});
        quad(tris, {-0.4f, -0.48f}, {0.32f, -0.48f}, {0.7f, -0.14f}, {-0.4f, -0.14f});
        break;
    }
    return tris;
}

} // namespace tq
