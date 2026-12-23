#pragma once

#include "core/sim/Battle.h"
#include "core/sim/Event.h"

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/Transform.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace tq {

// Fog on screen (B3). The rules decide what the Ming see; here is what that means for drawing, sound, and reports.

// Whether the player is shown this company: his own always, the enemy's only while the Ming see it.
inline bool shown(const Unit &unit) { return unit.side == Side::Ming || unit.seen; }

// The events the player may learn of. What unseen Japanese companies do on their own stays unknown.
std::vector<Event> shownEvents(const Battle &battle, std::span<const Event> events);

// The mist over everything the Ming cannot see, on a coarse grid that drifts softly from one state to the next.
class FogView {
  public:
    void reset();
    // Looks at a part of the field each frame. dt is seconds of real time.
    void update(const Battle &battle, float dt);
    void draw(sf::RenderTarget &target, const sf::Transform &place);
    // How thick the mist is at a point, 0 to 1. For tests.
    float at(Vec2 point) const;

  private:
    static constexpr float kCell = 25.f;
    static constexpr int kSlices = 8;
    void setUp(const Battle &battle);

    int cols_ = 0;
    int rows_ = 0;
    int slice_ = 0;
    std::vector<float> goal_;
    std::vector<float> now_;
    std::vector<std::uint8_t> pixels_;
    // Made at the first drawing, so that the mist itself needs no window.
    std::optional<sf::Texture> texture_;
    bool stale_ = false;
};

} // namespace tq
