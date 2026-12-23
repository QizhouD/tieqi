#include "app/PerfReport.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using namespace tq;

TEST_CASE("perf: statistics of a run") {
    std::vector<float> samples;
    for (int i = 100; i >= 1; --i) {
        samples.push_back(static_cast<float>(i));
    }
    const PerfStats stats = perfStats(samples);
    CHECK(stats.frames == 100);
    CHECK(stats.mean == doctest::Approx(50.5));
    CHECK(stats.p95 == doctest::Approx(95.0));
    CHECK(stats.max == doctest::Approx(100.0));
    CHECK(stats.overBudget == 84);
}

TEST_CASE("perf: a run with no frames") {
    const PerfStats stats = perfStats({});
    CHECK(stats.frames == 0);
    CHECK(stats.overBudget == 0);
    CHECK(perfReport(stats, {}).find("graphics unknown") != std::string::npos);
}

TEST_CASE("perf: the report names the graphics card and says when there is none") {
    PerfSetting setting{"0.2.0", "NVIDIA GeForce RTX 3060/PCIe/SSE2, OpenGL 4.6", 1600, 1000, "byeokjegwan", "opening"};
    const PerfStats stats = perfStats({4.f, 20.f});
    CHECK(perfReport(stats, setting) == "perf mean 12.0 ms p95 20.0 ms max 20.0 ms\n"
                                        "frames 2, over 16.7 ms: 1\n"
                                        "graphics NVIDIA GeForce RTX 3060/PCIe/SSE2, OpenGL 4.6\n"
                                        "window 1600x1000, view opening, byeokjegwan, version 0.2.0\n");
    setting.graphics = "llvmpipe (LLVM 20.1.2, 256 bits)";
    CHECK(perfReport(stats, setting).find("[software, not a graphics card]") != std::string::npos);
    CHECK(softwareRenderer("GDI Generic"));
}
