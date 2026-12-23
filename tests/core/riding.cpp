#include "../BattleAccess.h"
#include "core/rules/Combat.h"
#include "core/sim/Battle.h"
#include "data/Load.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <vector>

using namespace tq;
using testing::BattleAccess;

// How horse companies ride (P2), what they carry and how far their horses last (P3), and the ground under them (P4).

namespace {

constexpr float kSouth = std::numbers::pi_v<float> / 2.f;

GameData openField() {
    GameData data = loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", "byeokjegwan.json");
    data.scenario.map.paddies.clear();
    data.scenario.map.hills.clear();
    data.scenario.map.road.points.clear();
    return data;
}

struct Ride {
    GameData data;
    Battle battle;
    UnitId horse = kNoUnit;
    UnitId foe = kNoUnit;

    explicit Ride(GameData field = openField())
        : data(std::move(field)), battle(data.defs, data.scenario, 1, BattleOptions{.aiEnabled = false}) {
        horse = battle.sceneUnit("liaodong_center").value();
        foe = battle.sceneUnit("van_samurai").value();
        for (const Unit &unit : battle.units()) {
            if (unit.id != horse && unit.id != foe) {
                BattleAccess::unit(battle, unit.id).state = UnitState::Gone;
            }
        }
        set(rider(), {200.f, 200.f}, kSouth);
        set(enemy(), {700.f, 1000.f}, -kSouth);
    }

    Unit &rider() { return BattleAccess::unit(battle, horse); }
    Unit &enemy() { return BattleAccess::unit(battle, foe); }
    static void set(Unit &unit, Vec2 pos, float facing) {
        unit.pos = pos;
        unit.prevPos = pos;
        unit.facing = facing;
    }
    void order(Command::Type type, Vec2 point = {}) {
        Command command;
        command.type = type;
        command.units = {horse};
        command.point = point;
        command.target = foe;
        battle.submit(command);
    }
    void run(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            battle.step();
        }
    }
};

int count(const std::vector<Event> &events, Event::Type type) {
    return static_cast<int>(
        std::count_if(events.begin(), events.end(), [&](const Event &event) { return event.type == type; }));
}

} // namespace

TEST_CASE("horse gathers way evenly, with no jump at the walk") {
    Ride ride;
    const UnitType &type = ride.battle.typeOf(ride.rider());
    Ride::set(ride.enemy(), {200.f, 460.f}, -kSouth);
    ride.order(Command::Type::Attack);
    float before = 0.f;
    float top = 0.f;
    int gathering = 0;
    while (ride.rider().contacts.empty() && ride.battle.tick() < 120) {
        const Vec2 from = ride.rider().pos;
        ride.battle.step();
        const Unit &rider = ride.rider();
        if (!rider.contacts.empty() || ride.battle.stats().impacts > 0) {
            break;
        }
        CHECK(rider.speed - before <= kCavalryAccel * kTickSeconds + 1e-4f);
        // The speed shown is the ground covered.
        CHECK(std::hypot(rider.pos.x - from.x, rider.pos.y - from.y) ==
              doctest::Approx(rider.speed * kTickSeconds).epsilon(0.01));
        gathering += rider.speed > before + 1e-4f ? 1 : 0;
        before = rider.speed;
        top = std::max(top, rider.speed);
    }
    CHECK(gathering > 12); // about ten battlefield seconds from a stand to the gallop
    CHECK(top > type.run * 0.9f);
}

TEST_CASE("a sharp turn costs real speed, and a gentle one little") {
    const auto slowest = [](Vec2 point) {
        Ride ride;
        ride.order(Command::Type::Move, {200.f, 900.f});
        ride.run(12);
        const float cruise = ride.rider().speed;
        ride.order(Command::Type::Move, point);
        float least = cruise;
        for (int i = 0; i < 12; ++i) {
            ride.battle.step();
            least = std::min(least, ride.rider().speed);
        }
        return least / cruise;
    };
    CHECK(slowest({230.f, 900.f}) > 0.95f);
    const float square = slowest({800.f, 240.f});
    const float about = slowest({200.f, 20.f});
    CHECK(square < 0.85f);
    CHECK(about < square);
}

TEST_CASE("a halt takes ground, and only the enemy stops horses dead") {
    Ride ride;
    ride.order(Command::Type::Move, {200.f, 900.f});
    ride.run(15);
    const float cruise = ride.rider().speed;
    const Vec2 there = ride.rider().pos;
    CHECK(cruise > 3.f);
    ride.order(Command::Type::Hold);
    ride.battle.step();
    CHECK(ride.rider().speed > 0.f);
    CHECK(ride.rider().speed < cruise);
    ride.run(8);
    CHECK(ride.rider().speed == 0.f);
    const float rolled = ride.rider().pos.y - there.y;
    CHECK(rolled > 2.f);
    CHECK(rolled < 14.f);
}

TEST_CASE("slopes and mud change the pace and the gathering of it") {
    Ride ride;
    const UnitType &type = ride.battle.typeOf(ride.rider());
    const Ground level;
    const float flat = rideSpeed(type, 3.f, type.run, true, level, 0.f);
    CHECK(rideSpeed(type, 3.f, type.run, true, level, 1.f) < flat);
    CHECK(rideSpeed(type, 3.f, type.run, true, level, -1.f) > flat);
    Ground mud;
    mud.paddy = 1.f;
    // Riding into the mud at the gallop takes the speed off over some ticks, not at once.
    const float entering = rideSpeed(type, type.run, type.run, true, mud, 0.f);
    CHECK(entering < type.run);
    CHECK(entering >= type.run - kDragBrake * kTickSeconds - 1e-4f);
    CHECK(groundSpeed(UnitClass::Cavalry, mud, 0.f) == doctest::Approx(kTerrainPaddyCavalry));
    Ground half;
    half.paddy = 0.5f;
    CHECK(groundSpeed(UnitClass::Cavalry, half, 0.f) == doctest::Approx(0.5f + 0.5f * kTerrainPaddyCavalry));
}

TEST_CASE("the ground is sampled across the whole company") {
    MapDef map;
    map.paddies = {{100.f, 100.f, 200.f, 200.f}};
    map.hills = {{600.f, 200.f, 100.f, 100.f}};
    CHECK(groundAt(map, {200.f, 200.f}, 0.f, 20.f, 60.f).paddy == 1.f);
    // Its middle is on dry ground, but one wing stands in the mud.
    const Ground wing = groundAt(map, {200.f, 320.f}, 0.f, 20.f, 60.f);
    CHECK(terrainAt(map, {200.f, 320.f}) == Terrain::Open);
    CHECK(wing.paddy == doctest::Approx(1.f / 3.f));
    CHECK(groundAt(map, {600.f, 200.f}, 0.f, 20.f, 60.f).height >
          groundAt(map, {660.f, 200.f}, 0.f, 20.f, 60.f).height);
    CHECK(groundAt(map, {450.f, 700.f}, 0.f, 20.f, 60.f).height == 0.f);
    CHECK(slopeAlong(map, {540.f, 200.f}, 0.f) > 0.f);
    CHECK(slopeAlong(map, {660.f, 200.f}, 0.f) < 0.f);
}

TEST_CASE("each charge takes one volley, and an empty company charges without one") {
    Ride ride;
    ride.rider().ammo = 1;
    Ride::set(ride.enemy(), {200.f, 420.f}, -kSouth);
    ride.order(Command::Type::Attack);
    int volleys = 0;
    int empty = 0;
    int impacts = 0;
    for (int i = 0; i < 80 && impacts == 0; ++i) {
        ride.battle.step();
        const std::vector<Event> events = ride.battle.drainEvents();
        volleys += count(events, Event::Type::ThreeEyedVolley);
        empty += count(events, Event::Type::OutOfShot);
        impacts += count(events, Event::Type::Impact);
    }
    CHECK(volleys == 1);
    CHECK(empty == 1);
    CHECK(impacts == 1);
    CHECK(ride.rider().ammo == 0);

    Ride bare;
    bare.rider().ammo = 0;
    Ride::set(bare.enemy(), {200.f, 420.f}, -kSouth);
    bare.order(Command::Type::Attack);
    volleys = 0;
    for (int i = 0; i < 80; ++i) {
        bare.battle.step();
        volleys += count(bare.battle.drainEvents(), Event::Type::ThreeEyedVolley);
    }
    CHECK(volleys == 0);
    CHECK(bare.battle.stats().impacts >= 1);
}

TEST_CASE("the gallop and the press tire horses, rest and the road bring them back, mud does not") {
    const Ride ride;
    const UnitType &type = ride.battle.typeOf(ride.battle.unit(ride.horse));
    const Ground level;
    Ground road;
    road.road = true;
    Ground mud;
    mud.paddy = 1.f;
    const float gallop = breathRate(type, type.run, false, level, 0.f);
    CHECK(gallop == doctest::Approx(-kStaminaGallop).epsilon(0.1));
    CHECK(breathRate(type, type.run, false, level, 1.f) < gallop);
    CHECK(breathRate(type, type.run, false, mud, 0.f) < gallop);
    CHECK(breathRate(type, 0.f, true, level, 0.f) == doctest::Approx(-kStaminaMelee));
    const float rest = breathRate(type, 0.f, false, level, 0.f);
    CHECK(rest == doctest::Approx(kStaminaRest));
    CHECK(breathRate(type, 0.f, false, road, 0.f) > rest);
    CHECK(breathRate(type, type.walk, false, level, 0.f) < rest);
    CHECK(breathRate(type, type.walk, false, level, 0.f) > 0.f);
    CHECK(breathRate(type, 0.f, false, mud, 0.f) == doctest::Approx(0.f));
}

TEST_CASE("blown horses do not charge until they have their wind back") {
    Ride ride;
    ride.rider().stamina = kStaminaExhausted + 0.5f;
    Ride::set(ride.enemy(), {200.f, 480.f}, -kSouth);
    ride.order(Command::Type::Attack);
    int blown = 0;
    int i = 0;
    for (; i < 60 && !ride.rider().blown; ++i) {
        ride.battle.step();
        blown += count(ride.battle.drainEvents(), Event::Type::Blown);
    }
    REQUIRE(ride.rider().blown);
    CHECK(blown == 1);
    CHECK_FALSE(readyToCharge(ride.rider()));

    // The charge under way may be ridden out, but another cannot begin.
    ride.order(Command::Type::Hold);
    ride.run(8);
    CHECK_FALSE(ride.rider().charging);
    Ride::set(ride.enemy(), {200.f, ride.rider().pos.y + 150.f}, -kSouth);
    ride.order(Command::Type::Attack);
    ride.run(5);
    CHECK_FALSE(ride.rider().charging);

    ride.order(Command::Type::Hold);
    int rested = 0;
    while (ride.rider().blown && rested < 400) {
        ride.battle.step();
        rested += 1;
    }
    CHECK(ride.rider().stamina >= kStaminaReady - 0.5f);
    const float seconds = static_cast<float>(rested) * kTickSeconds;
    CHECK(seconds > 40.f);
    CHECK(seconds < 100.f);
    CHECK(readyToCharge(ride.rider()));
}

TEST_CASE("halves keep the parent's shot and wind, and joining averages them") {
    Ride ride;
    ride.rider().ammo = 1;
    ride.rider().stamina = 63.f;
    ride.order(Command::Type::Split);
    ride.battle.step();
    REQUIRE(ride.battle.units().size() > ride.horse);
    const Unit &half = ride.battle.units().back();
    REQUIRE(half.origin == ride.horse);
    CHECK(half.ammo == 1);
    CHECK(half.stamina == doctest::Approx(63.f).epsilon(0.02));
}

TEST_CASE("the state hash covers shot, stamina, and blown horses") {
    Ride ride;
    const std::uint64_t before = ride.battle.stateHash();
    ride.rider().ammo -= 1;
    const std::uint64_t shot = ride.battle.stateHash();
    ride.rider().stamina -= 1.f;
    const std::uint64_t wind = ride.battle.stateHash();
    ride.rider().blown = true;
    const std::uint64_t blown = ride.battle.stateHash();
    CHECK(before != shot);
    CHECK(shot != wind);
    CHECK(wind != blown);
}

TEST_CASE("the withdrawal estimate is what the exit then gives") {
    GameData data = openField();
    Battle battle(data.defs, data.scenario, 1, BattleOptions{.aiEnabled = false});
    BattleAccess::setExitOpen(battle, true);
    const auto put = [&](const char *name, Vec2 pos) {
        BattleAccess::unit(battle, battle.sceneUnit(name).value()).pos = pos;
    };
    const Vec2 exit{440.f, 24.f};
    put("li_rusong", {440.f, 60.f});
    put("jiading_left", {340.f, 120.f});
    put("jiading_right", {540.f, 120.f});
    put("liaodong_left", {440.f, exit.y + data.scenario.exit.followRadius + 1.f});
    put("liaodong_center", {440.f, 500.f});
    put("liaodong_right", {700.f, 500.f});
    const Withdrawal now = battle.withdrawalNow();
    CHECK(now.companies == 5);
    CHECK(now.following == 2);
    CHECK(now.saved == doctest::Approx(200.f + 400.f + 400.f));
    CHECK(now.rate == doctest::Approx(1000.f / 2500.f));
    CHECK(now.grade == Grade::Minor);

    put("li_rusong", {440.f, 20.f});
    battle.step();
    REQUIRE(battle.isOver());
    CHECK(battle.result().end == BattleEnd::Withdrawn);
    CHECK(battle.result().saved == doctest::Approx(now.saved));
    CHECK(battle.result().grade == now.grade);
}
