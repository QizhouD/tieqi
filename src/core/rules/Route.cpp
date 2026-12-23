#include "core/rules/Route.h"

#include "core/rules/Constants.h"
#include "core/rules/Terrain.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <queue>
#include <utility>

namespace tq {
namespace {

float cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }

bool segmentsMeet(Vec2 a, Vec2 b, Vec2 c, Vec2 d) {
    const float one = cross(b - a, c - a);
    const float two = cross(b - a, d - a);
    const float three = cross(d - c, a - c);
    const float four = cross(d - c, b - c);
    return ((one > 0.f) != (two > 0.f)) && ((three > 0.f) != (four > 0.f));
}

float segmentGap(Vec2 a, Vec2 b, Vec2 c, Vec2 d) {
    if (segmentsMeet(a, b, c, d)) {
        return 0.f;
    }
    return std::min({distanceToSegment(a, c, d), distanceToSegment(b, c, d), distanceToSegment(c, a, b),
                     distanceToSegment(d, a, b)});
}

} // namespace

bool ridgeCrossed(const RidgeDef &ridge, Vec2 from, Vec2 to, float within) {
    for (std::size_t i = 0; i + 1 < ridge.points.size(); ++i) {
        if (segmentGap(from, to, ridge.points[i], ridge.points[i + 1]) < within) {
            return true;
        }
    }
    return false;
}

bool crossesSteep(const MapDef &map, Vec2 from, Vec2 to, float clear) {
    return std::any_of(map.ridges.begin(), map.ridges.end(),
                       [&](const RidgeDef &ridge) { return ridgeCrossed(ridge, from, to, ridge.halfWidth + clear); });
}

RouteMap::RouteMap(const MapDef &map) {
    if (map.ridges.empty()) {
        return;
    }
    cols_ = std::max(1, static_cast<int>(std::ceil(map.width / kRouteCell)));
    rows_ = std::max(1, static_cast<int>(std::ceil(map.height / kRouteCell)));
    steep_.resize(static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_));
    for (int cell = 0; cell < cols_ * rows_; ++cell) {
        const Vec2 centre = centreOf(cell);
        steep_[static_cast<std::size_t>(cell)] = crossesSteep(map, centre, centre, kRouteClear);
    }
}

int RouteMap::cellOf(Vec2 point) const {
    const int col = std::clamp(static_cast<int>(point.x / kRouteCell), 0, cols_ - 1);
    const int row = std::clamp(static_cast<int>(point.y / kRouteCell), 0, rows_ - 1);
    return row * cols_ + col;
}

Vec2 RouteMap::centreOf(int cell) const {
    return {(static_cast<float>(cell % cols_) + 0.5f) * kRouteCell,
            (static_cast<float>(cell / cols_) + 0.5f) * kRouteCell};
}

std::vector<Vec2> RouteMap::find(const MapDef &map, Vec2 from, Vec2 to) const {
    if (!needed()) {
        return {to};
    }
    const int start = cellOf(from);
    const int goal = cellOf(to);
    const std::size_t count = steep_.size();
    std::vector<float> cost(count, -1.f);
    std::vector<int> before(count, -1);
    // Cheapest first; equal costs go by cell number, so the way found never depends on the platform.
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    const Vec2 end = centreOf(goal);
    const auto left = [&](int cell) {
        const Vec2 delta = end - centreOf(cell);
        return std::sqrt(dot(delta, delta)) / kRouteCell;
    };
    cost[static_cast<std::size_t>(start)] = 0.f;
    open.push({left(start), start});
    std::vector<bool> closed(count, false);
    constexpr std::array<std::pair<int, int>, 8> kSteps{
        {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};
    while (!open.empty()) {
        const int cell = open.top().second;
        open.pop();
        if (closed[static_cast<std::size_t>(cell)]) {
            continue;
        }
        closed[static_cast<std::size_t>(cell)] = true;
        if (cell == goal) {
            break;
        }
        for (const auto &[dx, dy] : kSteps) {
            const int col = cell % cols_ + dx;
            const int row = cell / cols_ + dy;
            if (col < 0 || row < 0 || col >= cols_ || row >= rows_) {
                continue;
            }
            const int next = row * cols_ + col;
            const float length = dx != 0 && dy != 0 ? 1.41421356f : 1.f;
            const bool climb = steep_[static_cast<std::size_t>(cell)] || steep_[static_cast<std::size_t>(next)];
            const float total = cost[static_cast<std::size_t>(cell)] + length * (climb ? kRouteSteep : 1.f);
            float &known = cost[static_cast<std::size_t>(next)];
            if (known < 0.f || total < known) {
                known = total;
                before[static_cast<std::size_t>(next)] = cell;
                open.push({total + left(next), next});
            }
        }
    }
    std::vector<Vec2> way;
    for (int cell = goal; cell != start && cell >= 0; cell = before[static_cast<std::size_t>(cell)]) {
        way.push_back(cell == goal ? to : centreOf(cell));
    }
    std::reverse(way.begin(), way.end());
    if (way.empty()) {
        return {to};
    }
    // Pull the way tight: from each corner go to the farthest later point that can be reached straight.
    std::vector<Vec2> corners;
    Vec2 here = from;
    std::size_t at = 0;
    while (at < way.size()) {
        std::size_t reach = at;
        for (std::size_t probe = at + 1; probe < way.size(); ++probe) {
            if (!crossesSteep(map, here, way[probe], kRouteClear * 0.8f)) {
                reach = probe;
            }
        }
        corners.push_back(way[reach]);
        here = way[reach];
        at = reach + 1;
    }
    return corners;
}

} // namespace tq
