#pragma once

#include "core/defs/MapDef.h"
#include "core/sim/Types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace tq {

struct Placement {
    std::string id;
    std::string labelKey;
    std::uint16_t type = 0;
    Vec2 pos{};
    float facing = 0.f;
    Vec2 rally{};
    float rallyFacing = 0.f;
    bool vanguard = false;
};

struct SpawnGroup {
    std::string id;
    std::vector<Placement> units;
};

struct ExitDef {
    Aabb rect;
    float followRadius = 0.f;
    float retreatYOpen = 0.f;
    float retreatYClosed = 0.f;
};

struct ScoutWarningDef {
    float atSec = 0.f;
    float earlyAtSec = 0.f;
    int earlyVanguardBroken = 0;
    float leadSec = 0.f;
};

struct Phase2Def {
    std::string spawnGroup;
    bool openExit = false;
};

struct GrandAssaultDef {
    std::string general;
    float moraleAdd = 0.f;
    float capOverType = 0.f;
};

struct Phase3Def {
    float afterPhase2Sec = 0.f;
    std::string spawnGroup;
    GrandAssaultDef grandAssault;
};

struct DangerDef {
    float afterPhase2Sec = 0.f;
    float enemyWithin = 0.f;
    float menBelow = 0.f;
};

struct ReinforcementDef {
    std::string id;
    std::string spawnGroup;
    float afterPhase3Sec = 0.f;
    DangerDef danger;
};

// enabled false means the scenario omitted flow. C6 keeps that as phase 1 with the exit closed.
struct FlowDef {
    bool enabled = false;
    ScoutWarningDef scoutWarning;
    Phase2Def phase2;
    Phase3Def phase3;
    std::vector<ReinforcementDef> reinforcements;
};

// A group that comes out of hiding when the trap springs, or after a delay. With mirror the battle's own dice decide
// whether it comes from its written side or the opposite one.
struct AmbushDef {
    std::string spawnGroup;
    AiDuty duty = AiDuty::Press;
    float afterSec = 0.f;
    bool mirror = false;
};

// Fresh companies that keep the ring full, for as long as the battle lasts.
struct RefillDef {
    float everySec = 0.f;
    // Later waves come faster, down to this.
    float leastSec = 0.f;
    int cap = 0;
    std::vector<std::uint16_t> types;
    std::vector<Vec2> spots;
    std::string labelKey;
};

struct ReliefDef {
    std::string spawnGroup;
    // After the trap springs: at the latest, and at the earliest when the army is in danger.
    float atSec = 0.f;
    float earliestSec = 0.f;
    float commanderMenBelow = 0.f;
    float armyMenBelow = 0.f;
    // The share of the relief that has to get out again for the best grade.
    float keep = 0.f;
};

// The battle in four acts (B4): press south, be surrounded, hold, break out. Replaces flow; a scenario has one or the
// other.
struct BreakoutDef {
    bool enabled = false;
    // The trap springs when the general and this share of the army have been in the basin for a while, or, without
    // them, at the latest time.
    Aabb basin{};
    float share = 0.f;
    float lingerSec = 0.f;
    float latestSec = 0.f;
    // Where the bait falls back to, nearest the enemy first.
    std::vector<Vec2> baitLine;
    std::vector<AmbushDef> ambush;
    // The surrounded army is told to hold this long after the trap springs.
    float holdAfterSec = 0.f;
    // How many companies of the ring attack at once.
    int attackers = 0;
    RefillDef refill;
    ReliefDef relief;
};

// Pursue is the prototype's AI: once released, every unit goes for the best target. Terrain holds ground first.
enum class AiDoctrine : std::uint8_t { Pursue, Terrain };

struct AiDef {
    AiDoctrine doctrine = AiDoctrine::Pursue;
    float vanguardHoldSec = 0.f;
    float vanguardTriggerDist = 0.f;
};

// How far companies see (B3). Zero means the whole field is always in view.
struct FogDef {
    float sight = 0.f;
};

struct ResultDef {
    float decisiveRate = 0.f;
    int decisiveEnemyBroken = 0;
    float minorRate = 0.f;
};

// One level of difficulty: what it changes from the scenario as written. "normal" changes nothing.
struct DifficultyDef {
    std::string id;
    std::string nameKey;
    float enemyMorale = 0.f;
    float vanguardDelaySec = 0.f;
    // The breakout battle: more or fewer companies attacking at once, and the relief later or sooner.
    int attackers = 0;
    float reliefDelaySec = 0.f;
};

struct ScenarioDef {
    std::string id;
    std::string nameKey;
    std::string startClock;
    MapDef map;
    std::string commander;
    ExitDef exit;
    std::vector<Placement> deployment;
    std::vector<SpawnGroup> groups;
    FlowDef flow;
    BreakoutDef breakout;
    FogDef fog;
    AiDef ai;
    ResultDef result;
    std::vector<DifficultyDef> difficulties;
};

} // namespace tq
