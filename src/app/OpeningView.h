#pragma once

#include "app/Launch.h"
#include "app/Viewport.h"
#include "data/Load.h"

#include <algorithm>
#include <limits>

namespace tq {

static_assert(kOpeningZoomMin == kMinZoom && kOpeningZoomMax == kMaxZoom,
              "opening_view validation must use the camera's zoom range");

// The opening view never drops below the zoom where the near view is fully faded in, so soldiers and banners show.
inline constexpr float kOpeningMinZoom = kNearFadeEnd;
// Room around each player unit's formation when the opening view is fitted, in metres, for banners and soldiers that
// stand a little outside the rules rectangle.
inline constexpr float kOpeningMarginM = 30.f;

struct WorldBox {
    Vec2 min{std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    Vec2 max{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};

    bool empty() const { return min.x > max.x || min.y > max.y; }
    void add(Vec2 point, float radius) {
        min.x = std::min(min.x, point.x - radius);
        min.y = std::min(min.y, point.y - radius);
        max.x = std::max(max.x, point.x + radius);
        max.y = std::max(max.y, point.y + radius);
    }
};

inline Zoom zoomAt(float level, Vec2 focus, float mapW, float mapH) {
    Zoom zoom;
    const float least = minZoom(mapW, mapH);
    zoom.level = std::clamp(level, least, kMaxZoom);
    if (zoom.level <= least) {
        return zoom;
    }
    const ScreenRect field = battlefieldRect();
    const float scale = zoomScale(field, mapW, mapH) * zoom.level;
    zoom.focus = clampFocus(field, mapW, mapH, scale, focus);
    return zoom;
}

// The closest view that still shows the whole box, but never below kOpeningMinZoom; when the box does not fit at
// that zoom, the view is kOpeningMinZoom centred on the box.
inline Zoom fitOpening(const WorldBox &box, float mapW, float mapH) {
    if (box.empty()) {
        return zoomAt(kOpeningMinZoom, {mapW * 0.5f, mapH * 0.5f}, mapW, mapH);
    }
    const ScreenRect field = battlefieldRect();
    const float unit = zoomScale(field, mapW, mapH);
    const float boxW = std::max(1.f, box.max.x - box.min.x);
    const float boxH = std::max(1.f, box.max.y - box.min.y);
    const float level = std::min(field.w / (unit * boxW), field.h / (unit * boxH));
    const Vec2 centre{(box.min.x + box.max.x) * 0.5f, (box.min.y + box.max.y) * 0.5f};
    return zoomAt(std::clamp(level, kOpeningMinZoom, kMaxZoom), centre, mapW, mapH);
}

// Every player (Ming) unit of the opening deployment, with its formation and a margin.
inline WorldBox playerBox(const GameData &data) {
    WorldBox box;
    for (const Placement &unit : data.scenario.deployment) {
        const UnitType &type = data.defs.types[unit.type];
        if (type.side != Side::Ming) {
            continue;
        }
        box.add(unit.pos, std::max(type.frontage, type.depth) * 0.5f + kOpeningMarginM);
    }
    return box;
}

// The scenario's opening_view when it has one, otherwise a view fitted to the player's units.
inline Zoom openingZoom(const GameData &data) {
    const float mapW = data.scenario.map.width;
    const float mapH = data.scenario.map.height;
    if (data.openingView) {
        return zoomAt(data.openingView->zoom, data.openingView->focus, mapW, mapH);
    }
    return fitOpening(playerBox(data), mapW, mapH);
}

inline Zoom startZoom(const GameData &data, StartView view) {
    return view == StartView::Opening ? openingZoom(data) : Zoom{};
}

} // namespace tq
