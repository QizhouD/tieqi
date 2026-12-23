#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace tq {

// One frame at 60 frames a second, the budget of the Presentation spec.
inline constexpr float kFrameBudgetMs = 16.7f;

// The slowest frames are listed with their place in the run, to tell loading from a stutter in battle.
inline constexpr std::size_t kSlowestListed = 5;

struct SlowFrame {
    std::size_t index = 0;
    float atSec = 0.f;
    float ms = 0.f;
};

struct PerfStats {
    std::size_t frames = 0;
    double mean = 0.0;
    float p95 = 0.f;
    float max = 0.f;
    std::size_t overBudget = 0;
    // Over the budget only, slowest first.
    std::vector<SlowFrame> slowest;
};

// Where a run was measured. A frame time means nothing without the graphics card it was drawn on.
struct PerfSetting {
    std::string version;
    std::string graphics;
    unsigned width = 0;
    unsigned height = 0;
    std::string scenario;
    std::string view;
};

PerfStats perfStats(std::vector<float> samples);
// Renderers that draw on the processor: Mesa's rasterisers and the Windows fallback without a driver.
bool softwareRenderer(std::string_view graphics);
// The text --perf prints and saves. The first line keeps the form earlier cards recorded.
std::string perfReport(const PerfStats &stats, const PerfSetting &setting);

} // namespace tq
