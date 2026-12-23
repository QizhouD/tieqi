#pragma once

#include "core/sim/Battle.h"
#include "data/Replay.h"

#include <cstdint>

namespace tq {

// Raid charges the softest target, breaks away, re-forms, and charges again, then withdraws once the exit opens.
// Wait does nothing until the exit opens, then withdraws.
// Breakout plays the breakout battle as its orders say: goes deep, holds in the basin, and leaves with the relief. Dash
// leaves the moment the trap springs.
enum class PolicyKind { Passive, Scripted, Raid, Wait, Skirmish, Breakout, Dash };

const char *policyName(PolicyKind policy);

struct PolicyState {
    bool samuraiOrdered = false;
    bool withdrew = false;
    std::uint32_t phase2At = 0;
    std::uint32_t phase3At = 0;
};

void applyPolicy(Battle &battle, PolicyKind policy, PolicyState &state, std::vector<ReplayCommand> &recorded);

} // namespace tq
