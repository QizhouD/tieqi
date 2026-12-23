#pragma once

#include "core/defs/UnitType.h"
#include "core/rules/Terrain.h"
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
    // Mud under either side, and the difference in height.
    float paddy = 1.f;
    float height = 1.f;
    float wind = 1.f;
    float pikeMul = 1.f;
    float wedgeMul = 1.f;
    float momentum = 1.f;
    float ownWaver = 1.f;
    float strength = 1.f;
    float defense = 1.f;
};

ChargeDetail chargeCalc(const Unit &attacker, const UnitType &attackerType, const Unit &target,
                        const UnitType &targetType, const Ground &attackerGround, const Ground &targetGround);

// Whether the horses have the breath and the men the time to begin a charge.
inline bool readyToCharge(const Unit &unit) { return unit.recoverSec <= 0.f && !unit.blown; }
// What the horses' breath leaves of the full run, the shock of a charge, and the power in melee.
float windRun(Wind wind);
float windCharge(Wind wind);
float windMelee(Wind wind);
// The share of its pace a company keeps with its heading this far off.
float alignOf(UnitClass unitClass, float diff);
// Speed after one tick on this ground, toward the pace asked for. Speed is the true speed over the ground: slope, mud,
// a turn and tired horses all take it down, and the charge rules read what is left.
float rideSpeed(const UnitType &type, float speed, float pace, bool charge, const Ground &ground, float slope);
// The change in a horse company's stamina per second. Spent at the gallop, in mud, uphill and in the press; won back at
// a stand or a walk, sooner on the road and not at all in the mud.
float breathRate(const UnitType &type, float speed, bool engaged, const Ground &ground, float slope);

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
    float height = 1.f;
    float defender = 1.f;
};

// Morale cannot recover past this; it falls with losses.
float capOf(const Unit &unit, const UnitType &type);

float meleePower(const Unit &unit, const UnitType &type, const Ground &ground);
// The advantage in melee of standing above the other side.
float highGround(const Ground &mine, const Ground &theirs);
float pairMul(const Unit &left, const UnitType &leftType, const Unit &right, const UnitType &rightType);
MeleeDetail meleeCalc(const Unit &attacker, const UnitType &attackerType, const Unit &target,
                      const UnitType &targetType, const Ground &attackerGround, const Ground &targetGround);
void sizeFrag(Unit &unit, const UnitType &type);

} // namespace tq
