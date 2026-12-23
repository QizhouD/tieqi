#include "app/BattleNumber.h"

#include "core/sim/Battle.h"
#include "data/Load.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <random>
#include <set>

using namespace tq;
using Key = sf::Keyboard::Key;

TEST_CASE("only an ordinary start draws a random battle number") {
    CHECK_FALSE(opensOnGivenNumber(LaunchOptions{}));
    LaunchOptions options;
    options.seedSet = true;
    CHECK(opensOnGivenNumber(options));
    options = {};
    options.replay = "battle.json";
    CHECK(opensOnGivenNumber(options));
    options = {};
    options.script = "shots.txt";
    CHECK(opensOnGivenNumber(options));
    options = {};
    options.film = "film.raw";
    CHECK(opensOnGivenNumber(options));
    options = {};
    options.perf = true;
    CHECK(opensOnGivenNumber(options));
    options = {};
    options.freezeAt = 0;
    CHECK(opensOnGivenNumber(options));
}

TEST_CASE("drawn battle numbers stay in range and never repeat the last one") {
    std::mt19937_64 generator(7);
    std::set<std::uint64_t> seen;
    std::uint64_t previous = 1;
    for (int n = 0; n < 1000; ++n) {
        const std::uint64_t number = drawBattleNumber(generator, previous);
        CHECK(number >= 1);
        CHECK(number <= kBattleNumberMax);
        CHECK(number != previous);
        seen.insert(number);
        previous = number;
    }
    CHECK(seen.size() > 990);

    // The same draw again, with its own result as the previous number, has to move on.
    std::mt19937_64 first(11);
    std::mt19937_64 second(11);
    const std::uint64_t drawn = drawBattleNumber(first, std::nullopt);
    CHECK(drawBattleNumber(second, drawn) != drawn);
}

TEST_CASE("typing a battle number") {
    NumberEntry entry;
    CHECK_FALSE(entry.active());
    entry.open();
    CHECK(entry.active());
    CHECK_FALSE(entry.value());
    CHECK(entry.type(Key::Num0));
    CHECK_FALSE(entry.value());
    CHECK(entry.type(Key::Num4));
    CHECK(entry.type(Key::Numpad2));
    CHECK(entry.value() == 42u);
    CHECK_FALSE(entry.type(Key::A));
    CHECK_FALSE(entry.type(Key::Enter));
    CHECK(entry.type(Key::Backspace));
    CHECK(entry.value() == 4u);
    for (int n = 0; n < 10; ++n) {
        CHECK(entry.type(Key::Num9));
    }
    CHECK(entry.digits().size() == kBattleNumberDigits);
    CHECK(*entry.value() <= kBattleNumberMax);
    entry.open();
    CHECK(entry.digits().empty());
    CHECK(entry.type(Key::Backspace));
    entry.close();
    CHECK_FALSE(entry.active());
}

TEST_CASE("a battle number replays the battle and another number does not") {
    const GameData data = loadGameData(std::filesystem::path(TQ_SOURCE_DIR) / "data", "byeokjegwan.json");
    Battle first(data.defs, data.scenario, 314159);
    Battle same(data.defs, data.scenario, 314159);
    Battle other(data.defs, data.scenario, 314160);
    bool differs = false;
    for (int n = 0; n < 1200; ++n) {
        first.step();
        same.step();
        other.step();
        REQUIRE(first.stateHash() == same.stateHash());
        differs = differs || first.stateHash() != other.stateHash();
    }
    CHECK(differs);
}
