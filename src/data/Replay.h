#pragma once

#include "core/defs/Difficulty.h"
#include "core/defs/UnitType.h"
#include "core/sim/Battle.h"
#include "core/sim/Command.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace tq {

struct ReplayCommand {
    std::uint32_t tick = 0;
    Command::Type type = Command::Type::Move;
    std::vector<std::string> units;
    std::optional<Vec2> point;
    std::optional<std::string> target;
    // Spawn only: the unit type id and the facing in radians.
    std::optional<std::string> unitType;
    std::optional<float> facing;
    // Tactic only.
    std::optional<Tactic> tactic;
};

// The game version from the top-level project(), for example "0.1.0".
std::string gameVersion();

struct Replay {
    int schema = 1;
    // Replays written before R1 have no version; they load with an empty one.
    std::string version = gameVersion();
    std::string build;
    std::string scenario;
    std::uint64_t seed = 1;
    bool ai = true;
    // Replays written before G3 have no difficulty; they were all fought on normal.
    std::string difficulty = std::string(kNormalDifficulty);
    std::vector<ReplayCommand> commands;
};

std::string buildId();
void saveReplay(const std::filesystem::path &path, const Replay &replay);
Replay loadReplay(const std::filesystem::path &path);

// Units are named by scene id, or "#" plus UnitId when they have none. Returns nothing when the command has no unit
// left to order (spawn needs a known unit type instead).
std::optional<Command> resolveCommand(const Battle &battle, const GameDefs &defs, const ReplayCommand &command);
// The inverse of resolveCommand for a command just submitted. The tick is left at 0.
ReplayCommand recordCommand(const Battle &battle, const GameDefs &defs, const Command &command);

} // namespace tq
