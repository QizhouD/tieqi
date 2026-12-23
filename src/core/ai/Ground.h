#pragma once

#include "core/defs/MapDef.h"
#include "core/defs/UnitType.h"
#include "core/sim/Unit.h"

namespace tq {

// How much the ground at a point helps a unit receive a charge coming from the direction toward: 0 is open ground,
// 0.5 is a paddy on every side. It reads the same terrain factors as the charge rules. Guns also value slow ground in
// front of them.
float groundCover(const MapDef &map, Vec2 point, float toward, bool guns);

// A Ming unit that is charging, still far enough to matter, and riding at this unit.
bool chargesAt(const Unit &rider, const Unit &self);

} // namespace tq
