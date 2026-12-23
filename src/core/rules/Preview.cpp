#include "core/rules/Preview.h"

#include "core/math/Geometry.h"
#include "core/rules/Combat.h"

#include <algorithm>
#include <cmath>

namespace tq {
namespace {

bool fighting(const Unit &unit) { return unit.state == UnitState::Steady || unit.state == UnitState::Wavering; }

float lengthOf(Vec2 value) { return std::sqrt(dot(value, value)); }

void addMod(Preview &preview, ModKind kind, float value) { preview.mods.push_back(Modifier{kind, value}); }

Verdict chargeVerdict(const ChargeDetail &detail, const Unit &target) {
    if (detail.pikeFront) {
        return Verdict::PikeWall;
    }
    if (!fighting(target)) {
        return Verdict::Pursuit;
    }
    if (detail.ratio >= kImpactBreak) {
        return Verdict::Breaks;
    }
    if (detail.ratio >= kPreviewFavored) {
        return Verdict::Favored;
    }
    if (detail.ratio >= kPreviewEven) {
        return Verdict::Even;
    }
    return Verdict::Unfavored;
}

void addChargeMods(Preview &preview, const ChargeDetail &detail) {
    if (detail.base != 1.f) {
        addMod(preview, ModKind::Impact, detail.base);
    }
    if (detail.speed < kModSpeed) {
        addMod(preview, ModKind::Speed, detail.speed);
    }
    if (detail.side == ContactSide::Flank) {
        addMod(preview, ModKind::Flank, detail.sideMul);
    } else if (detail.side == ContactSide::Rear) {
        addMod(preview, ModKind::Rear, detail.sideMul);
    }
    if (detail.stateMul == kChargeWavering) {
        addMod(preview, ModKind::Wavering, detail.stateMul);
    } else if (detail.stateMul == kChargeBroken) {
        addMod(preview, ModKind::Routing, detail.stateMul);
    }
    if (detail.gunMul == kChargeReloadMul) {
        addMod(preview, ModKind::Reloading, detail.gunMul);
    } else if (detail.gunMul == kChargeUnformedMul) {
        addMod(preview, ModKind::Unformed, detail.gunMul);
    }
    if (detail.paddy < 1.f) {
        addMod(preview, ModKind::Paddy, detail.paddy);
    }
    if (detail.height < kModHeightLow) {
        addMod(preview, ModKind::Uphill, detail.height);
    } else if (detail.height > kModHeightHigh) {
        addMod(preview, ModKind::Downhill, detail.height);
    }
    if (detail.wind < 1.f) {
        addMod(preview, ModKind::Wind, detail.wind);
    }
    if (detail.pikeFront) {
        addMod(preview, ModKind::Pike, detail.pikeMul);
    }
    if (detail.wedgeMul != 1.f) {
        addMod(preview, ModKind::Wedge, detail.wedgeMul);
    }
    if (detail.momentum != 1.f) {
        addMod(preview, ModKind::Momentum, detail.momentum);
    }
    if (detail.ownWaver != 1.f) {
        addMod(preview, ModKind::OwnWavering, detail.ownWaver);
    }
    if (detail.strength < kModStrength) {
        addMod(preview, ModKind::Strength, detail.strength);
    }
    if (std::fabs(detail.defense - 1.f) > kModDefense) {
        addMod(preview, ModKind::Defense, 1.f / detail.defense);
    }
}

} // namespace

Unit arrivalOf(const Battle &battle, const Unit &attacker, const Unit &target) {
    const MapDef &map = battle.scenario().map;
    const UnitType &type = battle.typeOf(attacker);
    const bool cavalry = type.cls == UnitClass::Cavalry;
    const float reach = cavalry ? kCavalryChargeMeters : kInfantryChargeMeters;
    const Obb mark = obb(target.pos, target.facing, target.depth, target.frontage, kContactInflate);
    Unit unit = attacker;
    // The same steps as Battle::moveUnit takes for an attack order.
    for (int tick = 0; tick < kPreviewTicks; ++tick) {
        if (sat(obb(unit.pos, unit.facing, unit.depth, unit.frontage, kContactInflate), mark)) {
            break;
        }
        const Vec2 delta = target.pos - unit.pos;
        const float gap = lengthOf(delta);
        const Ground ground = battle.groundOf(unit);
        const float slope = slopeAlong(map, unit.pos, unit.facing);
        if (cavalry) {
            const float change = breathRate(type, unit.speed, false, ground, slope) * kTickSeconds;
            unit.stamina = std::clamp(unit.stamina + change, 0.f, kStaminaMax);
            unit.blown = windOf(unit) == Wind::Exhausted && unit.stamina < kStaminaReady;
        }
        unit.recoverSec = std::max(0.f, unit.recoverSec - kTickSeconds);
        const bool charge =
            type.run > 0.f &&
            (unit.charging ? gap < reach * kChargeKeep : readyToCharge(unit) && gap > kChargeMinMeters && gap < reach);
        if (charge && !unit.charging) {
            unit.runDist = 0.f;
        }
        unit.charging = charge;
        const float want = std::atan2(delta.y, delta.x);
        unit.facing = turnToward(unit.facing, want, type.turn * (charge ? kChargeTurn : 1.f) * kTickSeconds);
        const float run = type.run * (cavalry ? windRun(windOf(unit)) : 1.f);
        const float pace = (charge ? run : type.walk) * alignOf(type.cls, std::fabs(angDiff(want, unit.facing)));
        unit.speed = rideSpeed(type, unit.speed, pace, charge, ground, slope);
        unit.pos = unit.pos + Vec2{std::cos(unit.facing), std::sin(unit.facing)} * (unit.speed * kTickSeconds);
        unit.runDist += charge ? unit.speed * kTickSeconds : 0.f;
    }
    return unit;
}

Preview previewAttack(const Battle &battle, UnitId attackerId, UnitId targetId) {
    const Unit &attacker = battle.unit(attackerId);
    const Unit &target = battle.unit(targetId);
    const UnitType &attackerType = battle.typeOf(attacker);
    const UnitType &targetType = battle.typeOf(target);
    const float distance = lengthOf(target.pos - attacker.pos);
    Unit planned = arrivalOf(battle, attacker, target);
    const bool mayCharge = attackerType.run > 0.f && readyToCharge(attacker) && distance > kChargeMinMeters;
    // Riders who cannot get up to speed only push into the melee.
    const bool canCharge = mayCharge && planned.charging && fastEnough(planned, attackerType);

    Preview preview;
    if (attackerType.run > 0.f && attacker.recoverSec > 0.f) {
        preview.notes.push_back(NoteKind::Recovering);
    }
    if (attackerType.run > 0.f && attacker.blown) {
        preview.notes.push_back(NoteKind::Blown);
    }
    if (mayCharge && !canCharge) {
        preview.notes.push_back(NoteKind::TooSlow);
    }
    if (attackerType.run > 0.f && distance <= kChargeMinMeters) {
        preview.notes.push_back(NoteKind::TooClose);
    }
    if (canCharge) {
        for (const Unit &other : battle.units()) {
            if (other.side == attacker.side || !fighting(other)) {
                continue;
            }
            const UnitType &otherType = battle.typeOf(other);
            if (otherType.range <= 0.f || other.reloadSec > kVolleyReloadSec || other.stillSec < kVolleyStillSec) {
                continue;
            }
            if (lengthOf(other.pos - target.pos) >= kVolleyNearTarget) {
                continue;
            }
            if (lengthOf(other.pos - attacker.pos) >= otherType.range + kVolleyApproach) {
                continue;
            }
            const float aim = std::atan2(attacker.pos.y - other.pos.y, attacker.pos.x - other.pos.x);
            if (std::fabs(angDiff(aim, other.facing)) >= kVolleyAim) {
                continue;
            }
            preview.notes.push_back(NoteKind::VolleyThreat);
            break;
        }
    }
    if (attacker.state == UnitState::Wavering) {
        preview.notes.push_back(NoteKind::OwnWavering);
    }
    if (attackerType.threeEyedGun && attacker.ammo <= 0) {
        preview.notes.push_back(NoteKind::NoShot);
    }

    preview.side = facedSide(target, attacker.pos);
    if (!canCharge) {
        const MeleeDetail detail =
            meleeCalc(attacker, attackerType, target, targetType, battle.groundOf(planned), battle.groundOf(target));
        preview.kind = Preview::Kind::Melee;
        preview.ratio = detail.ratio;
        preview.side = detail.side;
        if (detail.ratio >= kPreviewMeleeFavored) {
            preview.verdict = Verdict::Favored;
        } else if (detail.ratio >= kPreviewEven) {
            preview.verdict = Verdict::Even;
        } else {
            preview.verdict = Verdict::Unfavored;
        }
        if (detail.power != 1.f) {
            addMod(preview, ModKind::Melee, detail.power);
        }
        if (detail.height > 1.f) {
            addMod(preview, ModKind::HighGround, detail.height);
        }
        if (detail.pair < 1.f) {
            addMod(preview, ModKind::PikeWall, detail.pair);
        }
        if (detail.grind) {
            addMod(preview, ModKind::CavalryGrind, kMeleeGrind);
        }
        if (detail.sideMul > 1.f) {
            const ModKind kind = detail.pursuit ? ModKind::Pursuit
                                                : (detail.side == ContactSide::Flank ? ModKind::Flank : ModKind::Rear);
            addMod(preview, kind, detail.sideMul);
        }
        if (detail.defender != 1.f) {
            addMod(preview, ModKind::Melee, detail.defender);
        }
        return preview;
    }
    const Tactic plan = battle.planAttack(attackerId, targetId);
    if (plan == Tactic::Wedge) {
        planned.formation = Formation::Wedge;
        planned.formSec = 0.f;
        preview.notes.insert(preview.notes.begin(), NoteKind::Wedge);
    } else if (plan == Tactic::Circle) {
        preview.notes.insert(preview.notes.begin(), NoteKind::Circle);
    }
    const ChargeDetail detail =
        chargeCalc(planned, attackerType, target, targetType, battle.groundOf(planned), battle.groundOf(target));
    preview.kind = Preview::Kind::Charge;
    preview.ratio = detail.ratio;
    preview.side = detail.side;
    preview.verdict = plan == Tactic::Circle ? Verdict::Circle : chargeVerdict(detail, target);
    addChargeMods(preview, detail);
    return preview;
}

} // namespace tq
