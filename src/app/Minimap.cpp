#include "app/Minimap.h"

#include "app/Fog.h"
#include "app/Pieces.h"

#include <SFML/Graphics/CircleShape.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderTarget.hpp>

namespace tq {
namespace {

bool inside(const ScreenRect &box, float x, float y) {
    return x >= box.x && x < box.x + box.w && y >= box.y && y < box.y + box.h;
}

} // namespace

bool Minimap::handle(const PointerSample &sample, Zoom &zoom, float mapW, float mapH) {
    const auto look = [&] {
        const ScreenRect box = minimapRect(mapW, mapH);
        zoom = lookAt(zoom, {(sample.x - box.x) / box.w * mapW, (sample.y - box.y) / box.h * mapH}, mapW, mapH);
    };
    switch (sample.type) {
    case PointerSample::Type::Down:
        if (!minimapShown(zoom, mapW, mapH) || !inside(minimapRect(mapW, mapH), sample.x, sample.y)) {
            return false;
        }
        // Any button is kept off the ground underneath; only the left one moves the view.
        if (sample.button == kPointerLeft) {
            dragging_ = true;
            look();
        }
        return true;
    case PointerSample::Type::Move:
        if (dragging_) {
            look();
        }
        return dragging_;
    case PointerSample::Type::Up: {
        const bool ours = dragging_ && sample.button == kPointerLeft;
        dragging_ = dragging_ && !ours;
        return ours;
    }
    case PointerSample::Type::Wheel:
        return false;
    }
    return false;
}

void Minimap::draw(sf::RenderTarget &target, const Battle &battle, const Zoom &zoom, float alpha,
                   const std::function<void(sf::RenderTarget &, const sf::Transform &)> &plan) const {
    const MapDef &map = battle.scenario().map;
    if (!minimapShown(zoom, map.width, map.height)) {
        return;
    }
    const ScreenRect box = minimapRect(map.width, map.height);
    const float scale = box.w / map.width;
    sf::RectangleShape back({box.w + 6.f, box.h + 6.f});
    back.setPosition({box.x - 3.f, box.y - 3.f});
    back.setFillColor({30, 20, 17, 235});
    back.setOutlineColor({156, 124, 63});
    back.setOutlineThickness(1.f);
    target.draw(back);

    sf::Transform place;
    place.translate({box.x, box.y});
    place.scale({scale, scale});
    plan(target, place);

    for (const Side side : {Side::Jp, Side::Ming}) {
        for (const Unit &unit : battle.units()) {
            if (unit.state == UnitState::Gone || !shown(unit) || unit.side != side) {
                continue;
            }
            const Vec2 at = interpolatedPose(unit, alpha).pos;
            const float radius = battle.typeOf(unit).general ? 3.6f : 2.6f;
            sf::CircleShape dot(radius, 12);
            dot.setOrigin({radius, radius});
            dot.setPosition(
                {box.x + std::clamp(at.x, 0.f, map.width) * scale, box.y + std::clamp(at.y, 0.f, map.height) * scale});
            const bool fit = unit.state == UnitState::Steady || unit.state == UnitState::Wavering;
            const auto opacity = static_cast<std::uint8_t>(fit ? 255 : 130);
            dot.setFillColor(side == Side::Ming ? sf::Color{178, 44, 30, opacity} : sf::Color{38, 58, 104, opacity});
            dot.setOutlineColor({246, 236, 208, opacity});
            dot.setOutlineThickness(battle.typeOf(unit).general ? 1.2f : 0.7f);
            target.draw(dot);
        }
    }

    const ScreenRect field = battlefieldRect();
    const MapCamera camera = mapCamera(field, map.width, map.height, zoom);
    const float x0 = std::clamp((field.x - camera.originX) / camera.scale, 0.f, map.width);
    const float y0 = std::clamp((field.y - camera.originY) / camera.scale, 0.f, map.height);
    const float x1 = std::clamp((field.x + field.w - camera.originX) / camera.scale, 0.f, map.width);
    const float y1 = std::clamp((field.y + field.h - camera.originY) / camera.scale, 0.f, map.height);
    sf::RectangleShape view({(x1 - x0) * scale, (y1 - y0) * scale});
    view.setPosition({box.x + x0 * scale, box.y + y0 * scale});
    view.setFillColor({255, 250, 225, 40});
    view.setOutlineColor({122, 34, 22});
    view.setOutlineThickness(-1.5f);
    target.draw(view);
}

} // namespace tq
