#pragma once

#include "core/math/Geometry.h"
#include "core/rules/Constants.h"
#include "core/rules/Terrain.h"
#include "core/sim/Unit.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace tq {

// Chit and block size, facing, and the flip come from the unit snapshot and do not write the simulation.
// Formulas follow the prototype drawBlock / drawChit and the presentation spec.

struct Rgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    constexpr bool operator==(const Rgba &) const = default;
};

struct Pose {
    Vec2 pos{};
    float facing = 0.f;
};

struct ChitFace {
    float scaleX = 1.f;
    bool back = false;
};

struct ChitColors {
    Rgba face{};
    Rgba edge{};
    Rgba glyph{};
};

enum class ArcKind : std::uint8_t { None, Recover, Reload };

inline bool isFighting(UnitState state) { return state == UnitState::Steady || state == UnitState::Wavering; }

inline Pose interpolatedPose(const Unit &unit, float alpha) {
    Pose pose;
    pose.pos = unit.prevPos + (unit.pos - unit.prevPos) * alpha;
    pose.facing = unit.prevFacing + angDiff(unit.facing, unit.prevFacing) * alpha;
    return pose;
}

inline int blockColumns(float frontage) { return std::max(1, static_cast<int>(std::floor(frontage / 6.f))); }

inline int blockRows(float depth) { return std::max(1, static_cast<int>(std::floor(depth / 6.f))); }

inline int blockDots(float frontage, float depth, float men, float maxMen) {
    if (!(maxMen > 0.f)) {
        return 0;
    }
    const int columns = blockColumns(frontage);
    const int rows = blockRows(depth);
    return static_cast<int>(std::lround(static_cast<float>(columns * rows) * men / maxMen));
}

// Top-left of a point. Local x runs along depth, with the front at +x. Local y runs across the frontage.
inline Vec2 blockDotLocal(float depth, float frontage, int index, int columns, Vec2 jitter) {
    const int safeColumns = std::max(1, columns);
    const int row = index / safeColumns;
    const int column = index % safeColumns;
    const float halfDepth = depth * 0.5f;
    const float halfFrontage = frontage * 0.5f;
    return {halfDepth - 4.5f - static_cast<float>(row) * 6.f + jitter.x,
            -halfFrontage + 1.7f + static_cast<float>(column) * 6.f + jitter.y};
}

inline Vec2 routingJitter(std::uint32_t id, int index) {
    const int along = (static_cast<int>(id) * 7 + index * 13) % 7 - 3;
    const int across = (index * 11 + static_cast<int>(id)) % 7 - 3;
    return {static_cast<float>(along) * 1.6f, static_cast<float>(across) * 1.6f};
}

// Prototype cur is meters per battle second. speed here is already divided by 8; the line is still cur * 0.12 m.
inline float chargeLineLength(std::uint32_t id, int lane, float speedMetersPerSecond) {
    const int mod = (static_cast<int>(id) + lane * 3) % 4;
    return 10.f + static_cast<float>(mod) * 4.f + speedMetersPerSecond * 0.96f;
}

inline float chitPixels(float pixelsPerMeter, float maxMen, float typeMen) {
    const float base = std::clamp(48.f * pixelsPerMeter, 22.f, 34.f);
    if (typeMen > 0.f && maxMen < typeMen) {
        const float ratio = std::clamp(maxMen / typeMen, 0.f, 1.f);
        return base * (0.58f + 0.42f * std::sqrt(ratio));
    }
    return base;
}

// The far-view medallion (V12) is a little smaller than the old square counter, sized by the same rule.
inline constexpr float kMedallionScale = 0.74f;
inline float medallionPixels(float pixelsPerMeter, float maxMen, float typeMen) {
    return chitPixels(pixelsPerMeter, maxMen, typeMen) * kMedallionScale;
}

// Near view status strip (V12): its width in pixels, and how far above the unit centre it sits at least, in metres, so
// it clears the banner pole.
inline constexpr float kNearStatusPixels = 36.f;
inline constexpr float kNearStatusAbove = 21.f;

// Like position, this lags one tick: alpha 0 draws brokenSec from the end of the previous tick.
inline float presentedBrokenSec(float brokenSec, float alpha) { return brokenSec + kTickSeconds * (1.f - alpha); }

inline ChitFace chitFace(UnitState state, float brokenSec) {
    if (state == UnitState::Broken) {
        const float progress = std::clamp(1.f - brokenSec / kBrokenSec, 0.f, 1.f);
        const float cosine = std::cos(progress * std::numbers::pi_v<float>);
        return {std::max(std::abs(cosine), 0.06f), cosine < 0.f};
    }
    if (state == UnitState::Routing) {
        return {1.f, true};
    }
    return {};
}

inline float chitWobble(UnitState state, float timeSec, std::uint32_t id) {
    if (state == UnitState::Wavering) {
        return std::sin(timeSec * 8.f + static_cast<float>(id)) * 0.06f;
    }
    if (state == UnitState::Routing) {
        return std::sin(timeSec * 13.f + static_cast<float>(id) * 2.f) * 0.14f;
    }
    return 0.f;
}

inline ChitColors chitColors(Side side, bool general, bool back) {
    if (back) {
        return {{0xbd, 0xb0, 0x9a}, {0x6e, 0x62, 0x53}, {0x2a, 0x22, 0x1b}};
    }
    if (side == Side::Ming) {
        if (general) {
            return {{0xd9, 0xb4, 0x66}, {0xa8, 0x38, 0x2a}, {0xa8, 0x38, 0x2a}};
        }
        return {{0xa8, 0x38, 0x2a}, {0xd9, 0xb4, 0x66}, {0xf4, 0xdb, 0xa4}};
    }
    if (general) {
        return {{0xef, 0xe5, 0xcb}, {0x2f, 0x3a, 0x56}, {0x2f, 0x3a, 0x56}};
    }
    return {{0x2f, 0x3a, 0x56}, {0xaa, 0xb4, 0xc9}, {0xef, 0xe5, 0xcb}};
}

inline Rgba moraleColor(UnitState state) {
    switch (state) {
    case UnitState::Steady:
        return {0x4f, 0x8a, 0x4b};
    case UnitState::Wavering:
        return {0xc9, 0x96, 0x2f};
    case UnitState::Broken:
        return {0xb8, 0x40, 0x2c};
    case UnitState::Routing:
    case UnitState::Gone:
        return {0x85, 0x77, 0x69};
    }
    return {0x85, 0x77, 0x69};
}

inline constexpr Rgba kMenBar{0xef, 0xe5, 0xcb};
inline constexpr Rgba kRecoverArc{0xd9, 0xb4, 0x66};
inline constexpr Rgba kMudInk{0xb3, 0x7a, 0x2a};
inline constexpr Rgba kReloadArc{0xd8, 0xd0, 0xc0};

inline float menFraction(float men, float maxMen) {
    if (!(maxMen > 0.f)) {
        return 0.f;
    }
    return std::clamp(men / maxMen, 0.f, 1.f);
}

// The horses' wind: blue-grey while fresh, then ochre, then red once they cannot charge.
inline Rgba windColor(Wind wind) {
    switch (wind) {
    case Wind::Fresh:
        return {0x7f, 0xa3, 0xb5};
    case Wind::Winded:
        return {0xa9, 0xa8, 0x7c};
    case Wind::Tired:
        return {0xd8, 0x8f, 0x2f};
    case Wind::Exhausted:
        return {0xc4, 0x45, 0x2e};
    }
    return {0x7f, 0xa3, 0xb5};
}

// What the ground does to a company, told apart where it matters for a fight. Several can hold at once.
struct GroundMarks {
    bool mud = false;
    bool road = false;
    bool above = false;
    bool uphill = false;
    bool downhill = false;

    bool operator==(const GroundMarks &) const = default;
};

inline constexpr float kMarkMud = 0.1f;
inline constexpr float kMarkSlope = 0.1f;
inline constexpr float kMarkHeight = 0.25f * kHeightFull;

// slope is the climb in the direction of travel; a company standing still climbs nothing.
inline GroundMarks groundMarks(const Ground &ground, float slope, bool moving) {
    GroundMarks marks;
    marks.mud = ground.paddy > kMarkMud;
    marks.road = ground.road && !marks.mud;
    marks.above = ground.height > kMarkHeight;
    marks.uphill = moving && slope > kMarkSlope;
    marks.downhill = moving && slope < -kMarkSlope;
    return marks;
}

// A straight way cut where it enters and leaves the paddies, so the wet stretches can be drawn as a warning.
struct RouteLeg {
    Vec2 from{};
    Vec2 to{};
    bool wet = false;
};

inline constexpr float kRouteStep = 3.f;

inline std::vector<RouteLeg> routeLegs(const MapDef &map, Vec2 from, Vec2 to) {
    std::vector<RouteLeg> legs;
    const Vec2 delta = to - from;
    const int steps = std::max(1, static_cast<int>(std::ceil(std::hypot(delta.x, delta.y) / kRouteStep)));
    for (int i = 0; i < steps; ++i) {
        const Vec2 start = from + delta * (static_cast<float>(i) / static_cast<float>(steps));
        const Vec2 end = from + delta * (static_cast<float>(i + 1) / static_cast<float>(steps));
        const bool wet = terrainAt(map, (start + end) * 0.5f) == Terrain::Paddy;
        if (legs.empty() || legs.back().wet != wet) {
            legs.push_back({start, end, wet});
        } else {
            legs.back().to = end;
        }
    }
    return legs;
}

inline float moraleFraction(float morale) { return std::clamp(morale / 100.f, 0.f, 1.f); }

inline float recoverFraction(float recoverSec) {
    if (!(recoverSec > 0.f)) {
        return 0.f;
    }
    const float denom = recoverSec > 48.f ? 72.f : 48.f;
    return std::clamp(recoverSec / denom, 0.f, 1.f);
}

inline float reloadFraction(float reloadSec, float typeReload) {
    if (!(reloadSec > 0.f) || !(typeReload > 0.f)) {
        return 0.f;
    }
    return std::clamp(reloadSec / typeReload, 0.f, 1.f);
}

inline ArcKind timerArc(UnitState state, float recoverSec, float reloadSec, float typeRange) {
    if (!isFighting(state)) {
        return ArcKind::None;
    }
    if (recoverSec > 0.f) {
        return ArcKind::Recover;
    }
    if (typeRange > 0.f && reloadSec > 0.f) {
        return ArcKind::Reload;
    }
    return ArcKind::None;
}

} // namespace tq
