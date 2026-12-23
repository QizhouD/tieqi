#include "app/PerfReport.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <numeric>
#include <sstream>

namespace tq {

PerfStats perfStats(std::vector<float> samples) {
    PerfStats stats;
    if (samples.empty()) {
        return stats;
    }
    double elapsedMs = 0.0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        if (samples[i] > kFrameBudgetMs) {
            stats.slowest.push_back({i + 1, static_cast<float>(elapsedMs / 1000.0), samples[i]});
        }
        elapsedMs += static_cast<double>(samples[i]);
    }
    std::stable_sort(stats.slowest.begin(), stats.slowest.end(),
                     [](const SlowFrame &left, const SlowFrame &right) { return left.ms > right.ms; });
    stats.slowest.resize(std::min(stats.slowest.size(), kSlowestListed));
    std::sort(samples.begin(), samples.end());
    const std::size_t count = samples.size();
    const auto rank = static_cast<std::size_t>(std::ceil(0.95 * static_cast<double>(count)));
    stats.frames = count;
    stats.mean = std::accumulate(samples.begin(), samples.end(), 0.0) / static_cast<double>(count);
    stats.p95 = samples[std::min(count - 1, rank == 0 ? 0 : rank - 1)];
    stats.max = samples.back();
    const auto over = std::upper_bound(samples.begin(), samples.end(), kFrameBudgetMs);
    stats.overBudget = static_cast<std::size_t>(samples.end() - over);
    return stats;
}

bool softwareRenderer(std::string_view graphics) {
    constexpr std::array<std::string_view, 5> kNames{"llvmpipe", "softpipe", "swrast", "SwiftShader", "GDI Generic"};
    return std::any_of(kNames.begin(), kNames.end(),
                       [&](std::string_view name) { return graphics.find(name) != std::string_view::npos; });
}

std::string perfReport(const PerfStats &stats, const PerfSetting &setting) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1);
    out << "perf mean " << stats.mean << " ms p95 " << stats.p95 << " ms max " << stats.max << " ms\n";
    out << "frames " << stats.frames << ", over " << kFrameBudgetMs << " ms: " << stats.overBudget << '\n';
    for (const SlowFrame &frame : stats.slowest) {
        out << "  frame " << frame.index << " at " << frame.atSec << " s: " << frame.ms << " ms\n";
    }
    out << "graphics " << (setting.graphics.empty() ? "unknown" : setting.graphics);
    if (softwareRenderer(setting.graphics)) {
        out << " [software, not a graphics card]";
    }
    out << "\nwindow " << setting.width << 'x' << setting.height << ", view " << setting.view << ", "
        << setting.scenario << ", version " << setting.version << '\n';
    return out.str();
}

} // namespace tq
