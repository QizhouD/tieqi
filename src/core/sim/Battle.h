#pragma once

#include "core/defs/ScenarioDef.h"
#include "core/defs/UnitType.h"
#include "core/rules/Route.h"
#include "core/rules/Terrain.h"
#include "core/sim/Command.h"
#include "core/sim/Event.h"
#include "core/sim/Rng.h"
#include "core/sim/Unit.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace tq {

namespace testing {
class BattleAccess;
}

struct BattleOptions {
    bool aiEnabled = true;
};

struct BattleStats {
    float lostMing = 0.f;
    float lostJp = 0.f;
    int brokenMing = 0;
    int brokenJp = 0;
    int impacts = 0;
    float bestImpact = 0.f;
    float exitedMen = 0.f;
    int exitedCompanies = 0;
    // Of exitedMen, those of the relief column.
    float exitedRelief = 0.f;
};

enum class BattleEnd : std::uint8_t { None, CommanderKilled, Withdrawn, CommanderFled, Routed, Swept };

enum class Grade : std::uint8_t { None, Decisive, Minor, Pyrrhic, Defeat };

struct BattleResult {
    bool over = false;
    BattleEnd end = BattleEnd::None;
    Grade grade = Grade::None;
    float saved = 0.f;
    float rate = 0.f;
};

// What leaving now would bring: everyone already out, the general, and the free companies near the exit.
struct Withdrawal {
    float saved = 0.f;
    float rate = 0.f;
    Grade grade = Grade::None;
    // Companies other than the general's that can still fight, and how many of them would follow.
    int following = 0;
    int companies = 0;
};

class Mind;

class Battle {
  public:
    Battle(const GameDefs &defs, const ScenarioDef &scenario, std::uint64_t seed, BattleOptions opts = {});

    void submit(Command cmd);
    void step();
    std::vector<Event> drainEvents();

    std::uint32_t tick() const { return tick_; }
    float battleSeconds() const { return static_cast<float>(tick_) * kTickSeconds; }
    std::span<const Unit> units() const { return units_; }
    const Unit &unit(UnitId id) const;
    std::optional<UnitId> sceneUnit(const std::string &id) const;
    std::optional<std::string> sceneName(UnitId id) const;
    const UnitType &typeOf(const Unit &unit) const;
    int phase() const { return phase_; }
    bool exitOpen() const { return exitOpen_; }
    // The breakout battle: whether the trap closed on an army that had ridden into it, and since when the act lasts.
    bool lured() const { return lured_; }
    float reliefMen() const { return reliefMen_; }
    float phaseSeconds() const { return static_cast<float>(tick_ - phaseAt_) * kTickSeconds; }
    // Whether the Ming can see a point, by the rules of fog. Always true without fog.
    bool inSight(Vec2 point) const;
    Terrain terrainAt(Vec2 point) const;
    // The ground under a company as it stands.
    Ground groundOf(const Unit &unit) const;
    const ScenarioDef &scenario() const { return scenario_; }
    bool isOver() const { return result_.over; }
    const BattleResult &result() const { return result_; }
    const BattleStats &stats() const { return stats_; }
    // Opening strength plus reinforcements created later. Fragments and split companies are not counted again.
    // Read-only.
    float enlisted(Side side) const;
    // The Ming general whose fate decides the battle; null once gone from the scenario.
    const Unit *commander() const;
    // Whether this company goes along when the general withdraws: fighting order, out of contact, near the exit.
    bool followsOut(const Unit &unit) const;
    // The result if the general rode off this moment. Read-only.
    Withdrawal withdrawalNow() const;
    // Whether the Japanese vanguard has been released. Read-only, for the dev tools.
    bool vanguardAggressive() const { return vanAggro_; }
    // How a company would attack a target from where it is, its standing order taken into account.
    Tactic planAttack(UnitId attacker, UnitId target) const;
    std::uint64_t stateHash() const;

  private:
    friend class testing::BattleAccess;
    friend class Mind;
    void apply(const Command &cmd);
    void devSpawn(const Command &cmd);
    void aiThink();
    void ridersThink();
    void riderThink(Unit &unit);
    void dressRanks(Unit &unit);
    void rideRound(Unit &unit, Unit &target);
    void holdLeader(Unit &unit, std::span<const UnitId> japanese);
    void holdPost(Unit &unit, std::span<const UnitId> ming, std::span<const UnitId> japanese);
    bool mayAdvance(const Unit &unit, float gap, std::span<const UnitId> japanese) const;
    std::optional<Vec2> choosePost(const Unit &unit, Vec2 anchor, float radius, float standoff, float reach,
                                   std::span<const UnitId> ming, std::span<const UnitId> japanese) const;
    bool pathClear(const Unit &unit, Vec2 point, std::span<const UnitId> japanese) const;
    float marchHeading(const Unit &unit, std::span<const UnitId> ming, std::span<const UnitId> japanese) const;
    bool outnumbers(const Unit &unit, const Unit &target, std::span<const UnitId> ming,
                    std::span<const UnitId> japanese) const;
    void advancePhase();
    void spawnGroup(const std::string &groupId);
    void checkVictory();
    void advanceBreakout();
    void springTrap(bool lured);
    void spawnAmbush(const AmbushDef &ambush);
    void refillRing();
    void callRelief();
    std::optional<Vec2> hiddenSpot(Vec2 near) const;
    bool hidden(Vec2 point) const;
    Vec2 mingCentre() const;
    void enterPhase(int phase);
    void breakoutVictory();
    void finish(BattleEnd end, float saved, float rate, Grade grade);
    // The share of the army that has left the field, the relief column not counted.
    float broughtOut() const;
    void fogStep();
    void takeTurns(std::span<const UnitId> ming, std::span<const UnitId> japanese);
    int vanguardBroken() const;
    bool anyAlive(Side side) const;
    void moveUnit(Unit &unit);
    void routMove(Unit &unit);
    // Where to head for now to reach the goal: the goal itself, or the next corner of the way round steep heights.
    Vec2 steer(Unit &unit, Vec2 goal);
    static void advance(Unit &unit);
    void slowDown(Unit &unit);
    void breathe(Unit &unit, const Ground &ground, float slope);
    void tire(Unit &unit, float amount);
    bool fireThreeEyed(Unit &unit, Unit &target);
    void clampPos(Unit &unit) const;
    Grade gradeOf(BattleEnd end, float rate) const;
    void contactsStep();
    void combatTick();
    void tryFire(Unit &shooter);
    const Unit *nearGeneral(const Unit &unit) const;
    void impact(Unit &attacker, Unit &target);
    void mingVolley(Unit &attacker, Unit &target);
    void breakUnit(Unit &unit, UnitId from = kNoUnit);
    void shatter(UnitId id, int parts, UnitId from);
    void mergeStep(UnitId limit);
    void splitUnit(UnitId id);
    Unit makeUnit(std::uint16_t typeIndex, Vec2 pos, float facing, bool countTotal, bool rollReload);
    std::uint16_t nextFrag(UnitId origin);
    void kill(Unit &unit, float amount);
    void generalDown(Unit &unit);
    void disperse(Unit &unit);
    void fled(Unit &unit);
    void withdraw(Unit &unit);
    const Unit *nearestEnemy(const Unit &self, float limit) const;
    const Unit *primaryContact(const Unit &self) const;
    void emit(Event::Type type, UnitId a, Vec2 pos);

    GameDefs defs_;
    ScenarioDef scenario_;
    BattleOptions options_;
    RouteMap routes_;
    Rng rng_;
    std::vector<Unit> units_;
    std::vector<Command> commands_;
    std::vector<Event> events_;
    BattleStats stats_;
    BattleResult result_;
    std::uint32_t tick_ = 0;
    int phase_ = 0;
    bool exitOpen_ = false;
    float totalMing_ = 0.f;
    float totalJp_ = 0.f;
    std::vector<std::uint16_t> fragCount_;
    std::map<std::string, UnitId> sceneIds_;
    std::vector<UnitId> vanguardIds_;
    bool vanAggro_ = false;
    bool warned_ = false;
    bool grandAssault_ = false;
    std::uint32_t mainAt_ = 0;
    std::uint32_t phase2At_ = 0;
    std::uint32_t phase3At_ = 0;
    std::vector<bool> reinforcementArrived_;
    // The breakout battle.
    std::uint32_t phaseAt_ = 0;
    std::uint32_t baitedTicks_ = 0;
    std::uint32_t warnedAt_ = 0;
    std::uint32_t trapAt_ = 0;
    std::uint32_t refillAt_ = 0;
    int refills_ = 0;
    bool lured_ = false;
    bool flipped_ = false;
    std::vector<bool> ambushOut_;
    std::vector<UnitId> reliefIds_;
    float reliefMen_ = 0.f;
    std::uint32_t reliefAt_ = 0;
};

bool canSplit(const Battle &battle, UnitId id);
std::vector<std::vector<UnitId>> joinGroups(const Battle &battle, std::span<const UnitId> selection);

} // namespace tq
