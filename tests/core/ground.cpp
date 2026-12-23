#include "core/ai/Ground.h"
#include "../BattleAccess.h"
#include "core/rules/Constants.h"
#include "core/rules/Terrain.h"
#include "core/sim/Battle.h"
#include "data/Load.h"

#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <numbers>
#include <vector>

using namespace tq;
using testing::BattleAccess;

namespace {

constexpr float kNorth = -std::numbers::pi_v<float> / 2.f;

float gapOf(Vec2 left, Vec2 right) {
    const Vec2 delta = right - left;
    return std::sqrt(dot(delta, delta));
}

// The shipped scenario on bare ground, so that each case sets up its own terrain.
GameData flatField() {
    GameData data = loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", "byeokjegwan.json");
    REQUIRE(data.scenario.ai.doctrine == AiDoctrine::Terrain);
    data.scenario.map.paddies.clear();
    data.scenario.map.hills.clear();
    data.scenario.map.road.points.clear();
    return data;
}

// Leaves only the named units, all of them out of contact.
void keep(Battle &battle, const std::vector<const char *> &names) {
    for (const Unit &unit : battle.units()) {
        bool stays = false;
        for (const char *name : names) {
            stays = stays || battle.sceneUnit(name) == unit.id;
        }
        if (!stays) {
            BattleAccess::unit(battle, unit.id).state = UnitState::Gone;
        }
    }
}

Unit &named(Battle &battle, const char *name) { return BattleAccess::unit(battle, battle.sceneUnit(name).value()); }

// Past the holding time, so the vanguard may advance.
void release(Battle &battle) { BattleAccess::setTick(battle, 460); }

} // namespace

TEST_CASE("ground cover follows the charge factors") {
    // Mud takes the shock of a charge and the pace that makes it.
    constexpr float kMud = kChargePaddy * kTerrainPaddyCavalry;
    MapDef map;
    map.paddies = {{100.f, 100.f, 200.f, 200.f}};
    map.hills = {{600.f, 200.f, 100.f, 100.f}};
    CHECK(groundCover(map, {450.f, 700.f}, kNorth, false) == 0.f);
    CHECK(groundCover(map, {200.f, 200.f}, kNorth, false) == doctest::Approx(1.f - kMud));
    // Near the hill's southern foot the rider coming from below is off the hill.
    CHECK(groundCover(map, {600.f, 285.f}, -kNorth, false) > 0.f);
    // Behind a paddy: the rider's last strides are in the mud, but the flanks are partly open.
    const float behind = groundCover(map, {200.f, 310.f}, kNorth, false);
    CHECK(behind > 0.f);
    CHECK(behind <= 1.f - kMud);
    // Guns prefer to look over the mud rather than stand in it.
    CHECK(groundCover(map, {200.f, 310.f}, kNorth, true) > groundCover(map, {200.f, 200.f}, kNorth, true));
}

TEST_CASE("a unit walks to good ground nearby, holds it, and does not chase a distant enemy") {
    GameData data = flatField();
    data.scenario.map.paddies = {{380.f, 560.f, 140.f, 100.f}};
    Battle battle(data.defs, data.scenario, 1);
    keep(battle, {"van_yari", "liaodong_center"});
    Unit &yari = named(battle, "van_yari");
    yari.pos = {450.f, 690.f};
    named(battle, "liaodong_center").pos = {450.f, 300.f};
    for (int i = 0; i < 200; ++i) {
        battle.step();
    }
    REQUIRE(yari.post.has_value());
    CHECK(groundCover(data.scenario.map, *yari.post, kNorth, false) > 0.2f);
    CHECK(gapOf(yari.pos, *yari.post) <= kAiPostSlop);
    CHECK(yari.stance == AiStance::Hold);
    CHECK(yari.order.type == Order::Type::Hold);
    CHECK(std::fabs(yari.facing - kNorth) < 0.2f);
}

TEST_CASE("foot stands and faces a charge instead of meeting it") {
    const GameData data = flatField();
    Battle battle(data.defs, data.scenario, 1);
    keep(battle, {"van_samurai", "liaodong_center"});
    Unit &samurai = named(battle, "van_samurai");
    Unit &rider = named(battle, "liaodong_center");
    samurai.pos = {450.f, 600.f};
    rider.pos = {600.f, 600.f};
    rider.facing = std::numbers::pi_v<float>;
    rider.charging = true;
    BattleAccess::think(battle);
    CHECK(samurai.stance == AiStance::Brace);
    CHECK(samurai.order.type == Order::Type::Hold);
    REQUIRE(samurai.order.face.has_value());
    CHECK(*samurai.order.face == doctest::Approx(0.f));

    // A rider going past is not a charge at this unit.
    rider.facing = 0.f;
    CHECK_FALSE(chargesAt(rider, samurai));
}

TEST_CASE("counterattacks take spent enemies inside the leash and stop there") {
    const GameData data = flatField();
    Battle battle(data.defs, data.scenario, 1);
    keep(battle, {"van_samurai", "liaodong_center"});
    Unit &samurai = named(battle, "van_samurai");
    Unit &rider = named(battle, "liaodong_center");
    samurai.pos = {450.f, 600.f};
    samurai.post = samurai.pos;
    rider.pos = {450.f, 480.f};

    // Fresh horse 120 m away is left alone by a samurai company without support.
    BattleAccess::think(battle);
    CHECK(samurai.order.type == Order::Type::Hold);

    rider.recoverSec = 30.f;
    BattleAccess::think(battle);
    CHECK(samurai.stance == AiStance::Counter);
    CHECK(samurai.order.type == Order::Type::Attack);
    CHECK(samurai.order.target == rider.id);

    rider.pos = {450.f, 600.f - kAiLeashShock * kAiLeashKeep - 1.f};
    BattleAccess::think(battle);
    CHECK(samurai.order.type != Order::Type::Attack);

    // Shaken enemies out of reach do not lure it out either.
    rider.state = UnitState::Wavering;
    BattleAccess::think(battle);
    CHECK(samurai.order.type != Order::Type::Attack);
}

TEST_CASE("samurai sally only with local superiority") {
    const GameData data = flatField();
    Battle battle(data.defs, data.scenario, 1);
    keep(battle, {"van_samurai", "van_yari", "liaodong_center"});
    Unit &samurai = named(battle, "van_samurai");
    Unit &yari = named(battle, "van_yari");
    Unit &rider = named(battle, "liaodong_center");
    samurai.pos = {450.f, 600.f};
    samurai.post = samurai.pos;
    rider.pos = {450.f, 480.f};
    yari.pos = {700.f, 900.f};
    BattleAccess::think(battle);
    CHECK(samurai.order.type == Order::Type::Hold);
    yari.pos = {520.f, 590.f};
    BattleAccess::think(battle);
    CHECK(samurai.order.type == Order::Type::Attack);
    CHECK(yari.order.type == Order::Type::Hold);
}

TEST_CASE("the vanguard waits, then advances by bounds with guns and foot taking turns") {
    const GameData data = flatField();
    Battle battle(data.defs, data.scenario, 1);
    keep(battle, {"van_yari", "van_teppo_left", "liaodong_center"});
    // Looked up each time: units that arrive during the battle move the others in memory.
    const auto yari = [&]() -> Unit & { return named(battle, "van_yari"); };
    const auto guns = [&]() -> Unit & { return named(battle, "van_teppo_left"); };
    yari().pos = {450.f, 600.f};
    guns().pos = {350.f, 600.f};
    named(battle, "liaodong_center").pos = {400.f, 350.f};
    BattleAccess::think(battle);
    CHECK(yari().order.type == Order::Type::Hold);
    CHECK(guns().order.type == Order::Type::Hold);

    release(battle);
    bool moved = false;
    for (int i = 0; i < 600; ++i) {
        battle.step();
        const bool yariMoves = yari().order.type == Order::Type::Move && yari().stance == AiStance::Bound;
        const bool gunsMove = guns().order.type == Order::Type::Move && guns().stance == AiStance::Bound;
        CHECK_FALSE((yariMoves && gunsMove));
        moved = moved || yariMoves || gunsMove;
    }
    CHECK(moved);
    // The guns end in range of a standing target without closing to contact.
    const float gap = gapOf(guns().pos, named(battle, "liaodong_center").pos);
    CHECK(gap <= battle.typeOf(guns()).range * kShotClose);
    CHECK(gap > 60.f);
}

TEST_CASE("good ground behind a neighbour is left alone") {
    GameData data = flatField();
    // Mud that only covers a company standing just south of it, on the far side of the guns.
    data.scenario.map.paddies = {{380.f, 490.f, 140.f, 30.f}};
    Battle battle(data.defs, data.scenario, 1);
    keep(battle, {"van_yari", "van_teppo_left", "liaodong_center"});
    Unit &yari = named(battle, "van_yari");
    Unit &guns = named(battle, "van_teppo_left");
    named(battle, "liaodong_center").pos = {450.f, 250.f};
    guns.pos = {450.f, 568.f};
    guns.post = guns.pos;
    yari.pos = {450.f, 600.f};
    BattleAccess::think(battle);
    REQUIRE(yari.post.has_value());
    CHECK(yari.post->y > guns.pos.y);

    // With the guns out of the way the same spot is taken.
    guns.pos = {700.f, 568.f};
    guns.post = guns.pos;
    yari.post.reset();
    BattleAccess::think(battle);
    REQUIRE(yari.post.has_value());
    CHECK(yari.post->y < 568.f);
}

TEST_CASE("shaken foot falls back when no enemy is near") {
    const GameData data = flatField();
    Battle battle(data.defs, data.scenario, 1);
    keep(battle, {"van_yari", "liaodong_center"});
    Unit &yari = named(battle, "van_yari");
    Unit &rider = named(battle, "liaodong_center");
    yari.pos = {450.f, 600.f};
    yari.state = UnitState::Wavering;
    yari.morale = 40.f;
    rider.pos = {450.f, 350.f};
    BattleAccess::think(battle);
    CHECK(yari.stance == AiStance::FallBack);
    CHECK(yari.order.type == Order::Type::Move);
    CHECK(yari.order.point.y > yari.pos.y);

    // Turning its back on horse this close would be worse than standing.
    yari.stance = AiStance::Hold;
    yari.order = {};
    rider.pos = {450.f, 450.f};
    BattleAccess::think(battle);
    CHECK(yari.stance != AiStance::FallBack);
}

TEST_CASE("the grand assault releases everyone") {
    const GameData data = flatField();
    Battle battle(data.defs, data.scenario, 1);
    keep(battle, {"van_samurai", "liaodong_center"});
    Unit &samurai = named(battle, "van_samurai");
    samurai.pos = {450.f, 800.f};
    named(battle, "liaodong_center").pos = {450.f, 300.f};
    BattleAccess::think(battle);
    CHECK(samurai.order.type != Order::Type::Attack);
    release(battle);
    battle.step();
    BattleAccess::launchAssault(battle);
    for (int i = 0; i < 10; ++i) {
        battle.step();
    }
    CHECK(samurai.stance == AiStance::Assault);
    CHECK(samurai.order.type == Order::Type::Attack);
}
