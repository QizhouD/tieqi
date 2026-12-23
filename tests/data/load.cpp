#include "data/Load.h"
#include "core/defs/Difficulty.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <string>

using namespace tq;

namespace {

std::filesystem::path sourceRoot() { return TQ_SOURCE_DIR; }

std::string unitsError(const char *file) {
    const std::filesystem::path path = sourceRoot() / "tests/data/bad" / file;
    try {
        loadUnits(path);
    } catch (const DataError &error) {
        return error.what();
    }
    return {};
}

std::string scenarioError(const char *file) {
    const StringTable zh = loadStrings(sourceRoot() / "data/strings/zh-Hant.json");
    const GameDefs defs = loadUnits(sourceRoot() / "data/units.json", &zh);
    try {
        loadScenario(sourceRoot() / "tests/data/bad" / file, defs, zh);
    } catch (const DataError &error) {
        return error.what();
    }
    return {};
}

void expect(const std::string &message, const char *fragment) {
    REQUIRE_FALSE(message.empty());
    CHECK_MESSAGE(message.find(fragment) != std::string::npos, message);
}

const UnitType &typeOf(const GameDefs &defs, const char *id) {
    const UnitType *type = defs.find(id);
    REQUIRE(type != nullptr);
    return *type;
}

float radians(float degrees) { return degrees * std::numbers::pi_v<float> / 180.f; }

} // namespace

TEST_CASE("byeokjegwan data matches the scenario file") {
    const GameData data = loadGameData(sourceRoot() / "data", "byeokjegwan.json");
    CHECK(data.defs.types.size() == 8);
    CHECK(data.defs.types[0].id == "jiading");
    CHECK(data.defs.types[2].id == "lirusong");
    CHECK(data.defs.types[3].id == "teppo");

    const UnitType &jiading = typeOf(data.defs, "jiading");
    CHECK(jiading.side == Side::Ming);
    CHECK(jiading.cls == UnitClass::Cavalry);
    CHECK(jiading.men == doctest::Approx(400.f));
    CHECK(jiading.walk == doctest::Approx(4.25f));
    CHECK(jiading.run == doctest::Approx(8.75f));
    CHECK(jiading.frontage == doctest::Approx(60.f));
    CHECK(jiading.depth == doctest::Approx(24.f));
    CHECK(jiading.threeEyedGun);
    CHECK(jiading.elite);
    CHECK_FALSE(jiading.general);

    const UnitType &teppo = typeOf(data.defs, "teppo");
    CHECK(teppo.cls == UnitClass::Infantry);
    CHECK(teppo.ai == AiRole::Gunner);
    CHECK(teppo.frontage == doctest::Approx(66.f));
    CHECK(teppo.depth == doctest::Approx(22.f));
    CHECK(teppo.range == doctest::Approx(175.f));
    CHECK(teppo.reload == doctest::Approx(48.f));
    CHECK(teppo.melee == doctest::Approx(0.55f));

    const UnitType &yari = typeOf(data.defs, "yari");
    CHECK(yari.pike);
    CHECK(yari.defense == doctest::Approx(1.3f));
    CHECK(typeOf(data.defs, "samurai").momentum);
    CHECK(typeOf(data.defs, "samurai").run == doctest::Approx(2.25f));
    CHECK(typeOf(data.defs, "tachibana").momentumBoost);
    CHECK(typeOf(data.defs, "tachibana").aura == doctest::Approx(150.f));
    CHECK(typeOf(data.defs, "lirusong").general);
    CHECK(typeOf(data.defs, "lirusong").aura == doctest::Approx(170.f));
    CHECK(typeOf(data.defs, "kobayakawa").run == doctest::Approx(0.f));
    CHECK(typeOf(data.defs, "kobayakawa").aura == doctest::Approx(240.f));
    CHECK(typeOf(data.defs, "kobayakawa").ai == AiRole::MainGeneral);

    const ScenarioDef &scenario = data.scenario;
    CHECK(scenario.id == "byeokjegwan");
    CHECK(scenario.nameKey == "scn.byeokjegwan");
    CHECK(scenario.startClock == "07:00");
    CHECK(scenario.map.width == doctest::Approx(880.f));
    CHECK(scenario.map.height == doctest::Approx(1100.f));
    CHECK(scenario.map.paddies.size() == 5);
    CHECK(scenario.map.hills.size() == 9);
    CHECK(scenario.map.hills.back().cx == doctest::Approx(520.f));
    CHECK(scenario.map.hills.back().cy == doctest::Approx(985.f));
    CHECK(scenario.map.road.halfWidth == doctest::Approx(14.f));
    CHECK(scenario.map.road.points.size() == 5);
    CHECK(scenario.map.postStation.x == doctest::Approx(470.f));
    CHECK(scenario.map.postStation.y == doctest::Approx(122.f));
    CHECK(scenario.map.labels.size() == 8);
    CHECK(scenario.map.labels[0].align == TextAlign::Left);
    CHECK(scenario.map.labels[4].faint);
    CHECK(scenario.commander == "li_rusong");
    CHECK(scenario.exit.rect.x == doctest::Approx(360.f));
    CHECK(scenario.exit.rect.h == doctest::Approx(48.f));
    CHECK(scenario.exit.followRadius == doctest::Approx(260.f));
    CHECK(scenario.exit.retreatYOpen == doctest::Approx(20.f));
    CHECK(scenario.exit.retreatYClosed == doctest::Approx(60.f));

    REQUIRE(scenario.deployment.size() == 11);
    CHECK(scenario.deployment[0].id == "li_rusong");
    const std::optional<std::uint16_t> li = data.defs.indexOf("lirusong");
    REQUIRE(li.has_value());
    CHECK(scenario.deployment[0].type == *li);
    CHECK(scenario.deployment[0].pos.x == doctest::Approx(440.f));
    CHECK(scenario.deployment[0].pos.y == doctest::Approx(250.f));
    CHECK(scenario.deployment[0].facing == doctest::Approx(radians(90.f)));
    CHECK_FALSE(scenario.deployment[0].vanguard);
    CHECK(scenario.deployment[6].id == "van_yari");
    CHECK(scenario.deployment[6].vanguard);
    CHECK(scenario.deployment[6].facing == doctest::Approx(radians(-90.f)));
    CHECK(scenario.deployment[10].id == "tachibana");

    REQUIRE(scenario.groups.size() == 3);
    CHECK(scenario.groups[0].id == "jp_main");
    CHECK(scenario.groups[1].id == "jp_wings");
    CHECK(scenario.groups[2].id == "ming_yang");
    REQUIRE(scenario.groups[0].units.size() == 6);
    REQUIRE(scenario.groups[1].units.size() == 2);
    REQUIRE(scenario.groups[2].units.size() == 2);
    CHECK(scenario.groups[0].units[0].id == "kobayakawa");
    CHECK(scenario.groups[0].units[0].pos.y == doctest::Approx(1140.f));
    CHECK(scenario.groups[0].units[0].rally.y == doctest::Approx(975.f));
    CHECK(scenario.groups[0].units[0].facing == doctest::Approx(radians(-90.f)));
    CHECK(scenario.groups[0].units[0].rallyFacing == doctest::Approx(radians(-90.f)));
    CHECK(scenario.groups[0].units[1].id == "main_teppo_left");
    CHECK(scenario.groups[0].units[5].id == "main_samurai");
    CHECK(scenario.groups[1].units[0].id == "wing_samurai_left");
    CHECK(scenario.groups[1].units[0].pos.x == doctest::Approx(-50.f));
    CHECK(scenario.groups[1].units[0].facing == doctest::Approx(radians(0.f)));
    CHECK(scenario.groups[1].units[1].facing == doctest::Approx(radians(180.f)));
    CHECK(scenario.groups[2].units[0].id == "yang_left");
    CHECK(scenario.groups[2].units[0].facing == doctest::Approx(radians(90.f)));
    CHECK(scenario.groups[2].units[1].id == "yang_right");

    CHECK(scenario.flow.enabled);
    CHECK(scenario.flow.scoutWarning.atSec == doctest::Approx(1280.f));
    CHECK(scenario.flow.scoutWarning.earlyAtSec == doctest::Approx(640.f));
    CHECK(scenario.flow.scoutWarning.earlyVanguardBroken == 3);
    CHECK(scenario.flow.scoutWarning.leadSec == doctest::Approx(160.f));
    CHECK(scenario.flow.phase2.spawnGroup == "jp_main");
    CHECK(scenario.flow.phase2.openExit);
    CHECK(scenario.flow.phase3.spawnGroup == "jp_wings");
    CHECK(scenario.flow.phase3.afterPhase2Sec == doctest::Approx(720.f));
    CHECK(scenario.flow.phase3.grandAssault.general == "kobayakawa");
    CHECK(scenario.flow.phase3.grandAssault.moraleAdd == doctest::Approx(12.f));
    CHECK(scenario.flow.phase3.grandAssault.capOverType == doctest::Approx(10.f));
    REQUIRE(scenario.flow.reinforcements.size() == 1);
    CHECK(scenario.flow.reinforcements[0].id == "yang_yuan");
    CHECK(scenario.flow.reinforcements[0].spawnGroup == "ming_yang");
    CHECK(scenario.flow.reinforcements[0].afterPhase3Sec == doctest::Approx(200.f));
    CHECK(scenario.flow.reinforcements[0].danger.enemyWithin == doctest::Approx(220.f));
    CHECK(scenario.flow.reinforcements[0].danger.menBelow == doctest::Approx(0.7f));
    CHECK(scenario.ai.doctrine == AiDoctrine::Terrain);
    CHECK(scenario.ai.vanguardHoldSec == doctest::Approx(360.f));
    CHECK(scenario.ai.vanguardTriggerDist == doctest::Approx(200.f));
    CHECK(scenario.result.decisiveRate == doctest::Approx(0.6f));
    CHECK(scenario.result.decisiveEnemyBroken == 5);
    CHECK(scenario.result.minorRate == doctest::Approx(0.35f));

    CHECK(data.config.timeScale == doctest::Approx(4.f));
    CHECK(data.config.playerSpeeds.size() == 4);
    CHECK(data.config.defaultSpeed == doctest::Approx(1.f));
    CHECK(data.config.maxTicksPerFrame == 8);
    CHECK(data.config.language == "zh-Hant");
    CHECK_FALSE(data.config.reducedMotion);
    CHECK(data.config.sound);
    CHECK_FALSE(data.zhHant.text("ui.start").empty());
    CHECK(data.zhHant.text("ui.start") != "ui.start");
    CHECK(data.zhHant.text("ui.tip.4").find("48") != std::string::npos);
    CHECK_FALSE(data.zhHant.text("num.liang").empty());
    CHECK(data.zhHant.text("num.liang") != "num.liang");
}

TEST_CASE("duel_flat omits flow and keeps a flat map") {
    const StringTable zh = loadStrings(sourceRoot() / "data/strings/zh-Hant.json");
    const GameDefs defs = loadUnits(sourceRoot() / "data/units.json", &zh);
    const ScenarioDef scenario = loadScenario(sourceRoot() / "tests/data/scenarios/duel_flat.json", defs, zh);
    CHECK_FALSE(scenario.flow.enabled);
    CHECK(scenario.map.width == doctest::Approx(880.f));
    CHECK(scenario.map.height == doctest::Approx(1100.f));
    CHECK(scenario.map.paddies.empty());
    CHECK(scenario.map.hills.empty());
    CHECK(scenario.map.road.points.empty());
    REQUIRE(scenario.deployment.size() == 1);
    CHECK(scenario.deployment[0].id == "li_rusong");
    CHECK(scenario.deployment[0].pos.x == doctest::Approx(100.f));
    CHECK(scenario.deployment[0].pos.y == doctest::Approx(60.f));
    CHECK(scenario.deployment[0].facing == doctest::Approx(radians(90.f)));
    CHECK(scenario.groups.empty());
    CHECK(scenario.commander == "li_rusong");
}

TEST_CASE("missing string keys fall back to zh-Hant and then the key") {
    // The shipped tables are complete, so a partial fixture stands in for an unfinished translation.
    const StringTable zh = loadStrings(sourceRoot() / "data/strings/zh-Hant.json");
    StringTable en = loadStrings(sourceRoot() / "tests/data/strings/partial.json", &zh);
    CHECK(en.text("ui.start") == zh.text("ui.start"));
    REQUIRE_FALSE(en.warnings.empty());
    CHECK(en.warnings[0].find("ui.start") != std::string::npos);
    CHECK(en.warnings[0].find("zh-Hant") != std::string::npos);
    CHECK(en.text("no.such.key") == "no.such.key");
    CHECK_FALSE(zh.text("game.title").empty());
    CHECK(zh.text("game.title") != "game.title");
}

TEST_CASE("unit files report each validation rule") {
    expect(unitsError("missing_field.json"), "missing_field.json:/units/jiading/men: missing field men");
    expect(unitsError("wrong_type.json"), "wrong_type.json:/units/jiading/men: expected a number");
    expect(unitsError("unknown_field.json"), "unknown_field.json:/units/jiading: unknown field extra");
    expect(unitsError("schema.json"), "schema.json:/schema: schema must be 1 (got 2)");
    expect(unitsError("bad_side.json"), "bad_side.json:/units/jiading/side: unknown value nope");
    expect(unitsError("men.json"), "men.json:/units/jiading/men: must be greater than 0 (got 0)");
    expect(unitsError("walk.json"), "walk.json:/units/jiading/walk: must be greater than 0 (got 0)");
    expect(unitsError("run.json"), "run.json:/units/jiading/run: must be 0 or at least walk (got 1)");
    expect(unitsError("ammo_missing.json"), "ammo_missing.json:/units/jiading/ammo: missing field ammo");
    expect(unitsError("ammo_zero.json"), "ammo_zero.json:/units/jiading/ammo: must be greater than 0 (got 0)");
    expect(unitsError("ammo_no_gun.json"),
           "ammo_no_gun.json:/units/jiading/ammo: only a unit with three_eyed_gun can have ammo");
    expect(unitsError("turn.json"), "turn.json:/units/jiading/turn: must be greater than 0 (got 0)");
    expect(unitsError("impact.json"), "impact.json:/units/jiading/impact: must be greater than or equal to 0 (got -1)");
    expect(unitsError("melee.json"), "melee.json:/units/jiading/melee: must be greater than 0 (got 0)");
    expect(unitsError("defense.json"), "defense.json:/units/jiading/defense: must be greater than 0 (got 0)");
    expect(unitsError("armor.json"), "armor.json:/units/jiading/armor: must be greater than 0 (got 0)");
    expect(unitsError("morale_low.json"), "morale_low.json:/units/jiading/morale: must be greater than 0 (got 0)");
    expect(unitsError("morale_high.json"),
           "morale_high.json:/units/jiading/morale: must be less than or equal to 100 (got 101)");
    expect(unitsError("frontage.json"), "frontage.json:/units/jiading/frontage: must be greater than 0 (got 0)");
    expect(unitsError("depth.json"), "depth.json:/units/jiading/depth: must be greater than 0 (got 0)");
    expect(unitsError("range_only.json"), "range_only.json:/units/jiading: range and reload must both be set");
    expect(unitsError("range_zero.json"), "range_zero.json:/units/jiading/range: must be greater than 0 (got 0)");
    expect(unitsError("general_no_aura.json"), "general_no_aura.json:/units/jiading: a general must have aura");
    expect(unitsError("aura_without_general.json"),
           "aura_without_general.json:/units/jiading/aura: only a general can have aura");
    expect(unitsError("bad_trait.json"), "bad_trait.json:/units/jiading/traits/0: unknown trait nope");
}

TEST_CASE("scenario files report each validation rule") {
    expect(scenarioError("unknown_type.json"), "unknown_type.json:/deployment/0/type: unknown unit type (got nope)");
    expect(scenarioError("duplicate_id.json"), "duplicate_id.json:/deployment/1/id: duplicate unit id (got li_rusong)");
    expect(scenarioError("commander.json"),
           "commander.json:/commander: must name a Ming general in the opening deployment (got teppo)");
    expect(scenarioError("general_ref.json"),
           "general_ref.json:/flow/phase3/grand_assault/general: must name a unit in the group (got nobody)");
    expect(scenarioError("spawn_group.json"), "spawn_group.json:/flow/phase2/spawn_group: unknown group (got missing)");
    expect(scenarioError("outside_map.json"),
           "outside_map.json:/deployment/0/pos: a deployed unit must start inside the map");
    expect(scenarioError("spawn_far.json"),
           "spawn_far.json:/groups/jp_main/units/0/spawn: spawn is more than 90 m outside the map");
    expect(scenarioError("missing_string.json"),
           "missing_string.json:/deployment/0/label_key: string table is missing key unit.nope");
    expect(scenarioError("opening_zoom.json"),
           "opening_zoom.json:/opening_view/zoom: must be between 1 and 12 (got 13)");
    expect(scenarioError("opening_focus.json"), "opening_focus.json:/opening_view/focus: must be inside the map");
    expect(scenarioError("opening_field.json"), "opening_field.json:/opening_view");
    CHECK_MESSAGE(scenarioError("opening_field.json").find("tilt") != std::string::npos,
                  scenarioError("opening_field.json"));
}

TEST_CASE("opening_view is optional presentation data") {
    const GameData byeok = loadGameData(sourceRoot() / "data", "byeokjegwan.json");
    REQUIRE(byeok.openingView.has_value());
    CHECK(byeok.openingView->zoom == doctest::Approx(2.2f));
    CHECK(byeok.openingView->focus.x == doctest::Approx(440.f));
    CHECK(byeok.openingView->focus.y == doctest::Approx(475.f));

    const StringTable zh = loadStrings(sourceRoot() / "data/strings/zh-Hant.json");
    const GameDefs defs = loadUnits(sourceRoot() / "data/units.json", &zh);
    // A scenario without opening_view leaves it empty, so the app fits the player's units instead.
    std::optional<OpeningView> view = OpeningView{};
    loadScenario(sourceRoot() / "tests/data/scenarios/duel_flat.json", defs, zh, &view);
    CHECK_FALSE(view.has_value());
}

TEST_CASE("difficulty levels load, and normal must be there and change nothing") {
    const GameData data = loadGameData(sourceRoot() / "data", "byeokjegwan.json");
    REQUIRE(data.scenario.difficulties.size() == 3);
    CHECK(data.scenario.difficulties[0].id == "easy");
    CHECK(data.scenario.difficulties[1].id == kNormalDifficulty);
    CHECK(data.scenario.difficulties[2].id == "hard");
    expect(scenarioError("difficulty_normal.json"), "difficulty_normal.json:/difficulties/0/enemy_morale");
    expect(scenarioError("difficulty_missing.json"), "difficulty_missing.json:/difficulties: needs a level");
    expect(scenarioError("difficulty_field.json"), "difficulty_field.json:/difficulties/1");
}

TEST_CASE("a difficulty changes only the Japanese morale and the vanguard's patience") {
    const GameData data = loadGameData(sourceRoot() / "data", "byeokjegwan.json");
    GameDefs defs = data.defs;
    ScenarioDef scenario = data.scenario;
    DifficultyDef level;
    level.enemyMorale = 8.f;
    level.vanguardDelaySec = -100000.f;
    applyDifficulty(defs, scenario, level);
    CHECK(scenario.ai.vanguardHoldSec == 0.f);
    CHECK(scenario.result.decisiveRate == data.scenario.result.decisiveRate);
    CHECK(scenario.result.decisiveEnemyBroken == data.scenario.result.decisiveEnemyBroken);
    for (std::size_t i = 0; i < defs.types.size(); ++i) {
        const float before = data.defs.types[i].morale;
        const bool japanese = defs.types[i].side == Side::Jp;
        CHECK(defs.types[i].morale == (japanese ? std::min(100.f, before + 8.f) : before));
        CHECK(defs.types[i].men == data.defs.types[i].men);
    }
}

TEST_CASE("the breakout battle loads with its ridges, fog, and four acts") {
    const GameData data = loadGameData(sourceRoot() / "data", "breakout.json");
    const ScenarioDef &scenario = data.scenario;
    CHECK(scenario.map.ridges.size() == 8);
    CHECK(scenario.fog.sight > 0.f);
    CHECK_FALSE(scenario.flow.enabled);
    REQUIRE(scenario.breakout.enabled);
    CHECK(scenario.breakout.ambush.front().duty == AiDuty::Block);
    CHECK(scenario.breakout.refill.types.size() == 5);
    CHECK(scenario.breakout.relief.spawnGroup == "ming_yang");
}

TEST_CASE("the breakout, fog, and ridges report their mistakes") {
    std::ifstream file(sourceRoot() / "data/scenarios/breakout.json");
    const std::string good{std::istreambuf_iterator<char>(file), {}};
    const StringTable zh = loadStrings(sourceRoot() / "data/strings/zh-Hant.json");
    const GameDefs defs = loadUnits(sourceRoot() / "data/units.json", &zh);
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "tieqi_breakout_test.json";
    const auto error = [&](const std::string &from, const std::string &to) {
        const std::size_t at = good.find(from);
        REQUIRE(at != std::string::npos);
        std::string bad = good;
        bad.replace(at, from.size(), to);
        std::ofstream(path) << bad;
        std::string message;
        try {
            loadScenario(path, defs, zh);
        } catch (const DataError &caught) {
            message = caught.what();
        }
        std::filesystem::remove(path);
        return message;
    };
    CHECK(error("\"id\": \"breakout\"", "\"id\": \"breakout\"").empty());
    expect(error("\"sight\": 460", "\"sight\": 0"), "/fog/sight");
    expect(error("\"half_width\": 62", "\"half_width\": 0"), "/map/ridges/0");
    expect(error("\"duty\": \"block\"", "\"duty\": \"sleep\""), "/breakout/ambush/0/duty");
    expect(error("\"spawn_group\": \"jp_left\"", "\"spawn_group\": \"nobody\""), "/breakout/ambush/1/spawn_group");
    expect(error("\"spawn_group\": \"jp_left\"", "\"spawn_group\": \"ming_yang\""), "wrong side");
    expect(error("\"every_sec\": 72", "\"every_sec\": 0"), "/breakout/refill/every_sec");
    expect(error("[430,2140],", "[430,9140],"), "/breakout/refill/spots/0");
    expect(error("\"samurai\", \"yari\", \"teppo\"]", "\"samurai\", \"yari\", \"liaodong\"]"),
           "/breakout/refill/types/4");
    expect(error("\"keep\": 0.5", "\"keep\": 1.5"), "/breakout/relief/keep");
    expect(error("\"hold_after_sec\": 240", "\"hold_afer_sec\": 240"), "/breakout");
}
