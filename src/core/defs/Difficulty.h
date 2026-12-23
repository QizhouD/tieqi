#pragma once

#include "core/defs/ScenarioDef.h"
#include "core/defs/UnitType.h"

#include <algorithm>
#include <string_view>

namespace tq {

inline constexpr std::string_view kNormalDifficulty = "normal";

inline const DifficultyDef *findDifficulty(const ScenarioDef &scenario, std::string_view id) {
    for (const DifficultyDef &difficulty : scenario.difficulties) {
        if (difficulty.id == id) {
            return &difficulty;
        }
    }
    return nullptr;
}

// Difficulty changes the definitions a Battle is built from and nothing else: the rules, the dice, and the grade
// thresholds are the same on every level. Apply it to a fresh copy, never twice to the same one.
inline void applyDifficulty(GameDefs &defs, ScenarioDef &scenario, const DifficultyDef &difficulty) {
    for (UnitType &type : defs.types) {
        if (type.side == Side::Jp) {
            type.morale = std::clamp(type.morale + difficulty.enemyMorale, 1.f, 100.f);
        }
    }
    scenario.ai.vanguardHoldSec = std::max(0.f, scenario.ai.vanguardHoldSec + difficulty.vanguardDelaySec);
}

} // namespace tq
