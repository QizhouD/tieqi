#pragma once

#include "core/sim/Types.h"

#include <optional>
#include <string>
#include <vector>

namespace tq {

// What the terrain doctrine has a unit doing. None under the pursue doctrine and for the Ming.
enum class AiStance : std::uint8_t { None, Hold, Brace, Counter, Bound, FallBack, Assault, Ring };

struct Unit {
    UnitId id = kNoUnit;
    std::uint16_t type = 0;
    Side side = Side::Ming;
    std::string labelKey;
    std::uint16_t fragNo = 0;
    Vec2 pos{};
    Vec2 prevPos{};
    float facing = 0.f;
    float prevFacing = 0.f;
    float frontage = 0.f;
    float depth = 0.f;
    float men = 0.f;
    float maxMen = 0.f;
    float morale = 0.f;
    UnitState state = UnitState::Steady;
    GoneReason gone = GoneReason::None;
    Order order;
    std::vector<UnitId> contacts;
    float engagedSec = 0.f;
    float recoverSec = 0.f;
    float reloadSec = 0.f;
    float stillSec = kInitialStillSec;
    float speed = 0.f;
    float runDist = 0.f;
    // Volleys left for the three-eyed guns.
    int ammo = 0;
    // Horse only; foot stays at full. blown is set when it runs out and cleared once the horses have their wind back.
    float stamina = kStaminaMax;
    bool blown = false;
    bool charging = false;
    bool breaking = false;
    int momentum = 0;
    float momentumSec = 0.f;
    float brokenSec = 0.f;
    float routSec = 0.f;
    Vec2 knock{};
    std::optional<float> scatterAngle;
    bool everBroken = false;
    bool isFragment = false;
    bool rejoin = false;
    bool vanguard = false;
    bool deploying = false;
    UnitId origin = kNoUnit;
    // Corners still to turn on the way round the steep heights, and the goal they lead to. Empty when the way is clear.
    std::vector<Vec2> route;
    Vec2 routeGoal{};
    // The ground this unit defends, chosen by the terrain doctrine.
    std::optional<Vec2> post;
    AiStance stance = AiStance::None;
    AiDuty duty = AiDuty::None;
    // Above zero while it is this company's turn to attack the ring; below zero while it rests from its last turn.
    float turnSec = 0.f;
    // What the Ming know of a Japanese company under fog (B3): whether they see it now, how much longer it stays in
    // view, and where it was last seen. Always seen without fog.
    bool seen = true;
    float seenSec = 0.f;
    Vec2 lastSeen{};
    // The player's standing choice for this company's attacks.
    Tactic tactic = Tactic::Auto;
    Formation formation = Formation::Line;
    // Seconds until the formation is complete. Until then it gives no advantage.
    float formSec = 0.f;
    RiderAct act = RiderAct::None;
    // Riding round a target: which way (1 is clockwise on the map), and how far so far in radians.
    float turnWay = 1.f;
    float lap = 0.f;
};

inline Wind windOf(const Unit &unit) {
    if (unit.blown || unit.stamina < kStaminaExhausted) {
        return Wind::Exhausted;
    }
    if (unit.stamina < kStaminaTired) {
        return Wind::Tired;
    }
    return unit.stamina < kStaminaWinded ? Wind::Winded : Wind::Fresh;
}

enum class NameSuffix : std::uint8_t { None, Remnant, Detachment, Combined };

struct NameParts {
    NameSuffix suffix = NameSuffix::None;
    int numeral = 0;
};

inline NameParts displayName(const Unit &unit) {
    NameParts parts;
    if (unit.fragNo > 0) {
        parts.suffix = unit.isFragment ? NameSuffix::Remnant : NameSuffix::Detachment;
        parts.numeral = static_cast<int>((unit.fragNo - 1) % 10) + 1;
        return parts;
    }
    if (unit.isFragment || unit.rejoin) {
        parts.suffix = NameSuffix::Combined;
    }
    return parts;
}

} // namespace tq
