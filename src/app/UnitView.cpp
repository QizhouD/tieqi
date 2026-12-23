#include "app/UnitView.h"

#include "app/ArmIcons.h"
#include "app/Fog.h"
#include "app/Pieces.h"
#include "app/TextCache.h"
#include "core/rules/Preview.h"
#include "core/rules/Terrain.h"

#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/System/Angle.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace tq {
namespace {

constexpr float kPi = 3.14159265f;

sf::Color rgba(int r, int g, int b, float a) {
    return {static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g), static_cast<std::uint8_t>(b),
            static_cast<std::uint8_t>(std::clamp(a, 0.f, 1.f) * 255.f + 0.5f)};
}

sf::Color paint(Rgba color) { return {color.r, color.g, color.b, color.a}; }

sf::Color fade(sf::Color color, float factor) {
    color.a = static_cast<std::uint8_t>(std::clamp(static_cast<float>(color.a) * factor, 0.f, 255.f) + 0.5f);
    return color;
}

sf::Vector2f xy(Vec2 point) { return {point.x, point.y}; }

Vec2 rotate(Vec2 origin, float facing, Vec2 local) {
    const float c = std::cos(facing);
    const float s = std::sin(facing);
    return {origin.x + local.x * c - local.y * s, origin.y + local.x * s + local.y * c};
}

bool chosen(std::span<const UnitId> selected, UnitId id) {
    return std::find(selected.begin(), selected.end(), id) != selected.end();
}

void appendTri(sf::VertexArray &tris, sf::Vector2f a, sf::Vector2f b, sf::Vector2f c, sf::Color color) {
    tris.append(sf::Vertex{a, color});
    tris.append(sf::Vertex{b, color});
    tris.append(sf::Vertex{c, color});
}

void appendQuad(sf::VertexArray &tris, Vec2 a, Vec2 b, Vec2 c, Vec2 d, sf::Color color) {
    appendTri(tris, xy(a), xy(b), xy(c), color);
    appendTri(tris, xy(a), xy(c), xy(d), color);
}

void appendRect(sf::VertexArray &tris, float x, float y, float w, float h, sf::Color color) {
    if (!(w > 0.f) || !(h > 0.f)) {
        return;
    }
    appendQuad(tris, {x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, color);
}

void appendLocalRect(sf::VertexArray &tris, Vec2 origin, float facing, float x, float y, float w, float h,
                     sf::Color color) {
    if (!(w > 0.f) || !(h > 0.f)) {
        return;
    }
    appendQuad(tris, rotate(origin, facing, {x, y}), rotate(origin, facing, {x + w, y}),
               rotate(origin, facing, {x + w, y + h}), rotate(origin, facing, {x, y + h}), color);
}

void appendStrip(sf::VertexArray &tris, const std::vector<Vec2> &pts, float thickness, sf::Color color) {
    if (pts.size() < 2 || !(thickness > 0.f)) {
        return;
    }
    const float half = thickness * 0.5f;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        Vec2 dir = pts[i + 1] - pts[i];
        const float len = std::hypot(dir.x, dir.y);
        if (len < 1e-4f) {
            continue;
        }
        dir = {dir.x / len, dir.y / len};
        const Vec2 n{-dir.y * half, dir.x * half};
        appendQuad(tris, pts[i] + n, pts[i] - n, pts[i + 1] - n, pts[i + 1] + n, color);
    }
}

void appendDisc(sf::VertexArray &tris, Vec2 center, float radius, sf::Color color) {
    if (!(radius > 0.f)) {
        return;
    }
    constexpr int steps = 24;
    for (int i = 0; i < steps; ++i) {
        const float a0 = kPi * 2.f * static_cast<float>(i) / static_cast<float>(steps);
        const float a1 = kPi * 2.f * static_cast<float>(i + 1) / static_cast<float>(steps);
        appendTri(tris, xy(center), {center.x + std::cos(a0) * radius, center.y + std::sin(a0) * radius},
                  {center.x + std::cos(a1) * radius, center.y + std::sin(a1) * radius}, color);
    }
}

void dash(sf::VertexArray &tris, const std::vector<Vec2> &pts, float on, float off, float thickness, sf::Color color) {
    if (pts.size() < 2 || !(on > 0.f)) {
        return;
    }
    float phase = 0.f;
    bool drawing = true;
    std::vector<Vec2> segment;
    segment.push_back(pts.front());
    auto flush = [&] {
        appendStrip(tris, segment, thickness, color);
        segment.clear();
    };
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        Vec2 cursor = pts[i];
        const Vec2 end = pts[i + 1];
        Vec2 delta = end - cursor;
        float remain = std::hypot(delta.x, delta.y);
        if (remain < 1e-4f) {
            continue;
        }
        delta = {delta.x / remain, delta.y / remain};
        while (remain > 1e-4f) {
            const float limit = drawing ? on : off;
            const float step = std::min(remain, limit - phase);
            cursor = cursor + delta * step;
            remain -= step;
            phase += step;
            if (drawing) {
                segment.push_back(cursor);
            }
            if (phase >= limit - 1e-4f) {
                if (drawing) {
                    flush();
                }
                drawing = !drawing;
                phase = 0.f;
                if (drawing) {
                    segment.push_back(cursor);
                }
            }
        }
    }
    if (drawing) {
        flush();
    }
}

void appendArc(sf::VertexArray &tris, Vec2 center, float radius, float fraction, float thickness, sf::Color color) {
    if (!(radius > 0.f) || !(fraction > 0.f)) {
        return;
    }
    const float sweep = kPi * 2.f * std::clamp(fraction, 0.f, 1.f);
    const int steps = std::max(2, static_cast<int>(std::lround(28.f * std::clamp(fraction, 0.f, 1.f))));
    std::vector<Vec2> pts;
    pts.reserve(static_cast<std::size_t>(steps) + 1);
    for (int i = 0; i <= steps; ++i) {
        const float angle = -kPi * 0.5f + sweep * (static_cast<float>(i) / static_cast<float>(steps));
        pts.push_back({center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius});
    }
    appendStrip(tris, pts, thickness, color);
}

void appendBlock(sf::VertexArray &tris, const Unit &unit, float alpha, float sc, float opacity) {
    const Pose pose = interpolatedPose(unit, alpha);
    const bool routing = !isFighting(unit.state);
    const float cover = (routing ? 0.45f : 1.f) * opacity;
    const float halfDepth = unit.depth * 0.5f;
    const float halfFront = unit.frontage * 0.5f;
    const sf::Color fill =
        unit.side == Side::Ming ? fade(rgba(168, 56, 42, 0.2f), cover) : fade(rgba(47, 58, 86, 0.24f), cover);
    appendLocalRect(tris, pose.pos, pose.facing, -halfDepth, -halfFront, unit.depth, unit.frontage, fill);

    const int columns = blockColumns(unit.frontage);
    const int count = blockDots(unit.frontage, unit.depth, unit.men, unit.maxMen);
    const sf::Color dot =
        unit.side == Side::Ming ? fade(rgba(128, 34, 24, 0.78f), cover) : fade(rgba(28, 36, 58, 0.82f), cover);
    for (int i = 0; i < count; ++i) {
        const Vec2 jitter = routing ? routingJitter(unit.id, i) : Vec2{};
        const Vec2 local = blockDotLocal(unit.depth, unit.frontage, i, columns, jitter);
        appendLocalRect(tris, pose.pos, pose.facing, local.x, local.y, 2.6f, 2.6f, dot);
    }

    if (!routing) {
        const sf::Color edge =
            unit.side == Side::Ming ? rgba(120, 32, 22, 0.7f * opacity) : rgba(28, 36, 58, 0.75f * opacity);
        const float thin = 1.f / sc;
        const Vec2 corners[4] = {
            rotate(pose.pos, pose.facing, {-halfDepth, -halfFront}),
            rotate(pose.pos, pose.facing, {halfDepth, -halfFront}),
            rotate(pose.pos, pose.facing, {halfDepth, halfFront}),
            rotate(pose.pos, pose.facing, {-halfDepth, halfFront}),
        };
        for (int i = 0; i < 4; ++i) {
            appendStrip(tris, {corners[i], corners[(i + 1) % 4]}, thin, edge);
        }
        appendStrip(tris,
                    {rotate(pose.pos, pose.facing, {halfDepth, -halfFront}),
                     rotate(pose.pos, pose.facing, {halfDepth, halfFront})},
                    3.f, edge);
    }
    if (unit.charging) {
        const sf::Color ink = rgba(42, 34, 27, 0.38f * opacity);
        for (int lane = -2; lane <= 2; ++lane) {
            const float across = static_cast<float>(lane) * halfFront / 2.5f;
            const float length = chargeLineLength(unit.id, lane, unit.speed);
            appendStrip(tris,
                        {rotate(pose.pos, pose.facing, {-halfDepth - 3.f, across}),
                         rotate(pose.pos, pose.facing, {-halfDepth - 3.f - length, across})},
                        1.3f, ink);
        }
    }
}

sf::Color withOpacity(sf::Color color, float opacity) {
    color.a = static_cast<std::uint8_t>(std::lround(static_cast<float>(color.a) * std::clamp(opacity, 0.f, 1.f)));
    return color;
}

void appendRing(sf::VertexArray &tris, Vec2 centre, float radius, float thickness, sf::Color color, bool dashed) {
    constexpr int steps = 32;
    for (int i = 0; i < steps; ++i) {
        if (dashed && i % 2 == 1) {
            continue;
        }
        const float a0 = kPi * 2.f * static_cast<float>(i) / static_cast<float>(steps);
        const float a1 = kPi * 2.f * static_cast<float>(i + 1) / static_cast<float>(steps);
        const Vec2 in0{centre.x + std::cos(a0) * (radius - thickness * 0.5f),
                       centre.y + std::sin(a0) * (radius - thickness * 0.5f)};
        const Vec2 out0{centre.x + std::cos(a0) * (radius + thickness * 0.5f),
                        centre.y + std::sin(a0) * (radius + thickness * 0.5f)};
        const Vec2 in1{centre.x + std::cos(a1) * (radius - thickness * 0.5f),
                       centre.y + std::sin(a1) * (radius - thickness * 0.5f)};
        const Vec2 out1{centre.x + std::cos(a1) * (radius + thickness * 0.5f),
                        centre.y + std::sin(a1) * (radius + thickness * 0.5f)};
        appendQuad(tris, in0, out0, out1, in1, color);
    }
}

// Drawn signs for the ground, readable without any language: ripples for mud, a peak for high ground, an arrowhead up
// or down for the slope.
enum class GroundSign : std::uint8_t { Mud, Above, Uphill, Downhill };

sf::Color signColor(GroundSign sign) {
    switch (sign) {
    case GroundSign::Mud:
        return paint(kMudInk);
    case GroundSign::Above:
        return rgba(134, 173, 128, 1.f);
    case GroundSign::Uphill:
        return rgba(138, 160, 184, 1.f);
    case GroundSign::Downhill:
        return rgba(221, 98, 73, 1.f);
    }
    return paint(kMudInk);
}

std::vector<GroundSign> groundSigns(const GroundMarks &marks) {
    std::vector<GroundSign> signs;
    if (marks.mud) {
        signs.push_back(GroundSign::Mud);
    }
    if (marks.above) {
        signs.push_back(GroundSign::Above);
    }
    if (marks.uphill) {
        signs.push_back(GroundSign::Uphill);
    }
    if (marks.downhill) {
        signs.push_back(GroundSign::Downhill);
    }
    return signs;
}

// size is the half width, in world units.
void appendSign(sf::VertexArray &tris, GroundSign sign, Vec2 at, float size, float opacity) {
    const sf::Color color = withOpacity(signColor(sign), opacity);
    const auto point = [&](float x, float y) { return Vec2{at.x + x * size, at.y + y * size}; };
    switch (sign) {
    case GroundSign::Mud:
        for (const float row : {-0.5f, 0.15f, 0.8f}) {
            appendStrip(
                tris,
                {point(-1.f, row), point(-0.5f, row - 0.4f), point(0.f, row), point(0.5f, row - 0.4f), point(1.f, row)},
                size * 0.3f, color);
        }
        break;
    case GroundSign::Above:
        appendTri(tris, xy(point(-1.f, 0.8f)), xy(point(-0.25f, -0.9f)), xy(point(0.5f, 0.8f)), color);
        appendTri(tris, xy(point(0.f, 0.8f)), xy(point(0.5f, -0.1f)), xy(point(1.f, 0.8f)), color);
        break;
    case GroundSign::Uphill:
        appendStrip(tris, {point(-0.9f, 0.1f), point(0.f, -0.8f), point(0.9f, 0.1f)}, size * 0.42f, color);
        appendStrip(tris, {point(-0.9f, 0.9f), point(0.f, 0.f), point(0.9f, 0.9f)}, size * 0.42f, color);
        break;
    case GroundSign::Downhill:
        appendStrip(tris, {point(-0.9f, -0.9f), point(0.f, 0.f), point(0.9f, -0.9f)}, size * 0.42f, color);
        appendStrip(tris, {point(-0.9f, -0.1f), point(0.f, 0.8f), point(0.9f, -0.1f)}, size * 0.42f, color);
        break;
    }
}

// Troop and morale bars, for horse a third for their wind, momentum diamonds above them, and the timer arc at their
// right end. width and the anchor (the top-left of the bars) are in world units; sizes in pixels are divided by sc.
// Volleys left are pips above the right end, hollow once spent; signs for the ground go under the bars.
void appendStatus(sf::VertexArray &tris, const Battle &battle, const Unit &unit, const UnitType &type, Vec2 anchor,
                  float width, float sc, float opacity) {
    const float barH = 3.f / sc;
    const float gap = 1.f / sc;
    const bool horse = type.cls == UnitClass::Cavalry;
    const float height = horse ? barH * 3.f + gap * 2.f : barH * 2.f + gap;
    appendRect(tris, anchor.x, anchor.y, width, height, withOpacity(rgba(18, 10, 6, 0.6f), opacity));
    if (horse) {
        appendRect(tris, anchor.x, anchor.y + (barH + gap) * 2.f, width * unit.stamina / kStaminaMax, barH,
                   withOpacity(paint(windColor(windOf(unit))), opacity));
    }
    for (int i = 0; i < type.ammo; ++i) {
        const float side = 4.f / sc;
        const float x = anchor.x + width - side - static_cast<float>(i) * 6.f / sc;
        const float y = anchor.y - 7.f / sc;
        appendRect(tris, x - gap, y - gap, side + 2.f * gap, side + 2.f * gap,
                   withOpacity(rgba(18, 10, 6, 0.75f), opacity));
        appendRect(tris, x, y, side, side,
                   withOpacity(type.ammo - 1 - i < unit.ammo ? paint(kRecoverArc) : rgba(110, 102, 94, 0.8f), opacity));
    }
    if (isFighting(unit.state)) {
        const float slope = slopeAlong(battle.scenario().map, unit.pos, unit.facing);
        const std::vector<GroundSign> signs = groundSigns(groundMarks(battle.groundOf(unit), slope, unit.speed > 0.f));
        const float half = 4.f / sc;
        for (std::size_t i = 0; i < signs.size(); ++i) {
            const Vec2 at{anchor.x + half + static_cast<float>(i) * 11.f / sc, anchor.y + height + 6.f / sc};
            appendRect(tris, at.x - half * 1.3f, at.y - half * 1.3f, half * 2.6f, half * 2.6f,
                       withOpacity(rgba(18, 10, 6, 0.7f), opacity));
            appendSign(tris, signs[i], at, half, opacity);
        }
    }
    appendRect(tris, anchor.x, anchor.y, width * menFraction(unit.men, unit.maxMen), barH,
               withOpacity(paint(kMenBar), opacity));
    appendRect(tris, anchor.x, anchor.y + barH + 1.f / sc, width * moraleFraction(unit.morale), barH,
               withOpacity(paint(moraleColor(unit.state)), opacity));

    const sf::Color vermilion = withOpacity(rgba(168, 56, 42, 1.f), opacity);
    for (int i = 0; i < unit.momentum; ++i) {
        const float x = anchor.x + 3.f / sc + static_cast<float>(i) * 8.f / sc;
        const float y = anchor.y - 5.f / sc;
        const float hw = 3.f / sc;
        const float hh = 3.5f / sc;
        appendTri(tris, {x, y - hh}, {x + hw, y}, {x, y + hh}, vermilion);
        appendTri(tris, {x, y - hh}, {x, y + hh}, {x - hw, y}, vermilion);
    }

    const ArcKind arc = timerArc(unit.state, unit.recoverSec, unit.reloadSec, type.range);
    float fraction = 0.f;
    sf::Color arcColor = paint(kRecoverArc);
    if (arc == ArcKind::Recover) {
        fraction = recoverFraction(unit.recoverSec);
    } else if (arc == ArcKind::Reload) {
        fraction = reloadFraction(unit.reloadSec, type.reload);
        arcColor = paint(kReloadArc);
    }
    if (fraction > 0.f) {
        const Vec2 at{anchor.x + width + 8.f / sc, anchor.y + barH};
        const float arcRadius = 5.f / sc;
        appendDisc(tris, at, arcRadius + 1.5f / sc, withOpacity(rgba(18, 10, 6, 0.75f), opacity));
        appendArc(tris, at, arcRadius, fraction, 2.f / sc, withOpacity(arcColor, opacity));
    }
}

void drawSelection(sf::RenderTarget &target, const Unit &unit, const UnitType &type, const Pose &pose, float sc,
                   float opacity) {
    sf::VertexArray mark(sf::PrimitiveType::Triangles);
    const float x0 = -unit.depth * 0.5f - 3.f;
    const float y0 = -unit.frontage * 0.5f - 3.f;
    const float x1 = unit.depth * 0.5f + 3.f;
    const float y1 = unit.frontage * 0.5f + 3.f;
    dash(mark,
         {rotate(pose.pos, pose.facing, {x0, y0}), rotate(pose.pos, pose.facing, {x1, y0}),
          rotate(pose.pos, pose.facing, {x1, y1}), rotate(pose.pos, pose.facing, {x0, y1}),
          rotate(pose.pos, pose.facing, {x0, y0})},
         5.f / sc, 3.f / sc, 2.f / sc, withOpacity(paint(kRecoverArc), opacity));
    if (type.general && type.aura > 0.f) {
        constexpr int steps = 64;
        std::vector<Vec2> ring;
        ring.reserve(static_cast<std::size_t>(steps) + 1);
        for (int i = 0; i <= steps; ++i) {
            const float angle = kPi * 2.f * static_cast<float>(i) / static_cast<float>(steps);
            ring.push_back({pose.pos.x + std::cos(angle) * type.aura, pose.pos.y + std::sin(angle) * type.aura});
        }
        appendStrip(mark, ring, 1.f / sc, withOpacity(rgba(217, 180, 102, 0.35f), opacity));
    }
    target.draw(mark);
}

// Far view (V12): a round medallion with a drawn arm symbol, no text, in the old counter colours, with the status
// bars under it. It keeps the counter's routing flip and sway.
void drawMedallion(sf::RenderTarget &target, const Battle &battle, const Unit &unit, const UnitType &type,
                   float timeSec, float alpha, float sc, bool selected, bool hover, float opacity) {
    const Pose pose = interpolatedPose(unit, alpha);
    const float s = medallionPixels(sc, unit.maxMen, type.men) / sc;
    const float r = s * 0.5f;
    const float brokenSec =
        unit.state == UnitState::Broken ? presentedBrokenSec(unit.brokenSec, alpha) : unit.brokenSec;
    const ChitFace face = chitFace(unit.state, brokenSec);
    const ChitColors colors = chitColors(unit.side, type.general, face.back);

    if (selected) {
        drawSelection(target, unit, type, pose, sc, opacity);
    }

    sf::Transform xform;
    xform.translate(xy(pose.pos));
    xform.rotate(sf::radians(chitWobble(unit.state, timeSec, unit.id)));
    xform.scale({face.scaleX, 1.f});

    sf::VertexArray body(sf::PrimitiveType::Triangles);
    appendDisc(body, {s * 0.05f, s * 0.07f}, r, withOpacity(rgba(18, 10, 6, 0.4f), opacity));
    appendDisc(body, {}, r, withOpacity(paint(colors.face), opacity));
    if (hover) {
        appendRing(body, {}, r + 2.5f / sc, 2.5f / sc,
                   withOpacity(unit.side == Side::Ming ? paint(kRecoverArc) : rgba(168, 56, 42, 1.f), opacity), false);
    }
    const float frame = std::max(1.f / sc, s * 0.06f);
    const sf::Color edge = withOpacity(paint(colors.edge), opacity);
    appendRing(body, {}, r * 0.84f, frame, edge, unit.isFragment && !face.back);
    if (type.elite && !face.back) {
        appendRing(body, {}, r * 0.68f, std::max(0.8f / sc, s * 0.03f), edge, false);
    }
    // A routed medallion shows the grey side with a crack instead of its symbol.
    const sf::Color ink = withOpacity(paint(colors.glyph), opacity);
    if (face.back) {
        appendStrip(body,
                    {{-r * 0.6f, -r * 0.45f}, {-r * 0.05f, -r * 0.05f}, {-r * 0.2f, r * 0.25f}, {r * 0.55f, r * 0.6f}},
                    1.2f / sc, ink);
    } else {
        const float inner = r * 0.64f;
        for (const IconTri &tri : armIconShape(armIcon(type))) {
            appendTri(body, {tri[0].x * inner, tri[0].y * inner}, {tri[1].x * inner, tri[1].y * inner},
                      {tri[2].x * inner, tri[2].y * inner}, ink);
        }
    }
    target.draw(body, sf::RenderStates{xform});

    sf::VertexArray status(sf::PrimitiveType::Triangles);
    appendStatus(status, battle, unit, type, {pose.pos.x - r, pose.pos.y + r + 3.f / sc}, s, sc, opacity);
    target.draw(status);
}

// Near view (V12): no counter. A hovered, selected, or pending unit (or every unit while Alt is held) shows a thin
// status strip above its banner.
void drawNearStatus(sf::RenderTarget &target, const Battle &battle, const Unit &unit, const UnitType &type, float alpha,
                    float sc, float opacity) {
    const Pose pose = interpolatedPose(unit, alpha);
    const float width = kNearStatusPixels / sc;
    const float above = std::max({unit.frontage * 0.5f, unit.depth * 0.5f, kNearStatusAbove});
    sf::VertexArray status(sf::PrimitiveType::Triangles);
    appendStatus(status, battle, unit, type, {pose.pos.x - width * 0.5f, pose.pos.y - above}, width, sc, opacity);
    target.draw(status);
}

// A dashed or solid way whose stretches through a paddy are wider and muddy, so the cost shows before the order is
// given.
void appendRoute(sf::VertexArray &tris, const MapDef &map, Vec2 from, Vec2 to, float width, float on, float off,
                 sf::Color color, float sc) {
    for (const RouteLeg &leg : routeLegs(map, from, to)) {
        const sf::Color ink = leg.wet ? fade(paint(kMudInk), 0.95f) : color;
        const float thick = leg.wet ? std::max(width, 3.f / sc) : width;
        if (leg.wet) {
            appendStrip(tris, {leg.from, leg.to}, thick + 2.f / sc, rgba(42, 28, 16, 0.45f));
        }
        if (on > 0.f) {
            dash(tris, {leg.from, leg.to}, on, off, thick, ink);
        } else {
            appendStrip(tris, {leg.from, leg.to}, thick, ink);
        }
    }
}

// on = 0 draws a solid shaft.
void appendArrow(sf::VertexArray &tris, const MapDef &map, Vec2 from, Vec2 to, sf::Color color, float width, float head,
                 float on, float off, float sc) {
    const Vec2 delta = to - from;
    const float length = std::hypot(delta.x, delta.y);
    if (!(length > 1e-3f)) {
        return;
    }
    const float angle = std::atan2(delta.y, delta.x);
    const float back = std::min(length, head * 0.8f);
    const Vec2 shaftEnd{to.x - std::cos(angle) * back, to.y - std::sin(angle) * back};
    appendRoute(tris, map, from, shaftEnd, width, on, off, color, sc);
    const Vec2 left{to.x - std::cos(angle - 0.4f) * head, to.y - std::sin(angle - 0.4f) * head};
    const Vec2 right{to.x - std::cos(angle + 0.4f) * head, to.y - std::sin(angle + 0.4f) * head};
    appendTri(tris, xy(to), xy(left), xy(right), color);
}

Vec2 stopShort(Vec2 from, Vec2 to, float gap) {
    const Vec2 delta = to - from;
    const float distance = std::hypot(delta.x, delta.y);
    if (!(distance > 1e-3f)) {
        return from;
    }
    const float scale = std::max(0.f, distance - gap) / distance;
    return from + delta * scale;
}

bool outlined(const OrderState &orders, UnitId id) {
    return (orders.hover && *orders.hover == id) || (orders.pending && *orders.pending == id);
}

const Unit *firstOrderable(const Battle &battle, const OrderState &orders) {
    for (UnitId id : orders.selected) {
        if (id >= battle.units().size()) {
            continue;
        }
        const Unit &unit = battle.unit(id);
        if (unit.side == Side::Ming && isFighting(unit.state)) {
            return &unit;
        }
    }
    return nullptr;
}

void drawOrders(sf::RenderTarget &target, const Battle &battle, const OrderState &orders, float alpha, float sc) {
    sf::VertexArray lines(sf::PrimitiveType::Triangles);
    const sf::Color ink = rgba(42, 34, 27, 0.6f);
    const sf::Color attack = rgba(168, 56, 42, 0.75f);
    for (UnitId id : orders.selected) {
        if (id >= battle.units().size()) {
            continue;
        }
        const Unit &unit = battle.unit(id);
        if (!isFighting(unit.state)) {
            continue;
        }
        const Pose pose = interpolatedPose(unit, alpha);
        if (unit.order.type == Order::Type::Move) {
            Vec2 from = pose.pos;
            for (std::size_t corner = 0; corner + 1 < unit.route.size(); ++corner) {
                appendRoute(lines, battle.scenario().map, from, unit.route[corner], 1.4f / sc, 6.f / sc, 5.f / sc, ink,
                            sc);
                from = unit.route[corner];
            }
            appendRoute(lines, battle.scenario().map, from, unit.order.point, 1.4f / sc, 6.f / sc, 5.f / sc, ink, sc);
            constexpr int steps = 24;
            std::vector<Vec2> ring;
            ring.reserve(static_cast<std::size_t>(steps) + 1);
            const float radius = 4.f / sc;
            for (int i = 0; i <= steps; ++i) {
                const float angle = kPi * 2.f * static_cast<float>(i) / static_cast<float>(steps);
                ring.push_back(
                    {unit.order.point.x + std::cos(angle) * radius, unit.order.point.y + std::sin(angle) * radius});
            }
            appendStrip(lines, ring, 1.4f / sc, ink);
        } else if (unit.order.type == Order::Type::Attack && unit.order.target < battle.units().size()) {
            const Unit &targetUnit = battle.unit(unit.order.target);
            if (targetUnit.state == UnitState::Gone) {
                continue;
            }
            const Vec2 aim = shown(targetUnit) ? interpolatedPose(targetUnit, alpha).pos : targetUnit.lastSeen;
            const Vec2 tip = stopShort(pose.pos, aim, 22.f);
            appendArrow(lines, battle.scenario().map, pose.pos, tip, attack, 2.f / sc, 9.f / sc, 0.f, 0.f, sc);
        }
    }
    target.draw(lines);
}

void drawPreview(sf::RenderTarget &target, const Battle &battle, const OrderState &orders, const sf::Font &font,
                 float alpha, float sc) {
    const Unit *attacker = firstOrderable(battle, orders);
    const std::optional<UnitId> targetId = orders.pending ? orders.pending : orders.hover;
    if (attacker == nullptr || !targetId || *targetId >= battle.units().size()) {
        return;
    }
    const Unit &targetUnit = battle.unit(*targetId);
    if (targetUnit.state == UnitState::Gone || targetUnit.side == attacker->side) {
        return;
    }
    const Preview preview = previewAttack(battle, attacker->id, targetUnit.id);
    const PreviewPaint paintColor = previewPaint(preview.verdict);
    const Pose from = interpolatedPose(*attacker, alpha);
    const Pose to = interpolatedPose(targetUnit, alpha);
    const sf::Color arrow = rgba(paintColor.color.r, paintColor.color.g, paintColor.color.b, paintColor.arrowAlpha);
    sf::VertexArray lines(sf::PrimitiveType::Triangles);
    const MapDef &map = battle.scenario().map;
    appendArrow(lines, map, from.pos, stopShort(from.pos, to.pos, 24.f), arrow, 2.2f / sc, 9.f / sc, 8.f / sc, 4.f / sc,
                sc);
    target.draw(lines);

    char number[32];
    std::snprintf(number, sizeof(number), "%.1f", static_cast<double>(preview.ratio));
    const std::string label = std::string("\u00d7") + number;
    const sf::FloatRect bounds = textBounds(font, 15, false, label);
    const float textWidth = bounds.size.x / sc;
    // The ground the blow would land on, after the number.
    const Unit there = arrivalOf(battle, *attacker, targetUnit);
    const float rise = there.charging ? slopeAlong(map, there.pos, there.facing) : 0.f;
    GroundMarks marks = groundMarks(battle.groundOf(there), rise, true);
    marks.above = above(battle.groundOf(there).height, battle.groundOf(targetUnit).height) > kMarkSlope;
    const std::vector<GroundSign> signs = groundSigns(marks);
    const float signsWidth = static_cast<float>(signs.size()) * 14.f / sc;
    const float left = to.pos.x + 26.f / sc;
    const float top = to.pos.y - 22.f / sc;
    sf::VertexArray backing(sf::PrimitiveType::Triangles);
    appendRect(backing, left - 5.f / sc, top - 11.f / sc, textWidth + signsWidth + 10.f / sc, 22.f / sc,
               rgba(30, 20, 17, 0.85f));
    for (std::size_t i = 0; i < signs.size(); ++i) {
        appendSign(backing, signs[i], {left + textWidth + (9.f + static_cast<float>(i) * 14.f) / sc, top}, 4.5f / sc,
                   1.f);
    }
    target.draw(backing);
    drawText(target, font, 15, false, label, rgba(paintColor.color.r, paintColor.color.g, paintColor.color.b, 1.f),
             {left, top + 1.f / sc}, {bounds.position.x, bounds.position.y + bounds.size.y * 0.5f},
             {1.f / sc, 1.f / sc});
}

// How far from the exit a company may stand and still ride out with the general.
void drawFollowCircle(sf::RenderTarget &target, const Battle &battle, float sc) {
    const ExitDef &exit = battle.scenario().exit;
    const Vec2 center{exit.rect.x + exit.rect.w * 0.5f, exit.rect.y + exit.rect.h * 0.5f};
    constexpr int kSteps = 96;
    std::vector<Vec2> ring;
    for (int i = 0; i <= kSteps; ++i) {
        const float angle = kPi * 2.f * static_cast<float>(i) / static_cast<float>(kSteps);
        const Vec2 point{center.x + std::cos(angle) * exit.followRadius,
                         center.y + std::sin(angle) * exit.followRadius};
        const MapDef &map = battle.scenario().map;
        ring.push_back({std::clamp(point.x, 0.f, map.width), std::clamp(point.y, 0.f, map.height)});
    }
    sf::VertexArray tris(sf::PrimitiveType::Triangles);
    for (std::size_t i = 0; i + 1 < ring.size(); ++i) {
        appendTri(tris, xy(center), xy(ring[i]), xy(ring[i + 1]), rgba(217, 180, 102, 0.07f));
    }
    dash(tris, ring, 9.f / sc, 6.f / sc, 1.6f / sc, rgba(156, 116, 40, 0.75f));
    target.draw(tris);
}

void drawDragBox(sf::RenderTarget &target, float x0, float y0, float x1, float y1) {
    const float left = std::min(x0, x1);
    const float top = std::min(y0, y1);
    const float width = std::abs(x1 - x0);
    const float height = std::abs(y1 - y0);
    if (!(width > 0.f) || !(height > 0.f)) {
        return;
    }
    sf::VertexArray box(sf::PrimitiveType::Triangles);
    const sf::Color fill = rgba(207, 170, 92, 0.12f);
    const sf::Color edge = rgba(207, 170, 92, 0.9f);
    appendRect(box, left, top, width, height, fill);
    appendRect(box, left, top, width, 1.f, edge);
    appendRect(box, left, top + height - 1.f, width, 1.f, edge);
    appendRect(box, left, top, 1.f, height, edge);
    appendRect(box, left + width - 1.f, top, 1.f, height, edge);
    target.draw(box);
}

} // namespace

void UnitView::draw(Window &window, const Battle &battle, const sf::Font &bodyFont, float timeSec, float alpha,
                    const OrderState &orders, const std::function<void()> &afterBlocks,
                    const std::function<void()> &afterChits, float nearBlend, bool allBoxes) const {
    alpha = std::clamp(alpha, 0.f, 1.f);
    const float sc = std::max(window.pixelsPerMeter(), 1e-3f);
    sf::VertexArray blocks(sf::PrimitiveType::Triangles);
    for (const Unit &unit : battle.units()) {
        if (unit.state == UnitState::Gone || !shown(unit) || nearBlend >= 1.f) {
            continue;
        }
        appendBlock(blocks, unit, alpha, sc, 1.f - nearBlend);
    }
    window.target().draw(blocks);
    if (afterBlocks) {
        afterBlocks();
    }
    if (withdrawalShown(battle, orders) && battle.scenario().exit.followRadius > 0.f) {
        drawFollowCircle(window.target(), battle, sc);
    }
    drawOrders(window.target(), battle, orders, alpha, sc);
    if (nearBlend > 0.f) {
        sf::VertexArray boxes(sf::PrimitiveType::Triangles);
        for (const Unit &unit : battle.units()) {
            if (unit.state == UnitState::Gone || !shown(unit) || (!allBoxes && !chosen(orders.selected, unit.id))) {
                continue;
            }
            const Pose pose = interpolatedPose(unit, alpha);
            const float x0 = -unit.depth * 0.5f;
            const float y0 = -unit.frontage * 0.5f;
            const float x1 = unit.depth * 0.5f;
            const float y1 = unit.frontage * 0.5f;
            const sf::Color ink = unit.side == Side::Ming ? rgba(217, 180, 102, 0.85f) : rgba(170, 180, 201, 0.85f);
            dash(boxes,
                 {rotate(pose.pos, pose.facing, {x0, y0}), rotate(pose.pos, pose.facing, {x1, y0}),
                  rotate(pose.pos, pose.facing, {x1, y1}), rotate(pose.pos, pose.facing, {x0, y1}),
                  rotate(pose.pos, pose.facing, {x0, y0})},
                 4.f / sc, 3.f / sc, 1.f / sc, ink);
        }
        window.target().draw(boxes);
    }

    const float farOpacity = 1.f - std::clamp(nearBlend, 0.f, 1.f);
    auto drawSide = [&](Side side) {
        for (const Unit &unit : battle.units()) {
            if (unit.state == UnitState::Gone || !shown(unit) || unit.side != side) {
                continue;
            }
            const UnitType &type = battle.typeOf(unit);
            const bool selected = chosen(orders.selected, unit.id);
            const bool hover = outlined(orders, unit.id);
            if (farOpacity > 0.f) {
                drawMedallion(window.target(), battle, unit, type, timeSec, alpha, sc, selected, hover, farOpacity);
            }
            if (nearBlend > 0.f && (selected || hover || allBoxes)) {
                drawNearStatus(window.target(), battle, unit, type, alpha, sc, nearBlend);
            }
        }
    };
    drawSide(Side::Jp);
    drawSide(Side::Ming);
    if (afterChits) {
        afterChits();
    }
    drawPreview(window.target(), battle, orders, bodyFont, alpha, sc);
    if (orders.box) {
        window.beginUi();
        drawDragBox(window.target(), orders.boxX0, orders.boxY0, orders.boxX1, orders.boxY1);
    }
}

} // namespace tq
