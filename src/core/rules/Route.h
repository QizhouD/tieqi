#pragma once

#include "core/defs/MapDef.h"
#include "core/sim/Types.h"

#include <vector>

namespace tq {

// Whether the straight way passes within so many metres of the crest line of a ridge.
bool ridgeCrossed(const RidgeDef &ridge, Vec2 from, Vec2 to, float within);

// Whether the straight way passes within clear metres of steep ground.
bool crossesSteep(const MapDef &map, Vec2 from, Vec2 to, float clear);

// The ways round steep heights (B2). Only a map with ridges needs one. The grid is made once from the map; finding a
// way is deterministic and changes nothing.
class RouteMap {
  public:
    RouteMap() = default;
    explicit RouteMap(const MapDef &map);

    bool needed() const { return !steep_.empty(); }
    // The corners to turn on the way, ending with the goal itself. Crossing steep ground is allowed when every way
    // round is far longer, or when the goal stands on it.
    std::vector<Vec2> find(const MapDef &map, Vec2 from, Vec2 to) const;

  private:
    int cellOf(Vec2 point) const;
    Vec2 centreOf(int cell) const;

    int cols_ = 0;
    int rows_ = 0;
    std::vector<bool> steep_;
};

} // namespace tq
