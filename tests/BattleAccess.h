#pragma once

#include "core/sim/Battle.h"

namespace tq::testing {

class BattleAccess {
  public:
    static Unit &unit(Battle &battle, UnitId id) { return battle.units_.at(id); }
    static void contacts(Battle &battle) { battle.contactsStep(); }
    static void combat(Battle &battle) { battle.combatTick(); }
    static void kill(Battle &battle, UnitId id, float amount) { battle.kill(battle.units_.at(id), amount); }
    static void setExitOpen(Battle &battle, bool open) { battle.exitOpen_ = open; }
    static BattleStats &stats(Battle &battle) { return battle.stats_; }
    static void setPhase(Battle &battle, int phase) { battle.phase_ = phase; }
    static void think(Battle &battle) { battle.aiThink(); }
    static void launchAssault(Battle &battle) { battle.grandAssault_ = true; }
    static void setTick(Battle &battle, std::uint32_t tick) { battle.tick_ = tick; }
    static void fog(Battle &battle) { battle.fogStep(); }
    static bool hidden(const Battle &battle, Vec2 point) { return battle.hidden(point); }
    static Grade grade(const Battle &battle, BattleEnd end, float rate) { return battle.gradeOf(end, rate); }
    static bool vanAggro(const Battle &battle) { return battle.vanAggro_; }
};

} // namespace tq::testing
