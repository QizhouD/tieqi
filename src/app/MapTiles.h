#pragma once

#include "app/Viewport.h"
#include "core/defs/MapDef.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace tq {

// How the painted map is stored (B1). A map the size of the first battlefield keeps 3 pixels a metre in one texture. A
// larger one is painted at 2 and cut into tiles, because the near view lays its own ground detail over it and one
// texture would pass what graphics cards accept.
inline constexpr float kMapPixelsPerMeter = 3.f;
inline constexpr float kLargeMapPixelsPerMeter = 2.f;
inline constexpr float kMapTilePixels = 4096.f;
// Place names are rasterised at this many pixels a metre and scaled to the map.
inline constexpr float kLabelPixelsPerMeter = 3.f;

inline bool largeMap(float mapW, float mapH) { return minZoom(mapW, mapH) < kMinZoom; }

inline float mapPixelsPerMeter(float mapW, float mapH) {
    return largeMap(mapW, mapH) ? kLargeMapPixelsPerMeter : kMapPixelsPerMeter;
}

// The north seal, the scale, and other marks drawn on the map grow with it, so they read alike on the whole-map view.
inline float mapMarkScale(float mapW, float mapH) { return 1.f / minZoom(mapW, mapH); }

// The map cut into equal pieces, each small enough for one texture, row by row.
inline std::vector<Aabb> mapTiles(float mapW, float mapH, float pixelsPerMeter) {
    const auto pieces = [&](float extent) {
        return std::max(1, static_cast<int>(std::ceil(extent * pixelsPerMeter / kMapTilePixels)));
    };
    const int cols = pieces(mapW);
    const int rows = pieces(mapH);
    const float w = mapW / static_cast<float>(cols);
    const float h = mapH / static_cast<float>(rows);
    std::vector<Aabb> tiles;
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            tiles.push_back({static_cast<float>(col) * w, static_cast<float>(row) * h, w, h});
        }
    }
    return tiles;
}

} // namespace tq
