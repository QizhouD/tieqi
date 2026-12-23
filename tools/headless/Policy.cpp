#include "Policy.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace tq {
namespace {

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

// Every fit horse company goes for the nearest arquebusiers or shaken unit; a blown one rides back north.
void raid(Battle &battle, std::vector<ReplayCommand> &recorded) {
    for (const Unit &unit : battle.units()) {
        if (unit.side != Side::Ming || !fighting(unit) || battle.typeOf(unit).general || unit.breaking) {
            continue;
        }
        if (unit.recoverSec > 0.f || unit.state == UnitState::Wavering) {
            if (unit.order.type != Order::Type::Move) {
                const Vec2 back{unit.pos.x, std::max(120.f, unit.pos.y - kRaidBackMeters)};
                record(battle, recorded, order(Command::Type::Move, sceneOf(battle, unit.id), back, std::nullopt),
                       {unit.id}, kNoUnit);
            }
            continue;
        }
        if (unit.order.type == Order::Type::Attack || !unit.contacts.empty()) {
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
    }
    return "passive";
}

void applyPolicy(Battle &battle, PolicyKind policy, PolicyState &state, std::vector<ReplayCommand> &recorded) {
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
