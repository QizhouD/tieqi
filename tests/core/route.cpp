// B2: steep heights slow everyone, and companies find their way round them.
#include "core/rules/Route.h"
#include "core/rules/Terrain.h"
#include "core/sim/Battle.h"
#include "data/Load.h"

#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>

using namespace tq;

namespace {

MapDef walled() {
    MapDef map;
    map.width = 1600.f;
    map.height = 1600.f;
    // A wall across the map with one gap, 300 m wide, at x 1000 to 1300.
    map.ridges.push_back({50.f, {{0.f, 800.f}, {950.f, 800.f}}});
    map.ridges.push_back({50.f, {{1350.f, 800.f}, {1600.f, 800.f}}});
    return map;
}

GameData field(const MapDef &map) {
    GameData data = loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", "byeokjegwan.json");
    data.scenario.map = map;
    data.scenario.flow = {};
    std::erase_if(data.scenario.deployment, [](const Placement &unit) {
        return unit.id != "li_rusong" && unit.id != "liaodong_center" && unit.id != "van_yari";
    });
    for (Placement &unit : data.scenario.deployment) {
        unit.pos = unit.id == "van_yari" ? Vec2{1500.f, 1500.f} : Vec2{300.f, unit.id == "li_rusong" ? 200.f : 400.f};
    }
    return data;
}

} // namespace

TEST_CASE("steep ground is found first and is the slowest") {
    const MapDef map = walled();
    CHECK(terrainAt(map, {500.f, 800.f}) == Terrain::Steep);
    CHECK(terrainAt(map, {500.f, 849.f}) == Terrain::Steep);
    CHECK(terrainAt(map, {500.f, 851.f}) == Terrain::Open);
    CHECK(terrainAt(map, {1150.f, 800.f}) == Terrain::Open);
    CHECK(heightAt(map, {500.f, 800.f}) == doctest::Approx(50.f));
    for (const UnitClass unit : {UnitClass::Cavalry, UnitClass::Infantry}) {
        CHECK(terrainSpeed(unit, Terrain::Steep) < terrainSpeed(unit, Terrain::Paddy));
    }
    const Ground ground = groundAt(map, {500.f, 800.f}, 0.f, 24.f, 60.f);
    CHECK(ground.steep == doctest::Approx(1.f));
    CHECK(ground.hill == 0.f);
}

TEST_CASE("the way round goes through the gap and is direct when nothing is in between") {
    const MapDef map = walled();
    const RouteMap routes(map);
    REQUIRE(routes.needed());
    CHECK_FALSE(RouteMap(MapDef{}).needed());

    const std::vector<Vec2> open = routes.find(map, {200.f, 300.f}, {900.f, 500.f});
    REQUIRE(open.size() == 1);
    CHECK(open.front().x == 900.f);

    const std::vector<Vec2> round = routes.find(map, {300.f, 400.f}, {300.f, 1200.f});
    REQUIRE(round.size() >= 2);
    CHECK(round.back().y == 1200.f);
    Vec2 from{300.f, 400.f};
    bool gap = false;
    for (const Vec2 &corner : round) {
        CHECK_FALSE(crossesSteep(map, from, corner, 10.f));
        gap = gap || (corner.x > 1000.f && corner.x < 1300.f);
        from = corner;
    }
    CHECK(gap);
}

TEST_CASE("a company sent across a ridge rides round it and arrives") {
    const GameData data = field(walled());
    BattleOptions options;
    options.aiEnabled = false;
    Battle battle(data.defs, data.scenario, 1, options);
    const UnitId id = *battle.sceneUnit("liaodong_center");
    Command move;
    move.type = Command::Type::Move;
    move.units = {id};
    move.point = {300.f, 1200.f};
    battle.submit(move);
    bool climbed = false;
    int ticks = 0;
    while (battle.unit(id).order.type == Order::Type::Move || ticks == 0) {
        battle.step();
        climbed = climbed || battle.terrainAt(battle.unit(id).pos) == Terrain::Steep;
        REQUIRE(++ticks < 1500);
    }
    CHECK_FALSE(climbed);
    CHECK(std::hypot(battle.unit(id).pos.x - 300.f, battle.unit(id).pos.y - 1200.f) < 15.f);
    CHECK(battle.unit(id).route.empty());
}

TEST_CASE("a company sent onto the heights climbs them") {
    const GameData data = field(walled());
    BattleOptions options;
    options.aiEnabled = false;
    Battle battle(data.defs, data.scenario, 1, options);
    const UnitId id = *battle.sceneUnit("liaodong_center");
    Command move;
    move.type = Command::Type::Move;
    move.units = {id};
    move.point = {400.f, 800.f};
    battle.submit(move);
    for (int i = 0; i < 400; ++i) {
        battle.step();
    }
    CHECK(battle.terrainAt(battle.unit(id).pos) == Terrain::Steep);
}

TEST_CASE("a map without ridges keeps no routes") {
    const GameData data = loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", "byeokjegwan.json");
    CHECK(data.scenario.map.ridges.empty());
    Battle battle(data.defs, data.scenario, 1);
    for (int i = 0; i < 300; ++i) {
        battle.step();
    }
    for (const Unit &unit : battle.units()) {
        CHECK(unit.route.empty());
    }
}
