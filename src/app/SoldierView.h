#pragma once

#include "app/CombatFx.h"
#include "app/FigureSheet.h"
#include "app/MingFlags.h"
#include "app/SoldierAtlas.h"
#include "app/SoldierLayer.h"
#include "app/Soldiers.h"
#include "core/sim/Battle.h"
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include <vector>

namespace tq {

// Draws the near view: stains, the fallen, shadows, then every man and horse sorted by y so nearer ones overlap
// farther ones, then smoke, sparks, and flashes, and the banners on top. Figures come from the packed sheet (V15); when
// that is missing the 32-pixel atlas stands in. Ming banners are cloths from MingFlags (the commander's
// standard and pennants) and carry no characters; Japanese sashimono carry their crests (Crests.h).
class SoldierView {
  public:
    void draw(sf::RenderTarget &target, const Battle &battle, const SoldierLayer &layer, const CombatFx &fx,
              const FigureSheet &figures, const SoldierAtlas &atlas, const MingFlags &flags, float alpha,
              float animTime, float opacity = 1.f);
    std::size_t lastCount() const { return soldiers_.size(); }

  private:
    void drawFigures(sf::RenderTarget &target, const SoldierLayer &layer, const FigureSheet &figures, float alpha,
                     float opacity);
    void drawFromAtlas(sf::RenderTarget &target, const SoldierLayer &layer, const SoldierAtlas &atlas, float opacity);
    void drawBanners(sf::RenderTarget &target, const Battle &battle, const SoldierAtlas &atlas, const MingFlags &flags,
                     float alpha, float animTime, float opacity);

    std::vector<SoldierPose> soldiers_;
    sf::VertexArray tris_{sf::PrimitiveType::Triangles};
};

} // namespace tq
