#include "../../tools/headless/Run.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

using namespace tq;

namespace {

std::filesystem::path sourceRoot() { return TQ_SOURCE_DIR; }

float percentile(std::vector<float> values, double portion) {
    std::sort(values.begin(), values.end());
    if (values.empty()) {
        return 0.f;
    }
    const std::size_t index = std::min(
        values.size() - 1, static_cast<std::size_t>(std::ceil(portion * static_cast<double>(values.size()))) - 1);
    return values[index];
}

bool phase2Allowed(const RunResult &result) {
    if (!result.phase2Tick) {
        return true;
    }
    if (!result.warnTick) {
        return false;
    }
    const int phase2 = static_cast<int>(*result.phase2Tick);
    const int warn = static_cast<int>(*result.warnTick);
    return std::abs(phase2 - (warn + 200)) <= 2 && phase2 >= 1000 && phase2 <= 1800;
}

bool isWin(const RunResult &result) {
    return result.grade == "decisive" || result.grade == "minor" || result.grade == "pyrrhic";
}

int countWins(const std::vector<RunResult> &results) {
    int wins = 0;
    for (const RunResult &result : results) {
        wins += isWin(result) ? 1 : 0;
    }
    return wins;
}

int countCommanderKilled(const std::vector<RunResult> &results) {
    int killed = 0;
    for (const RunResult &result : results) {
        killed += result.endKind == "commander_killed" ? 1 : 0;
    }
    return killed;
}

std::vector<float> column(const std::vector<RunResult> &results, auto pick) {
    std::vector<float> values;
    values.reserve(results.size());
    for (const RunResult &result : results) {
        values.push_back(static_cast<float>(pick(result)));
    }
    return values;
}

std::vector<float> presentTicks(const std::vector<RunResult> &results, auto pick) {
    std::vector<float> values;
    for (const RunResult &result : results) {
        if (const auto tick = pick(result)) {
            values.push_back(static_cast<float>(*tick));
        }
    }
    return values;
}

} // namespace

// The refinement cards (T1 to T4) left the prototype's numbers behind on 2026-12-23. These bands were recorded then,
// with the pursuing AI the prototype had; the prototype's own numbers are in docs/DEVELOPMENT.md.
TEST_CASE("slow full-battle baseline stays inside the published bands") {
    GameData data = loadGameData(sourceRoot() / "data", "byeokjegwan.json");
    // The shipped doctrine has its own bands below.
    data.scenario.ai.doctrine = AiDoctrine::Pursue;
    std::vector<RunResult> passive;
    std::vector<RunResult> scripted;
    passive.reserve(100);
    scripted.reserve(100);
    for (std::uint64_t seed = 1; seed <= 100; ++seed) {
        RunRequest request;
        request.seed = seed;
        request.policy = PolicyKind::Passive;
        passive.push_back(runBattle(data, request));
        request.policy = PolicyKind::Scripted;
        scripted.push_back(runBattle(data, request));
    }

    for (const RunResult &result : passive) {
        INFO("passive seed end " << result.endKind << " tick " << result.endTick);
        CHECK(phase2Allowed(result));
    }
    for (const RunResult &result : scripted) {
        INFO("scripted seed end " << result.endKind << " tick " << result.endTick);
        CHECK(phase2Allowed(result));
    }

    CHECK(std::abs(countWins(passive) - 2) <= 15);
    CHECK(std::abs(countCommanderKilled(passive) - 98) <= 15);
    CHECK(std::abs(countWins(scripted) - 68) <= 15);
    CHECK(std::abs(countCommanderKilled(scripted) - 32) <= 15);

    const float passiveEnd = percentile(column(passive, [](const RunResult &result) { return result.endTick; }), 0.5);
    const float scriptedEnd = percentile(column(scripted, [](const RunResult &result) { return result.endTick; }), 0.5);
    INFO("end median passive " << passiveEnd << " scripted " << scriptedEnd);
    CHECK(passiveEnd >= 1575.f);
    CHECK(passiveEnd <= 1765.f);
    CHECK(scriptedEnd >= 2000.f);
    CHECK(scriptedEnd <= 2560.f);

    const float passiveBroken =
        percentile(column(passive, [](const RunResult &result) { return result.jpBroken; }), 0.5);
    const float scriptedBroken =
        percentile(column(scripted, [](const RunResult &result) { return result.jpBroken; }), 0.5);
    INFO("jp broken median passive " << passiveBroken << " scripted " << scriptedBroken);
    CHECK(passiveBroken >= 0.f);
    CHECK(passiveBroken <= 1.f);
    CHECK(scriptedBroken >= 2.f);
    CHECK(scriptedBroken <= 3.f);

    const float passiveImpacts =
        percentile(column(passive, [](const RunResult &result) { return result.impacts; }), 0.5);
    const float scriptedImpacts =
        percentile(column(scripted, [](const RunResult &result) { return result.impacts; }), 0.5);
    INFO("impact median passive " << passiveImpacts << " scripted " << scriptedImpacts);
    CHECK(passiveImpacts >= 4.f);
    CHECK(passiveImpacts <= 6.f);
    CHECK(scriptedImpacts >= 9.f);
    CHECK(scriptedImpacts <= 13.f);

    const std::vector<float> passiveYang =
        presentTicks(passive, [](const RunResult &result) { return result.reinforceTick; });
    const std::vector<float> scriptedYang =
        presentTicks(scripted, [](const RunResult &result) { return result.reinforceTick; });
    const float passiveYangMedian = percentile(passiveYang, 0.5);
    const float scriptedYangMedian = percentile(scriptedYang, 0.5);
    INFO("yang median passive " << passiveYangMedian << " scripted " << scriptedYangMedian);
    // The prototype passive median is 2003. The port's 2000 is 3 ticks early from 0.1 accumulation; up to 4 ticks early
    // is allowed.
    CHECK(passiveYangMedian >= 2003.f - 4.f);
    CHECK(passiveYangMedian <= 2003.f);
    CHECK(scriptedYangMedian >= 1663.f);
    CHECK(scriptedYangMedian <= 2003.f);

    const float scriptedSaved =
        percentile(column(scripted, [](const RunResult &result) { return result.savedRate; }), 0.5);
    INFO("scripted saved-rate median " << scriptedSaved);
    CHECK(scriptedSaved >= 0.04234489933961343);
    CHECK(scriptedSaved <= 0.4384374131301025);
}

TEST_CASE("slow terrain doctrine baseline: it costs the player more, and waiting is no free win") {
    GameData data = loadGameData(sourceRoot() / "data", "byeokjegwan.json");
    REQUIRE(data.scenario.ai.doctrine == AiDoctrine::Terrain);
    const auto battles = [&](PolicyKind policy, AiDoctrine doctrine) {
        data.scenario.ai.doctrine = doctrine;
        std::vector<RunResult> results;
        results.reserve(100);
        for (std::uint64_t seed = 1; seed <= 100; ++seed) {
            RunRequest request;
            request.seed = seed;
            request.policy = policy;
            results.push_back(runBattle(data, request));
            CHECK_FALSE(results.back().timeout);
            CHECK(results.back().finite);
        }
        return results;
    };
    const auto jpLost = [](const std::vector<RunResult> &results) {
        return percentile(column(results, [](const RunResult &result) { return result.jpLost; }), 0.5);
    };
    const auto savedRate = [](const std::vector<RunResult> &results) {
        return percentile(column(results, [](const RunResult &result) { return result.savedRate; }), 0.5);
    };
    const std::vector<RunResult> scripted = battles(PolicyKind::Scripted, AiDoctrine::Terrain);
    const std::vector<RunResult> raid = battles(PolicyKind::Raid, AiDoctrine::Terrain);
    const std::vector<RunResult> wait = battles(PolicyKind::Wait, AiDoctrine::Terrain);
    CHECK(jpLost(scripted) < jpLost(battles(PolicyKind::Scripted, AiDoctrine::Pursue)));
    // A raider now leaves with fewer of its own, for the same number of attacks.
    CHECK(savedRate(raid) < savedRate(battles(PolicyKind::Raid, AiDoctrine::Pursue)));

    // Recorded on 2026-12-23 with cards T1 to T4: 51 wins and 49 commanders fallen.
    CHECK(std::abs(countWins(scripted) - 51) <= 15);
    CHECK(std::abs(countCommanderKilled(scripted) - 49) <= 15);
    // Sitting still until the road opens must cost the player: under a third of the army gets away.
    CHECK(savedRate(wait) < 0.35f);
}

TEST_CASE("slow difficulty baseline: every grade can be reached, and each level is harder than the last") {
    const GameData data = loadGameData(sourceRoot() / "data", "byeokjegwan.json");
    const auto battles = [&](PolicyKind policy, const char *difficulty) {
        std::vector<RunResult> results;
        for (std::uint64_t seed = 1; seed <= 100; ++seed) {
            RunRequest request;
            request.seed = seed;
            request.policy = policy;
            request.difficulty = difficulty;
            results.push_back(runBattle(data, request));
            CHECK_FALSE(results.back().timeout);
        }
        return results;
    };
    const auto count = [](const std::vector<RunResult> &results, const char *grade) {
        return std::count_if(results.begin(), results.end(),
                             [&](const RunResult &result) { return result.grade == grade; });
    };
    const std::vector<RunResult> easy = battles(PolicyKind::Skirmish, "easy");
    const std::vector<RunResult> normal = battles(PolicyKind::Skirmish, "normal");
    const std::vector<RunResult> hard = battles(PolicyKind::Skirmish, "hard");
    for (const char *grade : {"decisive", "minor", "pyrrhic", "defeat"}) {
        CAPTURE(grade);
        CHECK(count(normal, grade) > 0);
    }
    CHECK(count(easy, "decisive") > count(normal, "decisive"));
    CHECK(count(normal, "decisive") > count(hard, "decisive"));
    CHECK(count(hard, "decisive") > 0);
    CHECK(countWins(battles(PolicyKind::Scripted, "easy")) > countWins(battles(PolicyKind::Scripted, "normal")));
    CHECK(countWins(battles(PolicyKind::Scripted, "normal")) > countWins(battles(PolicyKind::Scripted, "hard")));
}

TEST_CASE("slow breakout baseline: the ring takes its toll, each level more of it") {
    const GameData data = loadGameData(sourceRoot() / "data", "breakout.json");
    const auto battles = [&](PolicyKind policy, const char *difficulty) {
        std::vector<RunResult> results;
        for (std::uint64_t seed = 1; seed <= 40; ++seed) {
            RunRequest request;
            request.seed = seed;
            request.policy = policy;
            request.difficulty = difficulty;
            results.push_back(runBattle(data, request));
            CHECK_FALSE(results.back().timeout);
            CHECK(results.back().finite);
        }
        return results;
    };
    const auto savedRate = [](const std::vector<RunResult> &results) {
        return percentile(column(results, [](const RunResult &result) { return result.savedRate; }), 0.5);
    };
    const float easy = savedRate(battles(PolicyKind::Breakout, "easy"));
    const float hard = savedRate(battles(PolicyKind::Breakout, "hard"));
    const std::vector<RunResult> normal = battles(PolicyKind::Breakout, "normal");
    CHECK(easy > savedRate(normal));
    CHECK(savedRate(normal) > hard);
    CHECK(hard > 0.05f);
    // Recorded on 2026-12-23: 0.55 of the army comes home, in half the battles with the best grade.
    CHECK(std::fabs(savedRate(normal) - 0.55f) < 0.12f);
    CHECK(countWins(normal) >= 35);
    // Holding out for the relief has to be worth it.
    const std::vector<RunResult> dash = battles(PolicyKind::Dash, "normal");
    CHECK(savedRate(normal) > savedRate(dash) + 0.05f);
    const auto decisive = [](const std::vector<RunResult> &results) {
        return std::count_if(results.begin(), results.end(),
                             [](const RunResult &result) { return result.grade == "decisive"; });
    };
    CHECK(decisive(normal) > decisive(dash));
}
