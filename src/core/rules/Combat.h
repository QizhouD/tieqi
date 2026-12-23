#pragma once

#include "core/defs/UnitType.h"
#include "core/sim/Unit.h"

namespace tq {

// Which side of a unit an enemy is on. A complete ring faces every way.
ContactSide facedSide(const Unit &defender, Vec2 from);
inline bool formed(const Unit &unit, Formation formation) { return unit.formation == formation && unit.formSec <= 0.f; }
// Sets the formation and the box that goes with it. The company needs time before it counts as formed.
void takeFormation(Unit &unit, const UnitType &type, Formation formation);

struct ChargeDetail {
    float ratio = 0.f;
    ContactSide side = ContactSide::Front;
    bool pikeFront = false;
    float base = 1.f;
    float speed = 1.f;
    float sideMul = 1.f;
    float stateMul = 1.f;
    float gunMul = 1.f;
    bool paddy = false;
    bool uphill = false;
    float pikeMul = 1.f;
    float wedgeMul = 1.f;
    float momentum = 1.f;
    float ownWaver = 1.f;
    float strength = 1.f;
    float defense = 1.f;
};

ChargeDetail chargeCalc(const Unit &attacker, const UnitType &attackerType, const Unit &target,
                        const UnitType &targetType, Terrain attackerTerrain, Terrain targetTerrain, bool predict);

inline bool fastEnough(const Unit &unit, const UnitType &type) {
    return unit.speed >= kFastEnoughSpeed * type.run && unit.runDist >= kFastEnoughDist;
}

struct MeleeDetail {
    float ratio = 0.f;
    ContactSide side = ContactSide::Front;
    float power = 0.f;
    float pair = 1.f;
    bool grind = false;
    float sideMul = 1.f;
    bool pursuit = false;
    float defender = 1.f;
};

// Morale cannot recover past this; it falls with losses.
float capOf(const Unit &unit, const UnitType &type);

float meleePower(const Unit &unit, const UnitType &type, Terrain terrain);
float pairMul(const Unit &left, const UnitType &leftType, const Unit &right, const UnitType &rightType);
MeleeDetail meleeCalc(const Unit &attacker, const UnitType &attackerType, const Unit &target,
                      const UnitType &targetType, Terrain attackerTerrain, Terrain targetTerrain);
void sizeFrag(Unit &unit, const UnitType &type);

} // namespace tq
