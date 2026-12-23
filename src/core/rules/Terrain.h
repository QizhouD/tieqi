#pragma once

#include "core/defs/MapDef.h"
#include "core/defs/UnitType.h"
#include "core/math/Vec2.h"
#include "core/rules/Constants.h"
#include "core/sim/Types.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace tq {

inline float distanceToSegment(Vec2 point, Vec2 start, Vec2 end) {
    const Vec2 span = end - start;
    const float lengthSquared = dot(span, span);
    const Vec2 fromStart = point - start;
    if (lengthSquared == 0.f) {
        return std::sqrt(dot(fromStart, fromStart));
    }
    const float t = std::clamp(dot(fromStart, span) / lengthSquared, 0.f, 1.f);
    const Vec2 closest = start + span * t;
    const Vec2 offset = point - closest;
    return std::sqrt(dot(offset, offset));
}

inline bool contains(const Aabb &box, Vec2 point) {
    return point.x >= box.x && point.x <= box.x + box.w && point.y >= box.y && point.y <= box.y + box.h;
}

inline bool contains(const Ellipse &hill, Vec2 point) {
    if (hill.rx == 0.f || hill.ry == 0.f) {
        return false;
    }
    const float alongX = (point.x - hill.cx) / hill.rx;
    const float alongY = (point.y - hill.cy) / hill.ry;
    return alongX * alongX + alongY * alongY < 1.f;
}

// How far a point is from the crest line of a ridge.
inline float distanceToRidge(const RidgeDef &ridge, Vec2 point) {
    float nearest = 1.0e9f;
    for (std::size_t i = 0; i + 1 < ridge.points.size(); ++i) {
        nearest = std::min(nearest, distanceToSegment(point, ridge.points[i], ridge.points[i + 1]));
    }
    return nearest;
}

inline bool steepAt(const MapDef &map, Vec2 point) {
    return std::any_of(map.ridges.begin(), map.ridges.end(),
                       [&](const RidgeDef &ridge) { return distanceToRidge(ridge, point) < ridge.halfWidth; });
}

// Steep heights, paddy (including the edge), hill ellipse, then road. The first hit wins.
inline Terrain terrainAt(const MapDef &map, Vec2 point) {
    if (steepAt(map, point)) {
        return Terrain::Steep;
    }
    for (const Aabb &paddy : map.paddies) {
        if (contains(paddy, point)) {
            return Terrain::Paddy;
        }
    }
    for (const Ellipse &hill : map.hills) {
        if (contains(hill, point)) {
            return Terrain::Hill;
        }
    }
    const std::vector<Vec2> &points = map.road.points;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        if (distanceToSegment(point, points[i], points[i + 1]) < map.road.halfWidth) {
            return Terrain::Road;
        }
    }
    return Terrain::Open;
}

inline float terrainSpeed(UnitClass unitClass, Terrain terrain) {
    const bool cavalry = unitClass == UnitClass::Cavalry;
    switch (terrain) {
    case Terrain::Paddy:
        return cavalry ? kTerrainPaddyCavalry : kTerrainPaddyInfantry;
    case Terrain::Hill:
        return cavalry ? kTerrainHillCavalry : kTerrainHillInfantry;
    case Terrain::Steep:
        return cavalry ? kTerrainSteepCavalry : kTerrainSteepInfantry;
    case Terrain::Road:
        return kTerrainRoad;
    case Terrain::Open:
        return kTerrainOpen;
    }
    return kTerrainOpen;
}

// Height above the plain, for the rules: 0 at the edge of a hill or a ridge, rising evenly to the middle.
inline float heightAt(const MapDef &map, Vec2 point) {
    float height = 0.f;
    for (const Ellipse &hill : map.hills) {
        if (contains(hill, point)) {
            const float alongX = (point.x - hill.cx) / hill.rx;
            const float alongY = (point.y - hill.cy) / hill.ry;
            const float out = std::sqrt(alongX * alongX + alongY * alongY);
            height = std::max(height, (1.f - out) * std::min(hill.rx, hill.ry));
        }
    }
    for (const RidgeDef &ridge : map.ridges) {
        height = std::max(height, ridge.halfWidth - distanceToRidge(ridge, point));
    }
    return height;
}

// 1 fully above, -1 fully below, 0 level.
inline float above(float mine, float theirs) { return std::clamp((mine - theirs) / kHeightFull, -1.f, 1.f); }

// The ground under a whole company, not just its middle. paddy, hill, and steep are the shares of the company on them.
// A road is a matter of the middle alone: it is narrower than any front, and companies string out along it.
struct Ground {
    float paddy = 0.f;
    float hill = 0.f;
    float steep = 0.f;
    bool road = false;
    float height = 0.f;
};

inline Ground groundAt(const MapDef &map, Vec2 pos, float facing, float depth, float frontage) {
    const Vec2 ahead = Vec2{std::cos(facing), std::sin(facing)} * (depth * 0.5f * kGroundSampleReach);
    const Vec2 side = Vec2{-std::sin(facing), std::cos(facing)} * (frontage * 0.5f * kGroundSampleReach);
    int paddy = 0;
    int hill = 0;
    int steep = 0;
    Ground ground;
    for (int row = -1; row <= 1; ++row) {
        for (int column = -1; column <= 1; ++column) {
            const Vec2 point = pos + ahead * static_cast<float>(row) + side * static_cast<float>(column);
            const bool sheer = steepAt(map, point);
            const bool wet = !sheer && std::any_of(map.paddies.begin(), map.paddies.end(),
                                                   [&](const Aabb &box) { return contains(box, point); });
            const float height = heightAt(map, point);
            paddy += wet ? 1 : 0;
            steep += sheer ? 1 : 0;
            hill += !wet && !sheer && height > 0.f ? 1 : 0;
            ground.height += height / 9.f;
        }
    }
    ground.road = terrainAt(map, pos) == Terrain::Road;
    ground.paddy = static_cast<float>(paddy) / 9.f;
    ground.hill = static_cast<float>(hill) / 9.f;
    ground.steep = static_cast<float>(steep) / 9.f;
    return ground;
}

// How steeply the ground climbs in a direction: 1 straight up, -1 straight down.
inline float slopeAlong(const MapDef &map, Vec2 pos, float facing) {
    const Vec2 step = Vec2{std::cos(facing), std::sin(facing)} * kSlopeProbe;
    return std::clamp((heightAt(map, pos + step) - heightAt(map, pos)) / kSlopeProbe, -1.f, 1.f);
}

// The pace the ground allows, each part of the company counting for its share.
inline float groundSpeed(UnitClass unitClass, const Ground &ground, float slope) {
    const float rough = terrainSpeed(unitClass, Terrain::Hill);
    const float hill = rough + (kTerrainDownhill - rough) * std::max(0.f, -slope);
    const float rest = 1.f - ground.paddy - ground.hill - ground.steep;
    return ground.paddy * terrainSpeed(unitClass, Terrain::Paddy) + ground.hill * hill +
           ground.steep * terrainSpeed(unitClass, Terrain::Steep) +
           rest * terrainSpeed(unitClass, ground.road ? Terrain::Road : Terrain::Open);
}

} // namespace tq
