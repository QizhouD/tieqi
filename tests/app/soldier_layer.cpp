#include "app/SoldierLayer.h"
#include "core/rules/Constants.h"
#include "core/sim/Battle.h"
#include "data/Load.h"
#include "data/Replay.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

using namespace tq;

namespace {

GameData loadByeok() { return loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", "byeokjegwan.json"); }

// The scripted opening: both cavalry wings charge the vanguard arquebusiers, then the right retainers attack the
// samurai, which gives charges, impacts, melee, breaks, shattering, and routs within a few hundred ticks.
Battle scriptedBattle(const GameData &data) {
    BattleOptions options;
    options.aiEnabled = true;
    return Battle(data.defs, data.scenario, 1, options);
}

void order(Battle &battle, const char *unit, const char *target) {
    Command command;
    command.type = Command::Type::Attack;
    command.units = {*battle.sceneUnit(unit)};
    command.target = *battle.sceneUnit(target);
    battle.submit(command);
}

void script(Battle &battle) {
    if (battle.tick() == 0) {
        order(battle, "liaodong_right", "van_teppo_right");
        order(battle, "jiading_left", "van_teppo_left");
    }
    if (battle.tick() == 300) {
        order(battle, "jiading_right", "van_samurai");
    }
}

std::vector<SoldierPose> drawn(const SoldierLayer &layer, const Battle &battle, float alpha) {
    std::vector<SoldierPose> soldiers;
    layer.layout(battle, alpha, soldiers);
    return soldiers;
}

} // namespace

TEST_CASE("the soldier layer leaves the battle unchanged") {
    const GameData data = loadByeok();
    Battle plain = scriptedBattle(data);
    Battle watched = scriptedBattle(data);
    SoldierLayer layer;
    for (int tick = 0; tick < 400; ++tick) {
        script(plain);
        script(watched);
        plain.step();
        watched.step();
        const std::vector<Event> events = watched.drainEvents();
        layer.tick(watched, events);
        drawn(layer, watched, 0.5f);
        REQUIRE(plain.stateHash() == watched.stateHash());
    }
    CHECK(layer.livingSoldiers() > 0);
}

TEST_CASE("soldiers reach the same state at the same tick whatever the frame pacing") {
    const GameData data = loadByeok();
    // Frames per tick: a slow machine runs several ticks per frame, a fast one draws several frames per tick, and a
    // paused game draws without ticking. Only ticks advance the soldiers.
    const auto run = [&](int pattern) {
        Battle battle = scriptedBattle(data);
        SoldierLayer layer;
        int frame = 0;
        while (battle.tick() < 360) {
            const int ticks = pattern == 0 ? 1 : pattern == 1 ? (frame % 3 == 0 ? 0 : 1) : 1 + frame % 8;
            for (int n = 0; n < ticks && battle.tick() < 360; ++n) {
                script(battle);
                battle.step();
                const std::vector<Event> events = battle.drainEvents();
                layer.tick(battle, events);
            }
            for (int draw = 0; draw < (pattern == 1 ? 3 : 1); ++draw) {
                drawn(layer, battle, static_cast<float>(draw) * 0.3f);
            }
            frame += 1;
        }
        return layer.hash();
    };
    const std::uint64_t steady = run(0);
    CHECK(run(1) == steady);
    CHECK(run(2) == steady);
}

TEST_CASE("soldiers move continuously, fall where the fighting is, and stay near the rules box") {
    const GameData data = loadByeok();
    Battle battle = scriptedBattle(data);
    SoldierLayer layer;
    const float margin = layer.tuning().clampOutside;
    float biggestJump = 0.f;
    std::uint32_t jumpTick = 0;
    UnitId jumpUnit = kNoUnit;
    for (int tick = 0; tick < 700; ++tick) {
        script(battle);
        battle.step();
        const std::vector<Event> events = battle.drainEvents();
        layer.tick(battle, events);
        const std::vector<SoldierPose> before = drawn(layer, battle, 0.f);
        const std::vector<SoldierPose> after = drawn(layer, battle, 1.f);
        REQUIRE(before.size() == after.size());
        for (std::size_t i = 0; i < after.size(); ++i) {
            const Vec2 step = after[i].pos - before[i].pos;
            if (std::hypot(step.x, step.y) > biggestJump) {
                biggestJump = std::hypot(step.x, step.y);
                jumpTick = battle.tick();
                jumpUnit = after[i].unit;
            }
            if (after[i].unit == kNoUnit) {
                continue; // a bolting horse or a man whose unit is no more
            }
            const Unit &unit = battle.unit(after[i].unit);
            if (!unit.contacts.empty() || unit.state != UnitState::Steady || !layer.settled(unit.id)) {
                continue;
            }
            const Vec2 d = after[i].pos - unit.pos;
            const float along = d.x * std::cos(unit.facing) + d.y * std::sin(unit.facing);
            const float across = -d.x * std::sin(unit.facing) + d.y * std::cos(unit.facing);
            CHECK(std::abs(along) <= unit.depth * (0.5f + margin) + 0.01f);
            CHECK(std::abs(across) <= unit.frontage * 0.5f + unit.depth * margin + 0.01f);
        }
    }
    // Nobody teleports, not even when a unit shatters and its men are dealt to the remnants: no soldier moves
    // faster than a running horse, plus a little room for the spacing pushes.
    INFO("tick " << jumpTick << " unit " << jumpUnit);
    CHECK(biggestJump < layer.tuning().maxSpeedCavalry * kTickSeconds * 1.6f);
    CHECK_FALSE(layer.bodies().empty());
    // Bodies fade to half transparency and stay.
    const FallenSoldier &oldest = layer.bodies().front();
    CHECK(oldest.age > layer.tuning().bodyFadeSec);
    CHECK(layer.bodyAlpha(oldest) == doctest::Approx(layer.tuning().bodyMinAlpha));
}

TEST_CASE("clicking a soldier picks its unit") {
    const GameData data = loadByeok();
    Battle battle = scriptedBattle(data);
    SoldierLayer layer;
    for (int tick = 0; tick < 20; ++tick) {
        script(battle);
        battle.step();
        const std::vector<Event> events = battle.drainEvents();
        layer.tick(battle, events);
    }
    const std::vector<SoldierPose> soldiers = drawn(layer, battle, 1.f);
    REQUIRE_FALSE(soldiers.empty());
    for (std::size_t i = 0; i < soldiers.size(); i += 7) {
        CHECK(layer.pick(battle, soldiers[i].pos, 0.5f, 1.f) == soldiers[i].unit);
    }
    CHECK(layer.pick(battle, {-500.f, -500.f}, 2.5f, 1.f) == kNoUnit);
}

TEST_CASE("looseness rises with disorder") {
    const GameData data = loadByeok();
    const Battle battle = scriptedBattle(data);
    const SoldierTuning tuning;
    Unit unit = battle.unit(*battle.sceneUnit("liaodong_center"));
    const float steady = unitLooseness(battle, unit, tuning);
    unit.state = UnitState::Wavering;
    const float wavering = unitLooseness(battle, unit, tuning);
    unit.state = UnitState::Routing;
    CHECK(steady < wavering);
    CHECK(unitLooseness(battle, unit, tuning) == doctest::Approx(1.f));
}

TEST_CASE("soldiers pick their own opponents, and few crowd on one enemy") {
    const GameData data = loadByeok();
    Battle battle = scriptedBattle(data);
    // In line, so that one charge meets a company that stands and gets run over.
    Command line;
    line.type = Command::Type::Tactic;
    line.tactic = Tactic::Line;
    for (const char *name : {"liaodong_right", "jiading_left", "jiading_right"}) {
        line.units.push_back(*battle.sceneUnit(name));
    }
    battle.submit(line);
    SoldierLayer layer;
    std::size_t most = 0;
    int cues[8] = {};
    for (int tick = 0; tick < 700; ++tick) {
        script(battle);
        battle.step();
        layer.tick(battle, battle.drainEvents());
        most = std::max(most, layer.duelling());
        for (const SoldierCue &cue : layer.cues()) {
            cues[static_cast<int>(cue.type)] += 1;
        }
    }
    CHECK(most > 30);
    // Guns go off one by one, blades are parried, blows land, men fall, horses run people over and shy.
    CHECK(cues[static_cast<int>(SoldierCue::Type::Shot)] > 60);
    CHECK(cues[static_cast<int>(SoldierCue::Type::Clash)] > 40);
    CHECK(cues[static_cast<int>(SoldierCue::Type::Wound)] > 40);
    CHECK(cues[static_cast<int>(SoldierCue::Type::Trample)] > 5);
    CHECK(cues[static_cast<int>(SoldierCue::Type::Death)] == static_cast<int>(layer.bodies().size()));
}

TEST_CASE("the rules decide how many fall; the soldiers only decide who") {
    const GameData data = loadByeok();
    Battle battle = scriptedBattle(data);
    SoldierLayer layer;
    int late = 0;
    for (int tick = 0; tick < 900; ++tick) {
        script(battle);
        battle.step();
        layer.tick(battle, battle.drainEvents());
        for (const Unit &unit : battle.units()) {
            const auto shown = static_cast<int>(layer.soldiersOf(unit.id));
            if (unit.state == UnitState::Gone) {
                CHECK(shown == 0);
                continue;
            }
            const int due = soldierCount(battle.typeOf(unit), unit.men);
            // Never fewer than the rules allow, and only briefly more, until a blow or ball claims them.
            CHECK(shown >= due);
            late = std::max(late, shown - due);
        }
    }
    CHECK(late <= 20);
}

TEST_CASE("a volley is fired man by man, not all at once") {
    const GameData data = loadByeok();
    Battle battle = scriptedBattle(data);
    SoldierLayer layer;
    std::vector<int> shotsPerTick;
    int since = -1;
    for (int tick = 0; tick < 400 && since < 12; ++tick) {
        script(battle);
        battle.step();
        const std::vector<Event> events = battle.drainEvents();
        layer.tick(battle, events);
        for (const Event &event : events) {
            if (event.type == Event::Type::TeppoVolley && since < 0) {
                since = 0;
            }
        }
        if (since >= 0) {
            since += 1;
            int shots = 0;
            for (const SoldierCue &cue : layer.cues()) {
                shots += cue.type == SoldierCue::Type::Shot && cue.side == Side::Jp ? 1 : 0;
            }
            shotsPerTick.push_back(shots);
        }
    }
    REQUIRE(since > 0);
    CHECK(std::count_if(shotsPerTick.begin(), shotsPerTick.end(), [](int n) { return n > 0; }) >= 4);
}
