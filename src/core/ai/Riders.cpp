// How horse carries out an attack order (C9): in line, as a wedge, or riding round the target and shooting until it
// shows an opening. The behaviour tree in Mind.cpp puts these questions and actions in order. Once the horses are at
// the charge or in contact, the charge and melee rules have them.

#include "core/ai/Mind.h"
#include "core/math/Geometry.h"
#include "core/rules/Combat.h"
#include "core/sim/Battle.h"

#include <algorithm>
#include <cmath>

namespace tq {
namespace {

bool alive(const Unit &unit) { return unit.state != UnitState::Gone; }

bool fighting(const Unit &unit) { return unit.state == UnitState::Steady || unit.state == UnitState::Wavering; }

float distance(Vec2 from, Vec2 to) {
    const Vec2 delta = to - from;
    return std::sqrt(dot(delta, delta));
}

// Nothing holds a charge off: the target is shaken, busy with someone else, or turned away. Spears stop horse in front
// of them even when they are shaken.
bool openTo(const Unit &rider, const Unit &target, bool spears) {
    return !fighting(target) || (target.state == UnitState::Wavering && !spears) || !target.contacts.empty() ||
           facedSide(target, rider.pos) != ContactSide::Front;
}

} // namespace

const Unit &Mind::target() const { return battle_.units_[unit_.order.target]; }

bool Mind::targetOpen() const { return openTo(unit_, target(), battle_.typeOf(target()).pike); }

bool Mind::noTarget() {
    return unit_.order.type != Order::Type::Attack || unit_.order.target >= battle_.units_.size() || !alive(target());
}

// Fighting, or too close at the charge to change the plan. Riders pull up later before spears that have closed ranks.
bool Mind::committed() {
    const float last = battle_.typeOf(target()).pike && !targetOpen() ? kCircleShotMeters : kRiderWedgeMeters;
    return !unit_.contacts.empty() || (unit_.charging && distance(unit_.pos, target().pos) < last);
}

bool Mind::circling() { return unit_.act == RiderAct::Circle; }

// Half way round at least, so that every ride shoots, and then as soon as something gives.
bool Mind::openingShown() { return !fighting(target()) || (unit_.lap >= kRiderLapMin && targetOpen()); }

// Wider out there is room to get up to speed.
bool Mind::swingOut() {
    unit_.act = RiderAct::Swing;
    return true;
}

// Without a shot left there is nothing to ride round for: draw off out of reach instead of riding into the spears.
bool Mind::keepCircling() {
    if (!fighting(target())) {
        return false;
    }
    if (unit_.ammo <= 0 && unit_.lap >= kRiderLapMin) {
        drawOff();
    }
    return true;
}

void Mind::drawOff() {
    const Vec2 out = unit_.pos - target().pos;
    const float gap = std::max(distance(target().pos, unit_.pos), 1.f);
    const MapDef &map = battle_.scenario_.map;
    const Vec2 point = target().pos + out * (kDrawOffMeters / gap);
    unit_.order = {};
    unit_.order.type = Order::Type::Move;
    unit_.order.point = {std::clamp(point.x, kOrderEdge, map.width - kOrderEdge),
                         std::clamp(point.y, kOrderEdge, map.height - kOrderEdge)};
    unit_.act = RiderAct::None;
}

bool Mind::swinging() { return unit_.act == RiderAct::Swing; }

// Free spears would swing round to meet a charge from here before it arrives.
bool Mind::spearsTurnInTime() const {
    const Unit &spears = target();
    const UnitType &type = battle_.typeOf(spears);
    if (!type.pike || !fighting(spears) || !spears.contacts.empty()) {
        return false;
    }
    const Vec2 out = unit_.pos - spears.pos;
    const float off = std::fabs(angDiff(std::atan2(out.y, out.x), spears.facing));
    const float turned = type.turn * distance(unit_.pos, spears.pos) / battle_.typeOf(unit_).run;
    return off - turned < kRiderBlindArc;
}

bool Mind::turnIn() {
    if (!targetOpen()) {
        // It has turned to meet them or formed a ring: round again.
        unit_.act = RiderAct::Circle;
        unit_.lap = 0.f;
        return true;
    }
    if (!readyToCharge(unit_) || distance(unit_.pos, target().pos) < kSwingMeters - kSwingSlop || spearsTurnInTime()) {
        return true;
    }
    unit_.act = RiderAct::Charge;
    takeFormation(unit_, battle_.typeOf(unit_), Formation::Line);
    return true;
}

bool Mind::farOff() { return distance(unit_.pos, target().pos) > kRiderPlanMeters; }

bool Mind::wantsCircle() { return battle_.planAttack(unit_.id, target().id) == Tactic::Circle; }

bool Mind::circle() {
    // The way round that starts toward the target's back.
    const Vec2 out = unit_.pos - target().pos;
    const float around = angDiff(std::atan2(out.y, out.x), target().facing);
    unit_.turnWay = around >= 0.f ? 1.f : -1.f;
    unit_.act = RiderAct::Circle;
    unit_.lap = 0.f;
    takeFormation(unit_, battle_.typeOf(unit_), Formation::Column);
    return true;
}

bool Mind::wantsWedge() { return battle_.planAttack(unit_.id, target().id) == Tactic::Wedge; }

bool Mind::wedge() {
    unit_.act = RiderAct::None;
    takeFormation(unit_, battle_.typeOf(unit_), Formation::Wedge);
    return true;
}

bool Mind::line() {
    unit_.act = RiderAct::None;
    if (unit_.formation != Formation::Wedge || unit_.tactic == Tactic::Line) {
        takeFormation(unit_, battle_.typeOf(unit_), Formation::Line);
    }
    return true;
}

Tactic Battle::planAttack(UnitId attackerId, UnitId targetId) const {
    const Unit &rider = unit(attackerId);
    const Unit &target = unit(targetId);
    const UnitType &type = typeOf(rider);
    if (type.cls != UnitClass::Cavalry) {
        return Tactic::Line;
    }
    const float gap = distance(rider.pos, target.pos);
    const bool open = openTo(rider, target, typeOf(target).pike);
    const bool canShoot = type.threeEyedGun && rider.ammo > 0 && fighting(target);
    if (rider.tactic == Tactic::Circle && canShoot && !(rider.act == RiderAct::Charge && open)) {
        return Tactic::Circle;
    }
    if (rider.tactic == Tactic::Wedge && gap > kRiderWedgeMeters && readyToCharge(rider)) {
        return Tactic::Wedge;
    }
    if (rider.tactic != Tactic::Auto || scenario_.ai.doctrine != AiDoctrine::Terrain || !options_.aiEnabled || open) {
        return Tactic::Line;
    }
    // A steady front. Spears stop any charge, so shoot at them, unless guns would shoot back.
    if (typeOf(target).pike) {
        if (!canShoot || type.general) {
            return Tactic::Line;
        }
        for (const Unit &other : units_) {
            if (other.side != rider.side && fighting(other) && typeOf(other).range > 0.f &&
                distance(other.pos, target.pos) < kRiderGunMeters) {
                return Tactic::Line;
            }
        }
        return Tactic::Circle;
    }
    return gap > kRiderWedgeMeters && readyToCharge(rider) ? Tactic::Wedge : Tactic::Line;
}

void Battle::ridersThink() {
    for (Unit &unit : units_) {
        riderThink(unit);
    }
}

void Battle::riderThink(Unit &unit) {
    if (unit.side == Side::Ming && fighting(unit) && unit.order.type == Order::Type::Attack &&
        typeOf(unit).cls == UnitClass::Cavalry) {
        Mind(*this, unit, {}, {}).ride();
    }
}

} // namespace tq
