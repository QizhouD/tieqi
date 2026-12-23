// B3 to B5: what the Ming can see, the four acts of the breakout, the ring that never runs dry, and the relief.
#include "../BattleAccess.h"
#include "core/defs/Difficulty.h"
#include "core/rules/Constants.h"
#include "data/Load.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

using namespace tq;
using testing::BattleAccess;

namespace {

GameData breakout() { return loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", "breakout.json"); }

// The field without the Japanese opening line, so that nothing interferes with the flow.
GameData quiet() {
    GameData data = breakout();
    std::erase_if(data.scenario.deployment, [](const Placement &unit) { return unit.vanguard; });
    return data;
}

Battle makeBattle(const GameData &data, bool ai = false) {
    BattleOptions options;
    options.aiEnabled = ai;
    return Battle(data.defs, data.scenario, 7, options);
}

UnitId named(const Battle &battle, const char *id) {
    const std::optional<UnitId> found = battle.sceneUnit(id);
    REQUIRE(found.has_value());
    return *found;
}

void place(Battle &battle, UnitId id, Vec2 pos) {
    Unit &unit = BattleAccess::unit(battle, id);
    unit.pos = pos;
    unit.prevPos = pos;
    unit.order = {};
}

// Puts the whole Ming army into the basin, in two rows.
void enterBasin(Battle &battle) {
    int column = 0;
    for (const Unit &unit : battle.units()) {
        if (unit.side == Side::Ming) {
            place(battle, unit.id, {1000.f + 100.f * static_cast<float>(column % 4), column < 4 ? 1950.f : 2050.f});
            column += 1;
        }
    }
}

int count(const std::vector<Event> &events, Event::Type type) {
    return static_cast<int>(
        std::count_if(events.begin(), events.end(), [&](const Event &event) { return event.type == type; }));
}

std::vector<Event> advance(Battle &battle, float seconds) {
    std::vector<Event> all;
    const int ticks = static_cast<int>(std::lround(seconds / kTickSeconds));
    for (int i = 0; i < ticks && !battle.isOver(); ++i) {
        battle.step();
        const std::vector<Event> events = battle.drainEvents();
        all.insert(all.end(), events.begin(), events.end());
    }
    return all;
}

float gap(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

// Leaves only this company of a side alive.
void leaveOnly(Battle &battle, UnitId keep) {
    for (const Unit &unit : battle.units()) {
        if (unit.side == Side::Ming && unit.id != keep) {
            Unit &gone = BattleAccess::unit(battle, unit.id);
            gone.state = UnitState::Gone;
            gone.gone = GoneReason::Withdrawn;
        }
    }
}

} // namespace

TEST_CASE("companies see so far, farther from a hill, and not through a ridge") {
    GameData data = quiet();
    data.scenario.map.ridges = {{50.f, {{1000.f, 1000.f}, {1400.f, 1000.f}}}};
    data.scenario.map.hills = {{1200.f, 2000.f, 150.f, 150.f}};
    data.scenario.map.paddies.clear();
    Battle battle = makeBattle(data);
    const UnitId only = named(battle, "li_rusong");
    leaveOnly(battle, only);
    const float sight = data.scenario.fog.sight;

    place(battle, only, {600.f, 2600.f});
    CHECK(battle.inSight({600.f + sight - 5.f, 2600.f}));
    CHECK_FALSE(battle.inSight({600.f + sight + 5.f, 2600.f}));

    place(battle, only, {1200.f, 2000.f});
    CHECK(battle.inSight({1200.f + sight + 20.f, 2000.f}));
    CHECK_FALSE(battle.inSight({1200.f + sight * (1.f + kSightHeight) + 5.f, 2000.f}));

    place(battle, only, {1200.f, 1150.f});
    CHECK_FALSE(battle.inSight({1200.f, 850.f}));
    CHECK(battle.inSight({1200.f, 1150.f - kSightNear + 5.f}));
    CHECK(battle.inSight({1200.f, 1400.f}));
}

TEST_CASE("without fog the whole field is in view") {
    GameData data = quiet();
    data.scenario.fog = {};
    const Battle battle = makeBattle(data);
    CHECK(battle.inSight({5.f, 3590.f}));
}

TEST_CASE("a company lost from view stays marked a while, and cannot be attacked after that") {
    const GameData data = breakout();
    Battle battle = makeBattle(data);
    const UnitId foe = named(battle, "van_samurai");
    const UnitId horse = named(battle, "liaodong_center");
    const Vec2 near{1200.f, 1900.f};
    place(battle, horse, {1200.f, 1700.f});
    place(battle, foe, near);
    BattleAccess::fog(battle);
    REQUIRE(battle.unit(foe).seen);

    place(battle, foe, {200.f, 3400.f});
    BattleAccess::fog(battle);
    CHECK(battle.unit(foe).seen);
    CHECK(battle.unit(foe).lastSeen.x == doctest::Approx(200.f));
    for (float t = 0.f; t < kSightLingerSec; t += kTickSeconds) {
        BattleAccess::fog(battle);
    }
    REQUIRE_FALSE(battle.unit(foe).seen);

    Command attack;
    attack.type = Command::Type::Attack;
    attack.units = {horse};
    attack.target = foe;
    battle.submit(attack);
    battle.step();
    CHECK(battle.unit(horse).order.type != Order::Type::Attack);
}

TEST_CASE("the general in the basin is warned, and the trap springs once the army has been there a while") {
    const GameData data = quiet();
    const BreakoutDef &acts = data.scenario.breakout;
    Battle battle = makeBattle(data);
    std::vector<Event> events = advance(battle, 100.f);
    CHECK(battle.phase() == 1);
    CHECK(count(events, Event::Type::ScoutWarning) == 0);
    CHECK_FALSE(battle.sceneUnit("hidekane_yari").has_value());

    enterBasin(battle);
    events = advance(battle, 2.f * kTickSeconds);
    CHECK(count(events, Event::Type::ScoutWarning) == 1);
    CHECK(battle.unit(named(battle, "hidekane_yari")).duty == AiDuty::Block);
    CHECK(battle.phase() == 1);

    advance(battle, acts.lingerSec);
    CHECK(battle.phase() == 2);
    CHECK(battle.lured());
    CHECK(battle.exitOpen());

    advance(battle, acts.holdAfterSec);
    CHECK(battle.phase() == 3);
    CHECK(battle.sceneUnit("kobayakawa").has_value());
    CHECK(battle.sceneUnit("awaya_yari").has_value());
    CHECK(battle.sceneUnit("inoue_yari").has_value());
}

TEST_CASE("the trap does not wait for ever for companies that stay behind") {
    const GameData data = quiet();
    Battle battle = makeBattle(data);
    advance(battle, 10.f);
    place(battle, named(battle, "li_rusong"), {1200.f, 1950.f});
    advance(battle, data.scenario.breakout.lingerSec * 2.f);
    CHECK(battle.phase() == 1);
    advance(battle, data.scenario.breakout.lingerSec * (kLingerLongest - 2.f) + 2.f);
    CHECK(battle.phase() == 2);
    CHECK(battle.lured());
}

TEST_CASE("an army that never goes deep is attacked at last, and can only win dearly") {
    GameData data = quiet();
    data.scenario.breakout.latestSec = 80.f;
    Battle battle = makeBattle(data);
    advance(battle, 90.f);
    CHECK(battle.phase() == 2);
    CHECK_FALSE(battle.lured());
    CHECK(BattleAccess::grade(battle, BattleEnd::Withdrawn, 1.f) == Grade::Pyrrhic);
}

TEST_CASE("companies out of the fog never appear in sight or near the Ming, and stop at the cap") {
    GameData data = quiet();
    data.scenario.breakout.refill.everySec = 8.f;
    data.scenario.breakout.refill.leastSec = 8.f;
    data.scenario.breakout.refill.cap = 20;
    // Nobody comes to the rescue, so that the third act goes on.
    data.scenario.breakout.relief.atSec = 1e6f;
    data.scenario.breakout.relief.earliestSec = 1e6f;
    Battle battle = makeBattle(data);
    enterBasin(battle);
    advance(battle, data.scenario.breakout.lingerSec + 5.f);
    REQUIRE(battle.phase() == 2);

    int fresh = 0;
    for (int tick = 0; tick < 1500; ++tick) {
        // The ring only gathers here; it is not to wear the army down.
        for (const Unit &unit : battle.units()) {
            if (unit.side == Side::Ming) {
                BattleAccess::unit(battle, unit.id).men = unit.maxMen;
            }
        }
        const std::size_t before = battle.units().size();
        battle.step();
        for (std::size_t i = before; i < battle.units().size(); ++i) {
            const Unit &unit = battle.units()[i];
            if (unit.labelKey.rfind(data.scenario.breakout.refill.labelKey, 0) != 0) {
                continue;
            }
            fresh += 1;
            CHECK(unit.duty == AiDuty::Press);
            CHECK_FALSE(battle.inSight(unit.pos));
            for (const Unit &rider : battle.units()) {
                if (rider.side == Side::Ming) {
                    CHECK(gap(rider.pos, unit.pos) > kHiddenMeters - 20.f);
                }
            }
        }
        battle.drainEvents();
    }
    CHECK(fresh > 3);
    const auto standing = std::count_if(battle.units().begin(), battle.units().end(), [](const Unit &unit) {
        return unit.side == Side::Jp && unit.state != UnitState::Gone;
    });
    CHECK(standing <= kRingMost);
}

TEST_CASE("the relief rides in, strikes the pass, and the last act begins") {
    const GameData data = quiet();
    const BreakoutDef &acts = data.scenario.breakout;
    Battle battle = makeBattle(data);
    enterBasin(battle);
    std::vector<Event> events = advance(battle, acts.lingerSec + acts.relief.atSec - 10.f);
    REQUIRE(battle.phase() == 3);
    CHECK(count(events, Event::Type::Reinforcement) == 0);
    events = advance(battle, 20.f);
    CHECK(count(events, Event::Type::Reinforcement) == 1);
    const UnitId relief = named(battle, "yang_left");
    CHECK(battle.unit(relief).side == Side::Ming);
    CHECK(battle.reliefMen() > 0.f);

    const UnitId blocker = named(battle, "motoyasu_yari");
    REQUIRE(battle.unit(blocker).state == UnitState::Steady);
    const UnitId rider = named(battle, "jiading_left");
    BattleAccess::unit(battle, rider).morale = 50.f;
    const float before = battle.unit(blocker).morale;
    place(battle, relief, battle.unit(blocker).pos + Vec2{0.f, -kReliefStrikes + 20.f});
    battle.step();
    CHECK(battle.phase() == 4);
    CHECK(battle.unit(blocker).duty == AiDuty::Press);
    CHECK(battle.unit(blocker).morale < before);
    CHECK(battle.unit(rider).morale > 50.f);
}

TEST_CASE("nobody comes to the help of a general who is already out") {
    const GameData data = quiet();
    const BreakoutDef &acts = data.scenario.breakout;
    Battle battle = makeBattle(data);
    enterBasin(battle);
    advance(battle, acts.lingerSec + acts.holdAfterSec + 10.f);
    REQUIRE(battle.phase() == 3);
    Unit &general = BattleAccess::unit(battle, named(battle, "li_rusong"));
    general.state = UnitState::Gone;
    general.gone = GoneReason::Withdrawn;
    const std::vector<Event> events = advance(battle, acts.relief.atSec);
    CHECK(count(events, Event::Type::Reinforcement) == 0);
}

TEST_CASE("the general's leaving does not end it, his death does, and only men brought out count") {
    const GameData data = quiet();
    SUBCASE("leaving") {
        Battle battle = makeBattle(data);
        battle.step();
        Unit &general = BattleAccess::unit(battle, named(battle, "li_rusong"));
        general.state = UnitState::Gone;
        general.gone = GoneReason::Withdrawn;
        battle.step();
        CHECK_FALSE(battle.isOver());
        BattleAccess::stats(battle).exitedMen = battle.enlisted(Side::Ming) * 0.4f;
        leaveOnly(battle, kNoUnit);
        battle.step();
        REQUIRE(battle.isOver());
        CHECK(battle.result().end == BattleEnd::Withdrawn);
        CHECK(battle.result().rate == doctest::Approx(0.4f));
    }
    SUBCASE("death") {
        Battle battle = makeBattle(data);
        battle.step();
        BattleAccess::kill(battle, named(battle, "li_rusong"), 1e6f);
        battle.step();
        REQUIRE(battle.isOver());
        CHECK(battle.result().grade == Grade::Defeat);
    }
}

TEST_CASE("the best grade asks for the relief to get home too") {
    const GameData data = quiet();
    const BreakoutDef &acts = data.scenario.breakout;
    Battle battle = makeBattle(data);
    enterBasin(battle);
    advance(battle, acts.lingerSec + acts.relief.atSec + 10.f);
    REQUIRE(battle.reliefMen() > 0.f);
    const float enough = data.scenario.result.decisiveRate;
    CHECK(BattleAccess::grade(battle, BattleEnd::Withdrawn, enough) == Grade::Minor);
    BattleAccess::stats(battle).exitedRelief = battle.reliefMen() * acts.relief.keep;
    CHECK(BattleAccess::grade(battle, BattleEnd::Withdrawn, enough) == Grade::Decisive);
    CHECK(BattleAccess::grade(battle, BattleEnd::Withdrawn, data.scenario.result.minorRate) == Grade::Minor);
    CHECK(BattleAccess::grade(battle, BattleEnd::Withdrawn, data.scenario.result.minorRate - 0.01f) == Grade::Pyrrhic);
}

TEST_CASE("the battle number decides which side the flanks come from") {
    const GameData data = quiet();
    bool written = false;
    bool opposite = false;
    for (std::uint64_t seed = 1; seed <= 16 && !(written && opposite); ++seed) {
        BattleOptions options;
        options.aiEnabled = false;
        Battle battle(data.defs, data.scenario, seed, options);
        enterBasin(battle);
        advance(battle, data.scenario.breakout.lingerSec + 4.f);
        const bool west = battle.unit(named(battle, "inoue_samurai")).pos.x < data.scenario.map.width * 0.5f;
        written = written || west;
        opposite = opposite || !west;
    }
    CHECK(written);
    CHECK(opposite);
}

TEST_CASE("only so many of the ring attack at once") {
    const GameData data = breakout();
    Battle battle = makeBattle(data, true);
    enterBasin(battle);
    int most = 0;
    for (int tick = 0; tick < 900 && !battle.isOver(); ++tick) {
        battle.step();
        battle.drainEvents();
        const auto turns = std::count_if(battle.units().begin(), battle.units().end(), [](const Unit &unit) {
            return unit.turnSec > 0.f && unit.state == UnitState::Steady;
        });
        most = std::max(most, static_cast<int>(turns));
    }
    CHECK(most >= 1);
    CHECK(most <= data.scenario.breakout.attackers);
}

TEST_CASE("the beaten front falls back towards the basin") {
    const GameData data = breakout();
    Battle battle = makeBattle(data, true);
    battle.step();
    const UnitId spear = named(battle, "van_yari");
    const float before = battle.unit(spear).pos.y;
    BattleAccess::unit(battle, named(battle, "van_teppo_left")).everBroken = true;
    // It turns about first, which takes a while.
    advance(battle, 120.f);
    CHECK(battle.unit(spear).stance == AiStance::FallBack);
    CHECK(battle.unit(spear).pos.y > before + 20.f);
}

TEST_CASE("the levels change how hard the ring presses and when the relief comes") {
    const GameData data = breakout();
    const BreakoutDef &written = data.scenario.breakout;
    const auto levelled = [&](const char *id) {
        GameData copy = data;
        const auto level = std::find_if(copy.scenario.difficulties.begin(), copy.scenario.difficulties.end(),
                                        [&](const DifficultyDef &item) { return item.id == id; });
        REQUIRE(level != copy.scenario.difficulties.end());
        const DifficultyDef chosen = *level;
        applyDifficulty(copy.defs, copy.scenario, chosen);
        return copy.scenario.breakout;
    };
    CHECK(levelled("easy").attackers == written.attackers - 1);
    CHECK(levelled("normal").attackers == written.attackers);
    CHECK(levelled("hard").attackers == written.attackers + 1);
    CHECK(levelled("hard").relief.atSec == doctest::Approx(written.relief.atSec + 60.f));
}

TEST_CASE("the same number and orders give the same breakout") {
    const GameData data = breakout();
    Battle one = makeBattle(data, true);
    Battle two = makeBattle(data, true);
    enterBasin(one);
    enterBasin(two);
    advance(one, 500.f);
    advance(two, 500.f);
    CHECK(one.stateHash() == two.stateHash());
}
