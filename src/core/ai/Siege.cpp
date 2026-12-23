// The breakout battle (B5): the bait that gives ground, and the ring that closes on the Ming and attacks by turns.

#include "core/ai/Mind.h"
#include "core/math/Geometry.h"
#include "core/sim/Battle.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace tq {
namespace {

bool fighting(const Unit &unit) { return unit.state == UnitState::Steady || unit.state == UnitState::Wavering; }

float distance(Vec2 from, Vec2 to) {
    const Vec2 delta = to - from;
    return std::sqrt(dot(delta, delta));
}

float bearing(Vec2 from, Vec2 to) { return std::atan2(to.y - from.y, to.x - from.x); }

void stand(Unit &unit, float face) {
    unit.order = {};
    unit.order.face = face;
}

void march(Unit &unit, Vec2 point, float face) {
    unit.order = {};
    unit.order.type = Order::Type::Move;
    unit.order.point = point;
    unit.order.face = face;
}

} // namespace

// A few companies of foot attack at a time and are relieved by others, so the ring never lets up and never spends
// itself. The nearest rested ones go first.
void Battle::takeTurns(std::span<const UnitId> ming, std::span<const UnitId> japanese) {
    constexpr float kThinkSec = 10.f * kTickSeconds;
    int attacking = 0;
    for (UnitId id : japanese) {
        Unit &unit = units_[id];
        if (unit.turnSec > 0.f) {
            unit.turnSec -= kThinkSec;
            if (unit.turnSec <= 0.f || unit.state != UnitState::Steady) {
                unit.turnSec = -kTurnRestSec;
            } else {
                attacking += 1;
            }
        } else if (unit.turnSec < 0.f) {
            unit.turnSec = std::min(0.f, unit.turnSec + kThinkSec);
        }
    }
    while (attacking < scenario_.breakout.attackers) {
        Unit *next = nullptr;
        float nearest = kTurnReach;
        for (UnitId id : japanese) {
            Unit &unit = units_[id];
            const UnitType &type = typeOf(unit);
            if (unit.duty != AiDuty::Press || unit.turnSec != 0.f || unit.state != UnitState::Steady ||
                type.ai == AiRole::Gunner || type.general || unit.isFragment || !unit.contacts.empty()) {
                continue;
            }
            for (UnitId target : ming) {
                const float gap = distance(unit.pos, units_[target].pos);
                if (fighting(units_[target]) && gap < nearest) {
                    nearest = gap;
                    next = &unit;
                }
            }
        }
        if (next == nullptr) {
            return;
        }
        next->turnSec = kTurnSec;
        attacking += 1;
    }
}

// The beaten front falls back on the second line and then into the basin, so that the Ming follow.
bool Mind::giveGround() {
    const std::vector<Vec2> &line = battle_.scenario_.breakout.baitLine;
    const int broken = battle_.vanguardBroken();
    if (broken < kBaitFirst || line.empty()) {
        return false;
    }
    const Vec2 back = broken < kBaitLast ? line.front() : line.back();
    if (unit_.pos.y > back.y - kPressSlop) {
        return false;
    }
    const Vec2 place{std::clamp(unit_.pos.x, back.x - kBaitSpread, back.x + kBaitSpread), back.y};
    unit_.post = place;
    unit_.stance = AiStance::FallBack;
    march(unit_, place, bearing(unit_.pos, near_->pos));
    return true;
}

// Whoever has the turn goes in. The others stand round the nearest Ming company at the distance of the ring, spread
// out sideways from each other, and come closer as time goes on.
bool Mind::press() {
    const Unit *focus = nullptr;
    float gap = std::numeric_limits<float>::max();
    for (UnitId id : ming_) {
        const Unit &rider = battle_.units_[id];
        const float reach = distance(unit_.pos, rider.pos);
        if (fighting(rider) && reach < gap) {
            focus = &rider;
            gap = reach;
        }
    }
    if (unit_.turnSec > 0.f || focus == nullptr) {
        unit_.stance = AiStance::Assault;
        unit_.post.reset();
        return pursue();
    }
    const bool guns = battle_.typeOf(unit_).ai == AiRole::Gunner;
    const float closed =
        std::clamp(static_cast<float>(battle_.tick_ - battle_.trapAt_) * kTickSeconds / kPressCloseSec, 0.f, 1.f);
    const float ring = kPressFar + ((guns ? kPressGun : kPressNear) - kPressFar) * closed;
    const float face = bearing(unit_.pos, focus->pos);
    const Vec2 out = unit_.pos - focus->pos;
    const float now = std::atan2(out.y, out.x);
    float push = 0.f;
    for (UnitId id : japanese_) {
        const Unit &other = battle_.units_[id];
        const float space = distance(other.pos, unit_.pos);
        if (other.id == unit_.id || other.isFragment || space >= kPressGap) {
            continue;
        }
        const float side = angDiff(now, bearing(focus->pos, other.pos));
        push += (side > 0.f || (side == 0.f && unit_.id > other.id) ? 1.f : -1.f) * (1.f - space / kPressGap);
    }
    push = std::clamp(push, -1.f, 1.f);
    unit_.post = unit_.pos;
    unit_.stance = AiStance::Hold;
    if (gap < ring + kPressSlop && std::fabs(push) * kPressGap < kPressSlop) {
        stand(unit_, face);
        return true;
    }
    const MapDef &map = battle_.scenario_.map;
    const float angle = now + push * kPressSpread;
    const float keep = std::min(gap, ring);
    const Vec2 place = focus->pos + Vec2{std::cos(angle), std::sin(angle)} * keep;
    unit_.stance = AiStance::Bound;
    march(unit_,
          {std::clamp(place.x, kOrderEdge, map.width - kOrderEdge),
           std::clamp(place.y, kOrderEdge, map.height - kOrderEdge)},
          face);
    return true;
}

} // namespace tq
