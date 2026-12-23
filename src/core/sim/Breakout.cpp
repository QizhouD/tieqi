// The breakout battle (B3, B4): what the Ming can see, the four acts, and the companies that keep coming out of the
// fog. The Japanese AI for it is in core/ai/Siege.cpp.

#include "core/rules/Combat.h"
#include "core/rules/Route.h"
#include "core/rules/Terrain.h"
#include "core/sim/Battle.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace tq {
namespace {

bool alive(const Unit &unit) { return unit.state != UnitState::Gone; }

bool fighting(const Unit &unit) { return unit.state == UnitState::Steady || unit.state == UnitState::Wavering; }

float distance(Vec2 from, Vec2 to) {
    const Vec2 delta = to - from;
    return std::sqrt(dot(delta, delta));
}

std::uint32_t ticksOf(float seconds) {
    return static_cast<std::uint32_t>(std::lround(static_cast<double>(seconds) / static_cast<double>(kTickSeconds)));
}

bool ridgeBetween(const MapDef &map, Vec2 from, Vec2 to) {
    return std::any_of(map.ridges.begin(), map.ridges.end(), [&](const RidgeDef &ridge) {
        return ridgeCrossed(ridge, from, to, ridge.halfWidth * kSightCrest);
    });
}

} // namespace

bool Battle::inSight(Vec2 point) const {
    if (scenario_.fog.sight <= 0.f) {
        return true;
    }
    for (const Unit &unit : units_) {
        if (unit.side != Side::Ming || !alive(unit)) {
            continue;
        }
        const float gap = distance(unit.pos, point);
        if (gap < kSightNear) {
            return true;
        }
        const float farthest = scenario_.fog.sight * (1.f + kSightHeight);
        if (gap > farthest) {
            continue;
        }
        const float height = std::clamp(heightAt(scenario_.map, unit.pos) / kHeightFull, 0.f, 1.f);
        if (gap < scenario_.fog.sight * (1.f + kSightHeight * height) &&
            !ridgeBetween(scenario_.map, unit.pos, point)) {
            return true;
        }
    }
    return false;
}

void Battle::fogStep() {
    if (scenario_.fog.sight <= 0.f) {
        return;
    }
    for (Unit &unit : units_) {
        if (unit.side == Side::Ming || !alive(unit)) {
            continue;
        }
        if (inSight(unit.pos)) {
            unit.seen = true;
            unit.seenSec = kSightLingerSec;
        } else {
            unit.seenSec = std::max(0.f, unit.seenSec - kTickSeconds);
            unit.seen = unit.seenSec > 0.f;
        }
        if (unit.seen) {
            unit.lastSeen = unit.pos;
        }
    }
}

Vec2 Battle::mingCentre() const {
    Vec2 sum{};
    float men = 0.f;
    for (const Unit &unit : units_) {
        if (unit.side == Side::Ming && fighting(unit)) {
            sum = sum + unit.pos * unit.men;
            men += unit.men;
        }
    }
    return men > 0.f ? sum * (1.f / men) : Vec2{scenario_.map.width * 0.5f, 0.f};
}

bool Battle::hidden(Vec2 point) const {
    for (const Unit &unit : units_) {
        if (!alive(unit)) {
            continue;
        }
        if (distance(unit.pos, point) < (unit.side == Side::Ming ? kHiddenMeters : kHiddenGap)) {
            return false;
        }
    }
    return scenario_.fog.sight <= 0.f || !inSight(point);
}

// The nearest place out of sight where a fresh company can come from.
std::optional<Vec2> Battle::hiddenSpot(Vec2 near) const {
    std::optional<Vec2> best;
    for (const Vec2 &spot : scenario_.breakout.refill.spots) {
        if (hidden(spot) && (!best || distance(spot, near) < distance(*best, near))) {
            best = spot;
        }
    }
    return best;
}

void Battle::enterPhase(int phase) {
    phase_ = phase;
    phaseAt_ = tick_;
    Event changed;
    changed.type = Event::Type::PhaseChanged;
    changed.tick = tick_;
    changed.value = static_cast<float>(phase);
    events_.push_back(changed);
}

void Battle::springTrap(bool lured) {
    lured_ = lured;
    trapAt_ = tick_;
    refillAt_ = tick_ + ticksOf(scenario_.breakout.refill.everySec);
    exitOpen_ = true;
    for (Unit &unit : units_) {
        if (unit.side == Side::Jp && unit.duty != AiDuty::Block) {
            unit.duty = AiDuty::Press;
            unit.vanguard = false;
        }
    }
    enterPhase(2);
}

void Battle::spawnAmbush(const AmbushDef &ambush) {
    const std::size_t first = units_.size();
    spawnGroup(ambush.spawnGroup);
    const bool mirrored = ambush.mirror && flipped_;
    const auto flip = [&](Vec2 point) { return mirrored ? Vec2{scenario_.map.width - point.x, point.y} : point; };
    const auto turn = [&](float angle) { return mirrored ? std::numbers::pi_v<float> - angle : angle; };
    for (std::size_t i = first; i < units_.size(); ++i) {
        Unit &unit = units_[i];
        unit.pos = flip(unit.pos);
        // Never out of thin air: with the Ming too close, the company comes from another valley.
        if (scenario_.fog.sight > 0.f && inSight(unit.pos)) {
            unit.pos = hiddenSpot(unit.pos).value_or(unit.pos);
        }
        unit.prevPos = unit.pos;
        unit.facing = turn(unit.facing);
        unit.prevFacing = unit.facing;
        unit.order.point = flip(unit.order.point);
        unit.order.face = turn(unit.order.face.value_or(unit.facing));
        unit.duty = ambush.duty;
        unit.post = unit.order.point;
        unit.seen = scenario_.fog.sight <= 0.f;
        unit.lastSeen = unit.pos;
    }
}

// The ring never runs dry: as long as there is room under the cap, one more company comes out of the fog, from one of
// the three nearest valleys the Ming cannot see.
void Battle::refillRing() {
    const RefillDef &refill = scenario_.breakout.refill;
    if (tick_ < refillAt_) {
        return;
    }
    const float wait = std::max(refill.leastSec, refill.everySec - kRefillFaster * static_cast<float>(refills_));
    refillAt_ = tick_ + ticksOf(wait);
    int near = 0;
    int all = 0;
    for (const Unit &unit : units_) {
        if (unit.side != Side::Jp || !fighting(unit) || unit.isFragment) {
            continue;
        }
        all += 1;
        near += std::any_of(units_.begin(), units_.end(), [&](const Unit &other) {
            return other.side == Side::Ming && fighting(other) && distance(other.pos, unit.pos) < kRingCount;
        });
    }
    if (near >= refill.cap || all >= kRingMost) {
        return;
    }
    const Vec2 centre = mingCentre();
    std::vector<Vec2> spots;
    std::copy_if(refill.spots.begin(), refill.spots.end(), std::back_inserter(spots),
                 [&](Vec2 spot) { return hidden(spot); });
    if (spots.empty()) {
        return;
    }
    std::stable_sort(spots.begin(), spots.end(),
                     [&](Vec2 a, Vec2 b) { return distance(a, centre) < distance(b, centre); });
    const std::size_t choices = std::min<std::size_t>(3, spots.size());
    const auto pick = static_cast<std::size_t>(rng_.uniform() * static_cast<float>(choices));
    const Vec2 spot = spots[std::min(pick, choices - 1)];
    const std::uint16_t type = refill.types[static_cast<std::size_t>(refills_) % refill.types.size()];
    refills_ += 1;
    Unit unit = makeUnit(type, spot, std::atan2(centre.y - spot.y, centre.x - spot.x), true, true);
    unit.id = static_cast<UnitId>(units_.size());
    unit.labelKey = refill.labelKey + defs_.types[type].id;
    unit.duty = AiDuty::Press;
    unit.seen = scenario_.fog.sight <= 0.f;
    unit.lastSeen = unit.pos;
    sceneIds_["fresh_" + std::to_string(refills_)] = unit.id;
    units_.push_back(std::move(unit));
}

void Battle::advanceBreakout() {
    const BreakoutDef &breakout = scenario_.breakout;
    const Unit *general = commander();
    if (phase_ == 1) {
        int companies = 0;
        int inside = 0;
        for (const Unit &unit : units_) {
            if (unit.side == Side::Ming && fighting(unit)) {
                companies += 1;
                inside += contains(breakout.basin, unit.pos) ? 1 : 0;
            }
        }
        const bool leading = general != nullptr && alive(*general) && contains(breakout.basin, general->pos);
        const bool deep = leading && static_cast<float>(inside) >= breakout.share * static_cast<float>(companies);
        baitedTicks_ = deep ? baitedTicks_ + 1 : 0;
        if (leading && !warned_) {
            warned_ = true;
            warnedAt_ = tick_;
            // The blockers set out for the pass while the general rides on.
            for (std::size_t i = 0; i < breakout.ambush.size(); ++i) {
                if (breakout.ambush[i].duty == AiDuty::Block) {
                    ambushOut_[i] = true;
                    spawnAmbush(breakout.ambush[i]);
                }
            }
            Event warning;
            warning.type = Event::Type::ScoutWarning;
            warning.tick = tick_;
            warning.pos = general->pos;
            events_.push_back(warning);
        }
        // Once the enemy is on the move the trap closes, whether or not everybody has come along.
        const bool late = warned_ && tick_ - warnedAt_ >= ticksOf(breakout.lingerSec * kLingerLongest);
        if (baitedTicks_ >= ticksOf(breakout.lingerSec) || late) {
            springTrap(true);
        } else if (tick_ >= ticksOf(breakout.latestSec)) {
            springTrap(false);
        }
        return;
    }
    for (std::size_t i = 0; i < breakout.ambush.size(); ++i) {
        if (!ambushOut_[i] && tick_ - trapAt_ >= ticksOf(breakout.ambush[i].afterSec)) {
            ambushOut_[i] = true;
            spawnAmbush(breakout.ambush[i]);
        }
    }
    refillRing();
    if (phase_ == 2 && tick_ - trapAt_ >= ticksOf(breakout.holdAfterSec)) {
        enterPhase(3);
    }
    if (phase_ == 3) {
        callRelief();
    }
}

// The relief rides in from the north, in the player's hands from the start. The last act begins when it strikes the
// men in the pass.
void Battle::callRelief() {
    const ReliefDef &relief = scenario_.breakout.relief;
    const Unit *general = commander();
    if (reliefIds_.empty()) {
        // Nobody rides to the help of a general who is already out.
        if (general == nullptr || !alive(*general)) {
            return;
        }
        float men = stats_.exitedMen;
        for (const Unit &unit : units_) {
            men += unit.side == Side::Ming && fighting(unit) ? unit.men : 0.f;
        }
        const bool hard =
            men < relief.armyMenBelow * totalMing_ || general->men < relief.commanderMenBelow * general->maxMen;
        const std::uint32_t since = tick_ - trapAt_;
        if (since < ticksOf(relief.atSec) && (!hard || since < ticksOf(relief.earliestSec))) {
            return;
        }
        const std::size_t first = units_.size();
        spawnGroup(relief.spawnGroup);
        for (std::size_t i = first; i < units_.size(); ++i) {
            reliefIds_.push_back(units_[i].id);
            reliefMen_ += units_[i].men;
        }
        reliefAt_ = tick_;
        Event arrived;
        arrived.type = Event::Type::Reinforcement;
        arrived.tick = tick_;
        events_.push_back(arrived);
        return;
    }
    const bool struck = std::any_of(reliefIds_.begin(), reliefIds_.end(), [&](UnitId id) {
        return std::any_of(units_.begin(), units_.end(), [&](const Unit &other) {
            return other.duty == AiDuty::Block && fighting(other) &&
                   distance(units_[id].pos, other.pos) < kReliefStrikes;
        });
    });
    if (!struck && tick_ - reliefAt_ < ticksOf(kReliefLongest)) {
        return;
    }
    // The army takes heart; the men in the pass are shaken and leave their line for the new enemy.
    for (Unit &unit : units_) {
        if (unit.side == Side::Ming && fighting(unit)) {
            unit.morale = std::min(capOf(unit, typeOf(unit)), unit.morale + kReliefCheer);
        } else if (unit.duty == AiDuty::Block && fighting(unit)) {
            unit.morale = std::max(kMoraleBreak + 1.f, unit.morale - kReliefDismay);
            unit.duty = AiDuty::Press;
        }
    }
    enterPhase(4);
}

float Battle::broughtOut() const {
    const float army = totalMing_ - reliefMen_;
    return army > 0.f ? (stats_.exitedMen - stats_.exitedRelief) / army : 0.f;
}

// Only the men brought out count. The general's death ends it at once; his leaving does not: the rest still have to
// get out.
void Battle::breakoutVictory() {
    const Unit *general = commander();
    if (general != nullptr && !alive(*general) && general->gone != GoneReason::Withdrawn) {
        const BattleEnd end = general->gone == GoneReason::Fled ? BattleEnd::CommanderFled : BattleEnd::CommanderKilled;
        finish(end, stats_.exitedMen - stats_.exitedRelief, broughtOut(), gradeOf(end, 0.f));
        return;
    }
    if (anyAlive(Side::Ming)) {
        return;
    }
    const BattleEnd end = general == nullptr ? BattleEnd::Routed : BattleEnd::Withdrawn;
    finish(end, stats_.exitedMen - stats_.exitedRelief, broughtOut(), gradeOf(end, broughtOut()));
}

} // namespace tq
