#pragma once

#include "Solid.h"
#include "app/FigureClips.h"

namespace figures {

// The figure posed at a point of a clip, t from 0 to 1.
Model build(tq::Figure figure, tq::Clip clip, float t);

} // namespace figures
