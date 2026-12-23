#include "Policy.h"

#include "core/rules/Combat.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace tq {
namespace {

float distance(Vec2 a, Vec2 b) {
    const Vec2 delta = a - b;
    return std::sqrt(dot(delta, delta));
}

bool alive(const Unit &unit) { return unit.state != UnitState::Gone; }

bool fighting(const Unit &unit) { return unit.state == UnitState::Steady || unit.state == UnitState::Wavering; }

void record(Battle &battle, std::vector<ReplayCommand> &recorded, ReplayCommand command,
            const std::vector<UnitId> &units, UnitId target) {
    if (units.empty()) {
        return;
    }
    Command issued;
    issued.type = command.type;
    issued.units = units;
    issued.target = target;
    issued.tactic = command.tactic.value_or(Tactic::Auto);
    if (command.point) {
        issued.point = *command.point;
    }
    command.tick = battle.tick() + 1;
    recorded.push_back(command);
    battle.submit(std::move(issued));
}

ReplayCommand order(Command::Type type, std::string unit, std::optional<Vec2> point,
                    std::optional<std::string> target) {
    ReplayCommand command;
    command.type = type;
    command.units = {std::move(unit)};
    command.point = point;
    command.target = std::move(target);
    return command;
}

std::vector<UnitId> resolve(const Battle &battle, const std::vector<std::string> &ids) {
    std::vector<UnitId> units;
    for (const std::string &id : ids) {
        if (const std::optional<UnitId> found = battle.sceneUnit(id)) {
            units.push_back(*found);
        }
    }
    return units;
}

std::string sceneOf(const Battle &battle, UnitId id) { return battle.sceneName(id).value_or("#" + std::to_string(id)); }

void withdrawAll(Battle &battle, PolicyState &state, std::vector<ReplayCommand> &recorded) {
    if (state.withdrew) {
        return;
    }
    for (const Unit &unit : battle.units()) {
        if (unit.side == Side::Ming && fighting(unit)) {
            record(battle, recorded,
                   order(Command::Type::Move, sceneOf(battle, unit.id), Vec2{440.f, 20.f}, std::nullopt), {unit.id},
                   kNoUnit);
        }
    }
    state.withdrew = true;
}

constexpr std::uint32_t kRaidEveryTicks = 10;
constexpr float kRaidBackMeters = 230.f;
constexpr float kRaidFreshStamina = 45.f;

// Every fit horse company goes for the nearest arquebusiers or shaken unit; a blown one rides back north.
void raid(Battle &battle, std::vector<ReplayCommand> &recorded) {
    for (const Unit &unit : battle.units()) {
        if (unit.side != Side::Ming || !fighting(unit) || battle.typeOf(unit).general || unit.breaking) {
            continue;
        }
        if (!readyToCharge(unit) || unit.state == UnitState::Wavering) {
            if (unit.order.type != Order::Type::Move) {
                const Vec2 back{unit.pos.x, std::max(120.f, unit.pos.y - kRaidBackMeters)};
                record(battle, recorded, order(Command::Type::Move, sceneOf(battle, unit.id), back, std::nullopt),
                       {unit.id}, kNoUnit);
            }
            continue;
        }
        if (unit.order.type == Order::Type::Attack || !unit.contacts.empty() || unit.stamina < kRaidFreshStamina) {
            continue;
        }
        const Unit *best = nullptr;
        float bestGap = 0.f;
        for (const Unit &other : battle.units()) {
            if (other.side != Side::Jp || !fighting(other)) {
                continue;
            }
            const Vec2 delta = other.pos - unit.pos;
            float gap = std::sqrt(dot(delta, delta));
            if (battle.typeOf(other).pike) {
                gap *= 3.f;
            }
            if (other.state == UnitState::Wavering) {
                gap *= 0.6f;
            }
            if (best == nullptr || gap < bestGap) {
                best = &other;
                bestGap = gap;
            }
        }
        if (best != nullptr) {
            record(battle, recorded,
                   order(Command::Type::Attack, sceneOf(battle, unit.id), std::nullopt, sceneOf(battle, best->id)),
                   {unit.id}, best->id);
        }
    }
}

constexpr std::uint32_t kSkirmishEveryTicks = 3;
constexpr std::uint32_t kSkirmishLeaveTicks = 700;
constexpr float kSkirmishBackMeters = 260.f;
constexpr float kSkirmishFreshMorale = 51.f;
constexpr float kSkirmishFreshMen = 241.f;
constexpr float kSkirmishFreshStamina = 23.f;
constexpr float kSkirmishGeneralFlees = 190.f;
constexpr float kSkirmishGeneralSteps = 120.f;
constexpr Vec2 kSkirmishExit{440.f, 15.f};

float nearestJapanese(const Battle &battle, const Unit &unit) {
    float nearest = 1.0e6f;
    for (const Unit &other : battle.units()) {
        if (other.side == Side::Jp && fighting(other)) {
            nearest = std::min(nearest, distance(other.pos, unit.pos));
        }
    }
    return nearest;
}

// How much a company wants this target: near, alone, not a spear wall, shaken or empty-handed.
float skirmishScore(const Battle &battle, const Unit &unit, const Unit &target, bool taken) {
    const UnitType &type = battle.typeOf(target);
    float score = distance(target.pos, unit.pos) + 60.f;
    score *= type.pike ? 5.75f : 1.f;
    score *= target.state == UnitState::Wavering ? 0.86f : 1.f;
    score *= taken ? 2.2f : 1.f;
    int supports = 0;
    for (const Unit &other : battle.units()) {
        if (other.id != target.id && other.side == Side::Jp && fighting(other) &&
            distance(other.pos, target.pos) < 110.f) {
            supports += 1;
        }
    }
    score *= 1.f + 0.09f * static_cast<float>(supports);
    return target.recoverSec > 0.f || target.reloadSec > 20.f ? score * 0.73f : score;
}

// A careful player: charges in line at the weakest target, tired companies rest behind the line, everyone leaves soon
// after the way out opens, and the general goes last. Shows what the grades ask for.
void skirmish(Battle &battle, PolicyState &state, std::vector<ReplayCommand> &recorded) {
    if (battle.tick() == 0) {
        for (const Unit &unit : battle.units()) {
            if (unit.side == Side::Ming) {
                ReplayCommand command =
                    order(Command::Type::Tactic, sceneOf(battle, unit.id), std::nullopt, std::nullopt);
                command.tactic = Tactic::Line;
                record(battle, recorded, std::move(command), {unit.id}, kNoUnit);
            }
        }
    }
    if (battle.tick() % kSkirmishEveryTicks != 0) {
        return;
    }
    const bool leaving = state.phase2At > 0 && battle.tick() >= state.phase2At + kSkirmishLeaveTicks;
    std::vector<bool> taken(battle.units().size(), false);
    bool othersLeft = false;
    for (const Unit &unit : battle.units()) {
        if (unit.side != Side::Ming) {
            continue;
        }
        if (fighting(unit) && unit.order.type == Order::Type::Attack && unit.order.target < taken.size()) {
            taken[unit.order.target] = true;
        }
        othersLeft =
            othersLeft || (!battle.typeOf(unit).general && (fighting(unit) || unit.state == UnitState::Broken));
    }
    for (const Unit &unit : battle.units()) {
        if (unit.side != Side::Ming || !fighting(unit) || unit.breaking) {
            continue;
        }
        const auto move = [&](Vec2 point) {
            if (unit.order.type != Order::Type::Move || distance(unit.order.point, point) >= 30.f) {
                record(battle, recorded, order(Command::Type::Move, sceneOf(battle, unit.id), point, std::nullopt),
                       {unit.id}, kNoUnit);
            }
        };
        const float gap = nearestJapanese(battle, unit);
        if (battle.typeOf(unit).general) {
            if (leaving && (!othersLeft || gap < kSkirmishGeneralFlees)) {
                move(kSkirmishExit);
            } else if (battle.exitOpen()) {
                move({440.f, 75.f});
            } else {
                move({440.f, gap < kSkirmishGeneralSteps ? 90.f : 330.f});
            }
            continue;
        }
        if (leaving) {
            move(kSkirmishExit);
            continue;
        }
        const bool tired = unit.order.type != Order::Type::Attack && unit.stamina < kSkirmishFreshStamina;
        if (!readyToCharge(unit) || tired || unit.state == UnitState::Wavering || unit.morale < kSkirmishFreshMorale ||
            unit.men < kSkirmishFreshMen) {
            if (gap < kSkirmishBackMeters) {
                move({unit.pos.x * 0.8f + 88.f, std::max(110.f, unit.pos.y - kSkirmishBackMeters)});
            }
            continue;
        }
        if (unit.order.type == Order::Type::Attack || !unit.contacts.empty()) {
            continue;
        }
        const Unit *best = nullptr;
        float bestScore = 0.f;
        for (const Unit &other : battle.units()) {
            if (other.side != Side::Jp || !fighting(other)) {
                continue;
            }
            const float score = skirmishScore(battle, unit, other, taken[other.id]);
            if (best == nullptr || score < bestScore) {
                best = &other;
                bestScore = score;
            }
        }
        if (best != nullptr) {
            taken[best->id] = true;
            record(battle, recorded,
                   order(Command::Type::Attack, sceneOf(battle, unit.id), std::nullopt, sceneOf(battle, best->id)),
                   {unit.id}, best->id);
        }
    }
}

constexpr std::uint32_t kBreakoutEveryTicks = 6;
constexpr float kBreakoutStrike = 420.f;
constexpr float kBreakoutHold = 260.f;
constexpr float kBreakoutClear = 170.f;
constexpr float kBreakoutTired = 30.f;
constexpr float kBreakoutLead = 130.f;

// An ordinary player in the breakout battle, going only by what is in sight.
void breakout(Battle &battle, std::vector<ReplayCommand> &recorded, bool dash) {
    if (battle.tick() % kBreakoutEveryTicks != 0) {
        return;
    }
    const ScenarioDef &scenario = battle.scenario();
    const Aabb &basin = scenario.breakout.basin;
    const Aabb &exit = scenario.exit.rect;
    const Vec2 stand{basin.x + basin.w * 0.5f, basin.y + basin.h * 0.45f};
    const Vec2 out{exit.x + exit.w * 0.5f, exit.y + exit.h * 0.3f};
    const bool leaving = battle.phase() >= (dash ? 2 : 4);
    const bool holding = battle.phase() >= 2 && !leaving;
    std::vector<bool> taken(battle.units().size(), false);
    for (const Unit &unit : battle.units()) {
        if (unit.side == Side::Ming && fighting(unit) && unit.order.type == Order::Type::Attack) {
            taken[unit.order.target] = true;
        }
    }
    int index = 0;
    for (const Unit &unit : battle.units()) {
        if (unit.side != Side::Ming || !fighting(unit) || unit.breaking || unit.deploying) {
            continue;
        }
        index += 1;
        const auto move = [&](Vec2 point) {
            if (unit.order.type != Order::Type::Move || distance(unit.order.point, point) >= 40.f) {
                if (distance(unit.pos, point) > 40.f) {
                    record(battle, recorded, order(Command::Type::Move, sceneOf(battle, unit.id), point, std::nullopt),
                           {unit.id}, kNoUnit);
                }
            }
        };
        const float spread = static_cast<float>(index % 5 - 2) * 80.f;
        const bool general = battle.typeOf(unit).general;
        const bool relief = sceneOf(battle, unit.id).starts_with("yang") && battle.commander() != nullptr &&
                            alive(*battle.commander()) && battle.commander()->pos.y > unit.pos.y - 150.f;
        const Unit *best = nullptr;
        float bestScore = 0.f;
        const float reach = relief    ? kBreakoutStrike
                            : leaving ? kBreakoutClear
                            : holding ? kBreakoutHold
                                      : kBreakoutStrike;
        for (const Unit &other : battle.units()) {
            if (other.side != Side::Jp || !fighting(other) || !other.seen || distance(other.pos, unit.pos) > reach) {
                continue;
            }
            // On the way out only what stands in the way is worth a charge.
            if (leaving && !relief && other.pos.y > unit.pos.y) {
                continue;
            }
            // A steady spear wall is left alone unless somebody else holds its front.
            if (battle.phase() >= 2 && battle.typeOf(other).pike && other.state == UnitState::Steady &&
                other.contacts.empty()) {
                continue;
            }
            const float score = skirmishScore(battle, unit, other, taken[other.id]);
            if (best == nullptr || score < bestScore) {
                best = &other;
                bestScore = score;
            }
        }
        const bool fresh = readyToCharge(unit) && unit.morale > kSkirmishFreshMorale && unit.men > unit.maxMen * 0.4f &&
                           unit.stamina > kBreakoutTired && !general;
        if (unit.order.type == Order::Type::Attack && !leaving) {
            continue;
        }
        if (best != nullptr && fresh && unit.contacts.empty()) {
            taken[best->id] = true;
            record(battle, recorded,
                   order(Command::Type::Attack, sceneOf(battle, unit.id), std::nullopt, sceneOf(battle, best->id)),
                   {unit.id}, best->id);
            continue;
        }
        if (general && !leaving) {
            const Unit *close = nullptr;
            for (const Unit &other : battle.units()) {
                if (other.side == Side::Jp && fighting(other) && other.seen &&
                    distance(other.pos, unit.pos) < kSkirmishGeneralFlees &&
                    (close == nullptr || distance(other.pos, unit.pos) < distance(close->pos, unit.pos))) {
                    close = &other;
                }
            }
            if (close != nullptr) {
                const Vec2 away = (unit.pos - close->pos) * (1.f / std::max(distance(unit.pos, close->pos), 1.f));
                const Vec2 inward = (stand - unit.pos) * (1.f / std::max(distance(stand, unit.pos), 1.f));
                move(unit.pos + (away + inward * 0.5f) * 90.f);
                continue;
            }
        }
        // The relief holds the pass open until the general is through.
        if (relief) {
            move({scenario.map.width * 0.5f + spread * 0.5f, basin.y - 560.f});
            continue;
        }
        if (leaving) {
            move({out.x + spread * 0.7f, out.y});
        } else if (!unit.contacts.empty() && !general) {
            continue;
        } else if (holding) {
            move({stand.x + spread, stand.y + (general ? 0.f : static_cast<float>(index % 2) * 120.f - 60.f)});
        } else if (general) {
            // Behind the foremost company, on the road.
            float front = 0.f;
            for (const Unit &other : battle.units()) {
                front = other.side == Side::Ming && fighting(other) ? std::max(front, other.pos.y) : front;
            }
            move({stand.x, std::min(stand.y, front - kBreakoutLead)});
        } else if (best == nullptr || unit.stamina < kBreakoutTired) {
            const bool rest = unit.stamina < kBreakoutTired;
            move({stand.x + spread, rest ? unit.pos.y : std::min(stand.y + 60.f, unit.pos.y + 220.f)});
        }
    }
}

} // namespace

const char *policyName(PolicyKind policy) {
    switch (policy) {
    case PolicyKind::Passive:
        return "passive";
    case PolicyKind::Scripted:
        return "scripted";
    case PolicyKind::Raid:
        return "raid";
    case PolicyKind::Wait:
        return "wait";
    case PolicyKind::Skirmish:
        return "skirmish";
    case PolicyKind::Breakout:
        return "breakout";
    case PolicyKind::Dash:
        return "dash";
    }
    return "passive";
}

void applyPolicy(Battle &battle, PolicyKind policy, PolicyState &state, std::vector<ReplayCommand> &recorded) {
    if (policy == PolicyKind::Skirmish) {
        skirmish(battle, state, recorded);
        return;
    }
    if (policy == PolicyKind::Breakout || policy == PolicyKind::Dash) {
        breakout(battle, recorded, policy == PolicyKind::Dash);
        return;
    }
    if (policy == PolicyKind::Raid || policy == PolicyKind::Wait) {
        if (state.phase2At > 0 && battle.tick() >= state.phase2At + 10) {
            withdrawAll(battle, state, recorded);
        } else if (policy == PolicyKind::Raid && battle.tick() % kRaidEveryTicks == 0) {
            raid(battle, recorded);
        }
        return;
    }
    if (policy != PolicyKind::Scripted) {
        return;
    }
    const std::uint32_t tick = battle.tick();
    if (tick == 0) {
        record(battle, recorded, order(Command::Type::Attack, "liaodong_right", std::nullopt, "van_teppo_right"),
               resolve(battle, {"liaodong_right"}), battle.sceneUnit("van_teppo_right").value_or(kNoUnit));
        record(battle, recorded, order(Command::Type::Attack, "jiading_left", std::nullopt, "van_teppo_left"),
               resolve(battle, {"jiading_left"}), battle.sceneUnit("van_teppo_left").value_or(kNoUnit));
    }
    if (!state.samuraiOrdered && tick >= 300) {
        const std::optional<UnitId> riders = battle.sceneUnit("jiading_right");
        const std::optional<UnitId> samurai = battle.sceneUnit("van_samurai");
        if (riders && samurai && alive(battle.unit(*samurai)) && fighting(battle.unit(*riders))) {
            record(battle, recorded, order(Command::Type::Attack, "jiading_right", std::nullopt, "van_samurai"),
                   {*riders}, *samurai);
            state.samuraiOrdered = true;
        }
    }
    if (state.phase3At > 0 && !state.withdrew && tick + 1 >= state.phase3At + 300) {
        withdrawAll(battle, state, recorded);
    }
}

} // namespace tq
