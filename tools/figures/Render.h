#pragma once

#include "Solid.h"

#include <cstdint>
#include <vector>

namespace figures {

// One rendered view, trimmed. The anchor is the figure's ground point in pixels from the trimmed top-left corner.
struct Picture {
    int width = 0;
    int height = 0;
    float anchorX = 0.f;
    float anchorY = 0.f;
    std::vector<std::uint8_t> rgba;
};

// Draws the model seen at a heading (radians, 0 east, clockwise) with pixelsPerMeter at life size.
Picture render(const Model &model, float heading, float pixelsPerMeter);

} // namespace figures
