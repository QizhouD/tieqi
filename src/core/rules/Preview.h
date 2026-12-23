#pragma once

#include "core/sim/Battle.h"

#include <cstdint>
#include <vector>

namespace tq {

enum class ModKind : std::uint8_t {
    Impact,
    Melee,
    Defense,
    Speed,
    Flank,
    Rear,
    Wavering,
    Routing,
    Reloading,
    Unformed,
    Paddy,
    Uphill,
    Downhill,
    HighGround,
    Wind,
    Pike,
    PikeWall,
    Wedge,
    Momentum,
    OwnWavering,
    Strength,
    CavalryGrind,
    Pursuit
};

enum class NoteKind : std::uint8_t {
    Recovering,
    TooClose,
    VolleyThreat,
    OwnWavering,
    Wedge,
    Circle,
    Blown,
    TooSlow,
    NoShot
};

enum class Verdict : std::uint8_t { Breaks, Favored, Even, Unfavored, PikeWall, Pursuit, Circle };

struct Modifier {
    ModKind kind = ModKind::Impact;
    float value = 0.f;
};

struct Preview {
    enum class Kind : std::uint8_t { Charge, Melee } kind = Kind::Melee;
    float ratio = 0.f;
    ContactSide side = ContactSide::Front;
    Verdict verdict = Verdict::Unfavored;
    std::vector<Modifier> mods;
    std::vector<NoteKind> notes;
};

// The company as it would be when it reaches the target by riding straight at it: place, facing, pace, and breath.
Unit arrivalOf(const Battle &battle, const Unit &attacker, const Unit &target);

Preview previewAttack(const Battle &battle, UnitId attacker, UnitId target);

} // namespace tq
