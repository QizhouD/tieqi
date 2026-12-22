#pragma once

#include "app/Orders.h"
#include "app/Window.h"
#include "data/Strings.h"

#include <SFML/Graphics/Font.hpp>

#include <functional>

namespace tq {

// Blocks, medallions, order lines, the odds arrow, and the drag box.
// afterBlocks runs above the blocks and under the order lines. afterChits runs above the medallions and under the
// preview. nearBlend fades the far view (blocks and medallions) out toward the near view (1), where the soldier layer
// replaces them and only hovered, selected, or pending units show a status strip (V12). In the near view the selected
// unit's rules box is a thin dashed line; allBoxes (Alt held) draws every unit's rules box and status strip.
class UnitView {
  public:
    void draw(Window &window, const Battle &battle, const sf::Font &bodyFont, float timeSec, float alpha,
              const OrderState &orders, const std::function<void()> &afterBlocks = {},
              const std::function<void()> &afterChits = {}, float nearBlend = 0.f, bool allBoxes = false) const;
};

} // namespace tq
