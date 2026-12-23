#include "../BattleAccess.h"
#include "core/ai/Tree.h"
#include "core/math/Geometry.h"
#include "core/rules/Combat.h"
#include "core/rules/Constants.h"
#include "core/rules/Preview.h"
#include "core/sim/Battle.h"
#include "data/Load.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <string>
#include <vector>

using namespace tq;
using testing::BattleAccess;

namespace {

constexpr float kSouth = std::numbers::pi_v<float> / 2.f;

// Two or three units of the shipped scenario on bare ground, far from everything else.
struct Field {
    GameData data;
    Battle battle;

    explicit Field(const std::vector<const char *> &names, AiDoctrine doctrine = AiDoctrine::Terrain)
        : data(bare(doctrine)), battle(data.defs, data.scenario, 1) {
        for (const Unit &unit : battle.units()) {
            const bool stays = std::any_of(names.begin(), names.end(),
                                           [&](const char *name) { return battle.sceneUnit(name) == unit.id; });
            if (!stays) {
                BattleAccess::unit(battle, unit.id).state = UnitState::Gone;
            }
        }
    }

    static GameData bare(AiDoctrine doctrine) {
        GameData data = loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", "byeokjegwan.json");
        data.scenario.map.paddies.clear();
        data.scenario.map.hills.clear();
        data.scenario.map.road.points.clear();
        data.scenario.ai.doctrine = doctrine;
        return data;
    }

    Unit &unit(const char *name) { return BattleAccess::unit(battle, battle.sceneUnit(name).value()); }

    void place(const char *name, Vec2 pos, float facing) {
        unit(name).pos = pos;
        unit(name).facing = facing;
    }

    void attack(const char *rider, const char *target) {
        Command command;
        command.type = Command::Type::Attack;
        command.units = {unit(rider).id};
        command.target = unit(target).id;
        battle.submit(command);
    }

    void choose(const char *rider, Tactic tactic) {
        Command command;
        command.type = Command::Type::Tactic;
        command.units = {unit(rider).id};
        command.tactic = tactic;
        battle.submit(command);
    }

    float gap(const char *left, const char *right) {
        const Vec2 delta = unit(right).pos - unit(left).pos;
        return std::hypot(delta.x, delta.y);
    }
};

int countEvents(const std::vector<Event> &events, Event::Type type) {
    return static_cast<int>(
        std::count_if(events.begin(), events.end(), [&](const Event &e) { return e.type == type; }));
}

} // namespace

TEST_CASE("a behaviour tree takes the first branch that applies") {
    Field field({"liaodong_center", "van_samurai"});
    field.place("liaodong_center", {440.f, 400.f}, kSouth);
    field.place("van_samurai", {440.f, 640.f}, -kSouth);
    field.attack("liaodong_center", "van_samurai");
    for (int i = 0; i < 11; ++i) {
        field.battle.step();
    }
    // Not spears, so nothing keeps the horse off: a wedge against a steady front.
    CHECK(field.unit("liaodong_center").formation == Formation::Wedge);
    CHECK(field.unit("liaodong_center").act == RiderAct::None);
}

TEST_CASE("a formed ring has no flank, and a forming one still has") {
    Field field({"van_yari"});
    field.place("van_yari", {440.f, 600.f}, -kSouth);
    Unit &yari = field.unit("van_yari");
    const Vec2 behind{440.f, 700.f};
    CHECK(facedSide(yari, behind) == ContactSide::Rear);
    takeFormation(yari, field.battle.typeOf(yari), Formation::Ring);
    CHECK(facedSide(yari, behind) == ContactSide::Rear);
    yari.formSec = 0.f;
    CHECK(facedSide(yari, behind) == ContactSide::Front);
}

TEST_CASE("a formed wedge strikes harder than a line, and is slower to rally") {
    Field field({"liaodong_center", "van_samurai"});
    field.place("liaodong_center", {440.f, 500.f}, kSouth);
    field.place("van_samurai", {440.f, 600.f}, -kSouth);
    Unit &rider = field.unit("liaodong_center");
    const Unit &target = field.unit("van_samurai");
    const auto ratio = [&] {
        return chargeCalc(rider, field.battle.typeOf(rider), target, field.battle.typeOf(target), Ground{}, Ground{})
            .ratio;
    };
    const float line = ratio();
    takeFormation(rider, field.battle.typeOf(rider), Formation::Wedge);
    CHECK(ratio() == doctest::Approx(line)); // not formed yet
    rider.formSec = 0.f;
    CHECK(ratio() == doctest::Approx(line * kChargeWedge));
}

TEST_CASE("riders circle steady spears out of reach and shoot, and charge when they waver") {
    Field field({"liaodong_center", "van_yari"});
    field.place("liaodong_center", {440.f, 420.f}, kSouth);
    field.place("van_yari", {440.f, 640.f}, -kSouth);
    field.unit("liaodong_center").ammo = 9;
    field.attack("liaodong_center", "van_yari");
    int volleys = 0;
    float nearest = 1000.f;
    float round = 0.f;
    bool ringed = false;
    while (field.battle.tick() < 160) {
        field.battle.step();
        const std::vector<Event> events = field.battle.drainEvents();
        volleys += countEvents(events, Event::Type::ThreeEyedVolley);
        CHECK(countEvents(events, Event::Type::Impact) == 0);
        nearest = std::min(nearest, field.gap("liaodong_center", "van_yari"));
        round = std::max(round, field.unit("liaodong_center").lap);
        ringed = ringed || field.unit("van_yari").formation == Formation::Ring;
    }
    CHECK(field.unit("liaodong_center").act == RiderAct::Circle);
    CHECK(volleys >= 3);
    CHECK(nearest > 45.f);
    CHECK(round > 2.f * std::numbers::pi_v<float>); // all the way round
    CHECK(ringed);                                  // and the spears close up against it

    Unit &yari = field.unit("van_yari");
    yari.morale = 25.f;
    yari.state = UnitState::Wavering;
    bool swung = false;
    float widest = 0.f;
    bool struck = false;
    for (int i = 0; i < 150 && !struck; ++i) {
        yari.morale = std::max(yari.morale, 22.f);
        yari.state = UnitState::Wavering;
        field.battle.step();
        swung = swung || field.unit("liaodong_center").act == RiderAct::Swing;
        widest = std::max(widest, field.gap("liaodong_center", "van_yari"));
        struck = countEvents(field.battle.drainEvents(), Event::Type::Impact) > 0;
    }
    CHECK(swung);
    CHECK(widest > kSwingMeters - kSwingSlop);
    CHECK(struck);
}

TEST_CASE("riders do not circle spears that have gunners by them") {
    Field field({"liaodong_center", "van_yari", "van_teppo_left"});
    field.place("liaodong_center", {440.f, 420.f}, kSouth);
    field.place("van_yari", {440.f, 640.f}, -kSouth);
    field.place("van_teppo_left", {540.f, 640.f}, -kSouth);
    const UnitId rider = field.unit("liaodong_center").id;
    const UnitId yari = field.unit("van_yari").id;
    CHECK(field.battle.planAttack(rider, yari) == Tactic::Line);
    field.unit("van_teppo_left").state = UnitState::Gone;
    CHECK(field.battle.planAttack(rider, yari) == Tactic::Circle);
}

TEST_CASE("the player's choice overrides the riders' own, and the old doctrine leaves them in line") {
    Field field({"liaodong_center", "van_samurai"}, AiDoctrine::Pursue);
    field.place("liaodong_center", {440.f, 400.f}, kSouth);
    field.place("van_samurai", {440.f, 640.f}, -kSouth);
    const UnitId rider = field.unit("liaodong_center").id;
    const UnitId target = field.unit("van_samurai").id;
    CHECK(field.battle.planAttack(rider, target) == Tactic::Line);
    field.choose("liaodong_center", Tactic::Circle);
    field.battle.step();
    CHECK(field.battle.planAttack(rider, target) == Tactic::Circle);
    field.choose("liaodong_center", Tactic::Wedge);
    field.battle.step();
    CHECK(field.battle.planAttack(rider, target) == Tactic::Wedge);
}

TEST_CASE("another enemy company in the way turns the ride back") {
    Field field({"liaodong_center", "van_yari", "van_samurai"});
    field.place("liaodong_center", {440.f, 578.f}, 0.f);
    field.place("van_yari", {440.f, 640.f}, -kSouth);
    field.place("van_samurai", {540.f, 660.f}, -kSouth);
    field.unit("van_samurai").order.type = Order::Type::Hold;
    field.choose("liaodong_center", Tactic::Circle);
    field.attack("liaodong_center", "van_yari");
    field.battle.step();
    Unit &rider = field.unit("liaodong_center");
    bool forth = false;
    bool back = false;
    for (int i = 0; i < 120; ++i) {
        // The others stand still, so that only the ride is under test.
        field.place("van_yari", {440.f, 640.f}, field.unit("van_yari").facing);
        field.place("van_samurai", {540.f, 660.f}, -kSouth);
        field.battle.step();
        if (rider.act == RiderAct::Circle) {
            forth = forth || rider.turnWay > 0.f;
            back = back || rider.turnWay < 0.f;
        }
        CHECK(field.gap("liaodong_center", "van_samurai") > 30.f);
    }
    CHECK(forth);
    CHECK(back);
}

TEST_CASE("riders at the circle are not pinned by samurai coming at them") {
    Field field({"liaodong_center", "van_yari", "van_samurai"});
    field.place("liaodong_center", {440.f, 440.f}, kSouth);
    field.place("van_yari", {440.f, 640.f}, -kSouth);
    field.place("van_samurai", {440.f, 730.f}, -kSouth);
    field.choose("liaodong_center", Tactic::Circle);
    field.unit("liaodong_center").ammo = 99;
    field.attack("liaodong_center", "van_yari");
    int caught = 0;
    for (int i = 0; i < 300; ++i) {
        Unit &samurai = field.unit("van_samurai");
        samurai.order.type = Order::Type::Attack;
        samurai.order.target = field.unit("liaodong_center").id;
        field.unit("van_yari").order = {};
        field.battle.step();
        caught += field.unit("liaodong_center").contacts.empty() ? 0 : 1;
    }
    // A brush at most: they break away and ride on.
    CHECK(caught < 10);
    CHECK(field.unit("liaodong_center").act != RiderAct::None);
    CHECK(field.unit("liaodong_center").men > 420.f);
}

TEST_CASE("the forecast knows the riders' plan") {
    Field field({"liaodong_center", "van_yari", "van_samurai"});
    field.place("liaodong_center", {440.f, 420.f}, kSouth);
    field.place("van_yari", {440.f, 640.f}, -kSouth);
    field.place("van_samurai", {200.f, 640.f}, -kSouth);
    const UnitId rider = field.unit("liaodong_center").id;
    CHECK(previewAttack(field.battle, rider, field.unit("van_yari").id).verdict == Verdict::Circle);
    const Preview wedge = previewAttack(field.battle, rider, field.unit("van_samurai").id);
    CHECK(
        std::any_of(wedge.mods.begin(), wedge.mods.end(), [](const auto &mod) { return mod.kind == ModKind::Wedge; }));
}

TEST_CASE("riders come about in a curve near the target, without jerks") {
    Field field({"liaodong_center", "van_yari", "van_samurai"});
    field.place("liaodong_center", {440.f, 400.f}, kSouth);
    field.place("van_yari", {450.f, 650.f}, -kSouth);
    field.place("van_samurai", {420.f, 730.f}, -kSouth);
    field.attack("liaodong_center", "van_yari");
    float jerk = 0.f;
    float farthest = 0.f;
    float last = -1.f;
    int turns = 0;
    float way = 0.f;
    for (int i = 0; i < 400; ++i) {
        // Standing samurai shut off the southern half of the circle.
        field.unit("van_samurai").order = {};
        field.battle.step();
        const Unit &rider = field.unit("liaodong_center");
        if (rider.act != RiderAct::Circle || rider.lap == 0.f || !rider.contacts.empty()) {
            last = -1.f;
            continue;
        }
        const Vec2 step = rider.pos - rider.prevPos;
        const float speed = std::hypot(step.x, step.y) / kTickSeconds;
        if (last >= 0.f) {
            jerk = std::max(jerk, std::fabs(speed - last) / kTickSeconds);
        }
        last = speed;
        turns += way != 0.f && way != rider.turnWay ? 1 : 0;
        way = rider.turnWay;
        farthest = std::max(farthest, field.gap("liaodong_center", "van_yari"));
    }
    CHECK(turns >= 1);
    CHECK(farthest < 160.f);
    CHECK(jerk < 1.f);
}
