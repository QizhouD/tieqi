// B3: what the player is shown of companies the Ming cannot see, and how the breakout tells its story.
#include "app/Fog.h"
#include "../BattleAccess.h"
#include "app/Report.h"
#include "data/Load.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <vector>

using namespace tq;
using testing::BattleAccess;

namespace {

GameData load(const char *file) { return loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", file); }

Battle makeBattle(const GameData &data) {
    BattleOptions options;
    options.aiEnabled = false;
    return Battle(data.defs, data.scenario, 1, options);
}

} // namespace

TEST_CASE("events between unseen companies stay unknown") {
    const GameData data = load("breakout.json");
    Battle battle = makeBattle(data);
    const UnitId foe = *battle.sceneUnit("tachibana");
    const UnitId own = *battle.sceneUnit("li_rusong");
    BattleAccess::unit(battle, foe).seen = false;

    Event alone;
    alone.type = Event::Type::Broken;
    alone.a = foe;
    Event met = alone;
    met.b = own;
    Event general;
    general.type = Event::Type::PhaseChanged;
    CHECK(shownEvents(battle, std::vector<Event>{alone, met, general}).size() == 2);
    BattleAccess::unit(battle, foe).seen = true;
    CHECK(shownEvents(battle, std::vector<Event>{alone, met, general}).size() == 3);
    CHECK(shown(battle.unit(own)));
}

TEST_CASE("mist lies over what the Ming cannot see, and only in a battle with fog") {
    const GameData data = load("breakout.json");
    Battle battle = makeBattle(data);
    FogView fog;
    for (int i = 0; i < 60; ++i) {
        fog.update(battle, 0.1f);
    }
    CHECK(fog.at(battle.unit(*battle.sceneUnit("li_rusong")).pos) < 0.1f);
    CHECK(fog.at({1200.f, 3400.f}) > 0.9f);

    const GameData open = load("byeokjegwan.json");
    const Battle old = makeBattle(open);
    fog.update(old, 0.1f);
    CHECK(fog.at({400.f, 900.f}) == 0.f);
}

TEST_CASE("the breakout tells its own story in every act") {
    const GameData data = load("breakout.json");
    Battle battle = makeBattle(data);
    battle.step();
    const StringTable &zh = data.zhHant;
    Journal journal;
    std::vector<std::string> titles;
    for (int act = 1; act <= 4; ++act) {
        Event event;
        event.type = Event::Type::PhaseChanged;
        event.value = static_cast<float>(act);
        journal.append(battle, zh, std::vector<Event>{event});
        titles.push_back(journal.banner().title);
        CHECK(journal.objectiveKey().rfind("breakout.obj.phase", 0) == 0);
        CHECK(zh.text(journal.objectiveKey()) != journal.objectiveKey());
        CHECK_FALSE(phaseName(zh, data.scenario, act).empty());
    }
    // The battle here was never lured into the basin, so the second act has its other name.
    CHECK(titles[1] == zh.text("breakout.banner.phase2_early"));
    CHECK(titles[3] == zh.text("breakout.banner.phase4"));
    CHECK(gradeHint(zh, data.scenario).find("55") != std::string::npos);
}
