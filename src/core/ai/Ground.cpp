// The terrain doctrine: hold good ground, receive charges in place, strike only what is spent and close, and advance by
// bounds from one piece of ground to the next. The behaviour trees in Mind.cpp put these actions in order.

#include "core/ai/Ground.h"

#include "core/ai/Ai.h"
#include "core/ai/Mind.h"
#include "core/math/Geometry.h"
#include "core/rules/Combat.h"
#include "core/rules/Terrain.h"
#include "core/sim/Battle.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace tq {
namespace {

bool fighting(const Unit &unit) { return unit.state == UnitState::Steady || unit.state == UnitState::Wavering; }

float distance(Vec2 from, Vec2 to) {
    const Vec2 delta = to - from;
    return std::sqrt(dot(delta, delta));
}

float bearing(Vec2 from, Vec2 to) { return std::atan2(to.y - from.y, to.x - from.x); }

Vec2 heading(float angle) { return {std::cos(angle), std::sin(angle)}; }

void order(Unit &unit, Order::Type type) {
    unit.order = {};
    unit.order.type = type;
}

void stand(Unit &unit, float face) {
    order(unit, Order::Type::Hold);
    unit.order.face = face;
}

void march(Unit &unit, Vec2 point, float face) {
    order(unit, Order::Type::Move);
    unit.order.point = point;
    unit.order.face = face;
}

void strike(Unit &unit, UnitId target) {
    order(unit, Order::Type::Attack);
    unit.order.target = target;
    unit.stance = AiStance::Counter;
}

float standoffOf(AiRole role) {
    switch (role) {
    case AiRole::Gunner:
        return kAiStandGun;
    case AiRole::PikeLine:
        return kAiStandPike;
    default:
        return kAiStandShock;
    }
}

float leashOf(AiRole role) { return role == AiRole::PikeLine ? kAiLeashPike : kAiLeashShock; }

bool advancing(const Unit &unit) { return unit.order.type == Order::Type::Move && unit.stance == AiStance::Bound; }

} // namespace

float groundCover(const MapDef &map, Vec2 point, float toward, bool guns) {
    const Terrain own = terrainAt(map, point);
    const float height = heightAt(map, point);
    const auto charge = [&](float angle) {
        const Vec2 from = point + heading(angle) * kAiPostReach;
        // Mud takes the horses' pace as well as the shock.
        const bool wet = own == Terrain::Paddy || terrainAt(map, from) == Terrain::Paddy;
        const float over = above(heightAt(map, from), height);
        float factor = wet ? kChargePaddy * kTerrainPaddyCavalry : 1.f;
        if (over < 0.f) {
            factor *= 1.f + (1.f - kChargeUphill * kTerrainHillCavalry) * over;
        } else {
            factor *= 1.f + (kChargeDownhill - 1.f) * over;
        }
        return 1.f - factor;
    };
    float cover = kAiPostFront * charge(toward) + kAiPostFlank * charge(toward - kAiPostFlankAngle) +
                  kAiPostFlank * charge(toward + kAiPostFlankAngle);
    if (guns) {
        float slowed = 0.f;
        for (int i = 1; i <= kAiPostFieldSamples; ++i) {
            const Vec2 ahead = point + heading(toward) * (kAiPostFieldStep * static_cast<float>(i));
            slowed += std::max(0.f, 1.f - terrainSpeed(UnitClass::Cavalry, terrainAt(map, ahead)));
        }
        cover += kAiPostField * slowed / static_cast<float>(kAiPostFieldSamples);
        if (own == Terrain::Paddy) {
            cover -= kAiPostWetGun;
        }
    }
    return cover;
}

bool chargesAt(const Unit &rider, const Unit &self) {
    return rider.charging && distance(rider.pos, self.pos) < kAiBraceMeters &&
           std::fabs(angDiff(bearing(rider.pos, self.pos), rider.facing)) < kAiBraceArc;
}

// Companies cannot march through each other, so a post behind a neighbour would only end in shoving.
bool Battle::pathClear(const Unit &unit, Vec2 point, std::span<const UnitId> japanese) const {
    for (UnitId id : japanese) {
        const Unit &other = units_[id];
        if (other.id == unit.id || other.isFragment) {
            continue;
        }
        const float now = distance(unit.pos, other.pos);
        const float closest = distanceToSegment(other.pos, unit.pos, point);
        if (closest < kAiPathClear && closest < now - 1.f) {
            return false;
        }
    }
    return true;
}

// The best ground within radius of the anchor, less the walk to it. Posts keep clear of the rest of the line, and the
// nearest Ming unit able to fight stays between standoff and reach away, and the way there does not run through another
// company. Nothing when no such ground is left.
std::optional<Vec2> Battle::choosePost(const Unit &unit, Vec2 anchor, float radius, float standoff, float reach,
                                       std::span<const UnitId> ming, std::span<const UnitId> japanese) const {
    const bool guns = typeOf(unit).ai == AiRole::Gunner;
    std::optional<Vec2> best;
    float bestScore = 0.f;
    const int steps = static_cast<int>(radius / kAiPostStep);
    for (int row = -steps; row <= steps; ++row) {
        for (int col = -steps; col <= steps; ++col) {
            const Vec2 offset = Vec2{static_cast<float>(col), static_cast<float>(row)} * kAiPostStep;
            const Vec2 point = anchor + offset;
            const float walk = std::sqrt(dot(offset, offset));
            if (walk > radius || point.x < kOrderEdge || point.y < kOrderEdge ||
                point.x > scenario_.map.width - kOrderEdge || point.y > scenario_.map.height - kOrderEdge ||
                steepAt(scenario_.map, point)) {
                continue;
            }
            float nearest = -1.f;
            float toward = -std::numbers::pi_v<float> / 2.f;
            for (UnitId id : ming) {
                if (!fighting(units_[id])) {
                    continue;
                }
                const float gap = distance(point, units_[id].pos);
                if (nearest < 0.f || gap < nearest) {
                    nearest = gap;
                    toward = bearing(point, units_[id].pos);
                }
            }
            if (nearest >= 0.f && (nearest < standoff || nearest > reach)) {
                continue;
            }
            const Vec2 ahead = heading(toward);
            const Vec2 side{-ahead.y, ahead.x};
            bool crowded = false;
            for (UnitId id : japanese) {
                const Unit &other = units_[id];
                if (other.id == unit.id) {
                    continue;
                }
                const Vec2 delta = (other.post ? *other.post : other.pos) - point;
                if (std::fabs(dot(delta, side)) < kAiPostGapSide && std::fabs(dot(delta, ahead)) < kAiPostGapDepth) {
                    crowded = true;
                    break;
                }
            }
            if (crowded || !pathClear(unit, point, japanese)) {
                continue;
            }
            const float score = groundCover(scenario_.map, point, toward, guns) - kAiPostTravel * walk;
            if (!best || score > bestScore) {
                best = point;
                bestScore = score;
            }
        }
    }
    return best;
}

// Local superiority: the Japanese units close enough to help, this one included, are at least as many as the Ming units
// close enough to help the target, and at least three.
bool Battle::outnumbers(const Unit &unit, const Unit &target, std::span<const UnitId> ming,
                        std::span<const UnitId> japanese) const {
    int ours = 1;
    for (UnitId id : japanese) {
        const Unit &other = units_[id];
        if (other.id != unit.id && !typeOf(other).general && !other.isFragment && other.state == UnitState::Steady &&
            distance(other.pos, target.pos) < kAiSallySupport) {
            ours += 1;
        }
    }
    int theirs = 0;
    for (UnitId id : ming) {
        if (fighting(units_[id]) && distance(units_[id].pos, target.pos) < kAiSallyGuard) {
            theirs += 1;
        }
    }
    return ours > theirs || (ours == theirs && ours >= kAiSallyUnits);
}

// Far from the enemy the line marches together. Close by, bounds alternate: guns and foot take turns, so one of them
// always stands and covers the other, and whoever is farther back goes first.
bool Battle::mayAdvance(const Unit &unit, float gap, std::span<const UnitId> japanese) const {
    if (gap > kAiMarchMeters) {
        return true;
    }
    const bool guns = typeOf(unit).ai == AiRole::Gunner;
    for (UnitId id : japanese) {
        const Unit &other = units_[id];
        if (other.id == unit.id || typeOf(other).general || other.isFragment || other.vanguard != unit.vanguard ||
            distance(other.pos, unit.pos) > kAiGroupMeters) {
            continue;
        }
        if (!other.contacts.empty() || other.stance == AiStance::Brace) {
            return false;
        }
        if ((typeOf(other).ai == AiRole::Gunner) == guns) {
            continue;
        }
        if (advancing(other)) {
            return false;
        }
        float otherGap = -1.f;
        for (const Unit &rider : units_) {
            if (rider.side == Side::Ming && fighting(rider)) {
                const float reach = distance(other.pos, rider.pos);
                otherGap = otherGap < 0.f ? reach : std::min(otherGap, reach);
            }
        }
        const float stand = standoffOf(typeOf(other).ai);
        if (otherGap > stand + kAiBoundSlop && otherGap - gap > kAiBoundLead) {
            return false;
        }
    }
    return true;
}

// Generals of the van stand behind the middle of the line they lead, clear of its rearmost company.
void Battle::holdLeader(Unit &unit, std::span<const UnitId> japanese) {
    Vec2 sum{};
    Vec2 look{};
    int count = 0;
    const auto led = [&](const Unit &other) {
        return !typeOf(other).general && !other.isFragment && other.vanguard == unit.vanguard &&
               other.state == UnitState::Steady && distance(other.pos, unit.pos) < kAiGroupMeters;
    };
    for (UnitId id : japanese) {
        const Unit &other = units_[id];
        if (led(other)) {
            sum = sum + other.pos;
            look = look + heading(other.facing);
            count += 1;
        }
    }
    if (count == 0 || (look.x == 0.f && look.y == 0.f)) {
        stand(unit, unit.facing);
        return;
    }
    const float face = std::atan2(look.y, look.x);
    const Vec2 ahead = heading(face);
    const Vec2 middle = sum * (1.f / static_cast<float>(count));
    float rear = 0.f;
    for (UnitId id : japanese) {
        const Unit &other = units_[id];
        if (led(other)) {
            rear = std::min(rear, dot(other.pos - middle, ahead));
        }
    }
    const Vec2 place = middle + ahead * (rear - kAiLeaderBehind);
    unit.post = place;
    if (distance(unit.pos, place) > kAiLeaderSlop) {
        march(unit, place, face);
    } else {
        stand(unit, face);
    }
}

// From the middle of the unit's own line to the middle of the Ming army, so that a marching line stays parallel.
float Battle::marchHeading(const Unit &unit, std::span<const UnitId> ming, std::span<const UnitId> japanese) const {
    Vec2 to{};
    int targets = 0;
    for (UnitId id : ming) {
        if (fighting(units_[id])) {
            to = to + units_[id].pos;
            targets += 1;
        }
    }
    Vec2 from{};
    int marchers = 0;
    for (UnitId id : japanese) {
        const Unit &other = units_[id];
        if (other.vanguard == unit.vanguard && distance(other.pos, unit.pos) < kAiGroupMeters) {
            from = from + other.pos;
            marchers += 1;
        }
    }
    if (targets == 0 || marchers == 0) {
        return unit.facing;
    }
    return bearing(from * (1.f / static_cast<float>(marchers)), to * (1.f / static_cast<float>(targets)));
}

void Battle::holdPost(Unit &unit, std::span<const UnitId> ming, std::span<const UnitId> japanese) {
    const Unit *focus = nullptr;
    float gap = 0.f;
    bool threatened = false;
    for (UnitId id : ming) {
        const Unit &rider = units_[id];
        if (!fighting(rider)) {
            continue;
        }
        const float reach = distance(unit.pos, rider.pos);
        if (focus == nullptr || reach < gap) {
            focus = &rider;
            gap = reach;
        }
        threatened = threatened || (readyToCharge(rider) && reach < kAiThreatMeters);
    }
    if (!unit.post) {
        unit.post = choosePost(unit, unit.pos, kAiPostRadius, 0.f, kAiAnyReach, ming, japanese).value_or(unit.pos);
    }
    const float face = focus == nullptr ? unit.facing : bearing(unit.pos, focus->pos);
    // Bait and blockers stay on their ground.
    const bool pressing = unit.duty == AiDuty::None &&
                          (!unit.vanguard || static_cast<float>(tick_) * kTickSeconds > scenario_.ai.vanguardHoldSec);
    const float standoff = standoffOf(typeOf(unit).ai);
    if (pressing && unit.stance != AiStance::Bound && distance(unit.pos, *unit.post) > kAiPostSlop) {
        // The line is moving up anyway, so dig in here instead of walking back.
        const bool returning = unit.stance == AiStance::Counter && !threatened;
        unit.post = returning
                        ? choosePost(unit, unit.pos, kAiPostRadius, 0.f, kAiAnyReach, ming, japanese).value_or(unit.pos)
                        : unit.pos;
        unit.stance = AiStance::Bound;
    }
    const float away = distance(unit.pos, *unit.post);
    if (away > kAiPostSlop && !threatened) {
        if (unit.stance != AiStance::Bound) {
            unit.stance = AiStance::Hold;
        }
        march(unit, *unit.post, face);
        return;
    }
    if (pressing && focus != nullptr && gap > standoff + kAiBoundSlop && mayAdvance(unit, gap, japanese)) {
        const float stride = std::min(kAiBoundMeters, gap - standoff);
        const float way = gap > kAiMarchMeters ? marchHeading(unit, ming, japanese) : face;
        const Vec2 anchor = unit.pos + heading(way) * stride;
        const float reach = gap > kAiMarchMeters ? gap : gap - stride + kAiBoundSlop;
        const std::optional<Vec2> next =
            choosePost(unit, anchor, kAiBoundRadius, standoff - kAiBoundSlop, reach, ming, japanese);
        if (next && distance(*next, unit.pos) > kAiPostSlop) {
            unit.post = next;
            unit.stance = AiStance::Bound;
            march(unit, *next, face);
            return;
        }
    }
    unit.stance = AiStance::Hold;
    stand(unit, face);
}

// Spears with horse all round them, or coming at a side they cannot turn to in time, close up into a ring and stay in
// it until the horse is gone.
bool Mind::ring() {
    if (unit_.men < kAiRingMen || unit_.state != UnitState::Steady) {
        return false;
    }
    const bool standing = unit_.formation == Formation::Ring;
    bool wanted = false;
    int close = 0;
    float first = 0.f;
    for (UnitId id : ming_) {
        const Unit &rider = battle_.units_[id];
        if (!fighting(rider)) {
            continue;
        }
        const float gap = distance(unit_.pos, rider.pos);
        if (standing && gap < kAiRingKeep) {
            wanted = true;
            break;
        }
        if (gap > kAiRingMeters) {
            // Far enough out there is still time to form before a flank charge arrives.
            wanted = wanted || (chargesAt(rider, unit_) && gap / battle_.typeOf(rider).run > kFormRingSec &&
                                facedSide(unit_, rider.pos) != ContactSide::Front);
            continue;
        }
        const bool round =
            (rider.act == RiderAct::Circle || rider.act == RiderAct::Swing) && rider.order.target == unit_.id;
        const float side = angDiff(bearing(unit_.pos, rider.pos), unit_.facing);
        wanted = wanted || (round && std::fabs(side) > kAiRingArc / 2.f) ||
                 (close > 0 && std::fabs(angDiff(side, first)) > kAiRingArc);
        first = close == 0 ? side : first;
        close += 1;
    }
    if (!wanted) {
        return false;
    }
    if (!standing) {
        stand(unit_, unit_.facing);
        takeFormation(unit_, battle_.typeOf(unit_), Formation::Ring);
        unit_.post = unit_.pos;
    }
    unit_.stance = AiStance::Ring;
    return true;
}

// Horse riding at this company: turn to it and stand. In the grand assault only the spears still do.
bool Mind::brace() {
    const Unit *charger = nullptr;
    float chargerGap = 0.f;
    for (UnitId id : ming_) {
        const Unit &rider = battle_.units_[id];
        const float gap = distance(unit_.pos, rider.pos);
        if (fighting(rider) && chargesAt(rider, unit_) && (charger == nullptr || gap < chargerGap)) {
            charger = &rider;
            chargerGap = gap;
        }
    }
    if (charger == nullptr || (battle_.grandAssault_ && battle_.typeOf(unit_).ai != AiRole::PikeLine)) {
        return false;
    }
    unit_.stance = AiStance::Brace;
    stand(unit_, bearing(unit_.pos, charger->pos));
    return true;
}

// The grand assault hands everyone to the pursuit rules.
bool Mind::assault() {
    if (!battle_.grandAssault_) {
        return false;
    }
    unit_.stance = AiStance::Assault;
    unit_.post.reset();
    return pursue();
}

bool Mind::fallBack() {
    if (unit_.state != UnitState::Wavering || unit_.morale >= capOf(unit_, battle_.typeOf(unit_)) - kAiFallSlack) {
        return false;
    }
    const Unit *near = nullptr;
    float gap = 0.f;
    for (UnitId id : ming_) {
        const Unit &rider = battle_.units_[id];
        const float reach = distance(unit_.pos, rider.pos);
        if (fighting(rider) && (near == nullptr || reach < gap)) {
            near = &rider;
            gap = reach;
        }
    }
    if (near == nullptr || gap <= kAiFallSafe) {
        return false;
    }
    if (unit_.stance != AiStance::FallBack) {
        const MapDef &map = battle_.scenario_.map;
        const Vec2 back = unit_.pos - heading(bearing(unit_.pos, near->pos)) * kAiFallMeters;
        march(unit_,
              {std::clamp(back.x, kOrderEdge, map.width - kOrderEdge),
               std::clamp(back.y, kOrderEdge, map.height - kOrderEdge)},
              bearing(unit_.pos, near->pos));
        unit_.stance = AiStance::FallBack;
    }
    return true;
}

// The best open target inside the leash around the company's ground.
bool Mind::counter() {
    const UnitType &type = battle_.typeOf(unit_);
    const Vec2 home = unit_.post.value_or(unit_.pos);
    const float leash = type.ai != AiRole::PikeLine && battle_.phase_ >= 2 ? kAiLeashPress : leashOf(type.ai);
    const Unit *best = nullptr;
    float bestScore = 0.f;
    for (UnitId id : ming_) {
        const Unit &target = battle_.units_[id];
        const bool current = unit_.order.type == Order::Type::Attack && unit_.order.target == id;
        if (distance(home, target.pos) > leash * (current ? kAiLeashKeep : 1.f)) {
            continue;
        }
        // Men on foot do not run after horse riding round them; they only lunge at it as it comes past.
        const bool riding = target.act == RiderAct::Circle || target.act == RiderAct::Swing;
        if (riding && target.contacts.empty() && fighting(target) &&
            distance(unit_.pos, target.pos) >= kAiLungeMeters) {
            continue;
        }
        const bool sally =
            type.ai == AiRole::Shock && unit_.state == UnitState::Steady &&
            (current || (unit_.recoverSec <= 0.f && battle_.outnumbers(unit_, target, ming_, japanese_)));
        const bool open = sally || !fighting(target) || target.state == UnitState::Wavering || !readyToCharge(target) ||
                          !target.contacts.empty() || distance(unit_.pos, target.pos) < kAiCloseMeters;
        if (!open) {
            continue;
        }
        float score = scoreTarget(unit_, type, target, battle_.typeOf(target), battle_.units_, battle_.defs_);
        if (current) {
            score /= kAiSwitchKeep;
        }
        if (best == nullptr || score > bestScore) {
            best = &target;
            bestScore = score;
        }
    }
    if (best == nullptr) {
        return false;
    }
    strike(unit_, best->id);
    return true;
}

bool Mind::lead() {
    unit_.stance = AiStance::Hold;
    battle_.holdLeader(unit_, japanese_);
    return true;
}

bool Mind::post() {
    battle_.holdPost(unit_, ming_, japanese_);
    return true;
}

} // namespace tq
