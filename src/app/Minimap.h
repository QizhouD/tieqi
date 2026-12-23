#pragma once

#include "app/MapTiles.h"
#include "app/Pointer.h"
#include "app/Viewport.h"
#include "core/sim/Battle.h"

#include <algorithm>
#include <functional>

namespace sf {
class RenderTarget;
class Transform;
} // namespace sf

namespace tq {

// The overview in the corner of the battlefield (B1): where everyone is and which part the main view shows. Only a map
// larger than the zoom field has one, and only while the view is closer than the whole map. Clicking or dragging on it
// moves the view. Sizes are logical pixels.
inline constexpr float kMinimapMaxW = 220.f;
inline constexpr float kMinimapMaxH = 260.f;
inline constexpr float kMinimapInset = 14.f;

inline bool minimapShown(const Zoom &zoom, float mapW, float mapH) {
    return largeMap(mapW, mapH) && !wholeMap(zoom, mapW, mapH);
}

// Bottom left of the battlefield, in the map's proportions.
inline ScreenRect minimapRect(float mapW, float mapH) {
    const ScreenRect field = battlefieldRect();
    const float scale = std::min(kMinimapMaxW / mapW, kMinimapMaxH / mapH);
    const float w = mapW * scale;
    const float h = mapH * scale;
    return {field.x + kMinimapInset, field.y + field.h - kMinimapInset - h, w, h};
}

// The same zoom looking at another point.
inline Zoom lookAt(const Zoom &zoom, Vec2 point, float mapW, float mapH) {
    if (wholeMap(zoom, mapW, mapH)) {
        return zoom;
    }
    const ScreenRect field = battlefieldRect();
    Zoom next = zoom;
    next.focus = clampFocus(field, mapW, mapH, mapCamera(field, mapW, mapH, zoom).scale, point);
    return next;
}

class Minimap {
  public:
    // Returns true when the sample belongs to the overview; zoom then holds the moved view.
    bool handle(const PointerSample &sample, Zoom &zoom, float mapW, float mapH);
    void reset() { dragging_ = false; }

    // plan paints the bare map through the transform it is given.
    void draw(sf::RenderTarget &target, const Battle &battle, const Zoom &zoom, float alpha,
              const std::function<void(sf::RenderTarget &, const sf::Transform &)> &plan) const;

  private:
    bool dragging_ = false;
};

} // namespace tq
