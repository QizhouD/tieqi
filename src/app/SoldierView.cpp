#include "app/SoldierView.h"

#include "app/Crests.h"
#include "app/Fog.h"

#include <SFML/Graphics/RenderStates.hpp>

#include <algorithm>
#include <cmath>

namespace tq {
namespace {

void appendSprite(sf::VertexArray &tris, sf::Vector2f topLeft, sf::Vector2f size, sf::IntRect cell, sf::Color color) {
    const sf::Vector2f t0{static_cast<float>(cell.position.x), static_cast<float>(cell.position.y)};
    const sf::Vector2f t1{t0.x + static_cast<float>(cell.size.x), t0.y + static_cast<float>(cell.size.y)};
    const sf::Vector2f p1{topLeft.x + size.x, topLeft.y + size.y};
    const sf::Vertex a{topLeft, color, t0};
    const sf::Vertex b{{p1.x, topLeft.y}, color, {t1.x, t0.y}};
    const sf::Vertex c{p1, color, t1};
    const sf::Vertex d{{topLeft.x, p1.y}, color, {t0.x, t1.y}};
    tris.append(a);
    tris.append(b);
    tris.append(c);
    tris.append(a);
    tris.append(c);
    tris.append(d);
}

void appendQuad(sf::VertexArray &tris, const sf::Vector2f (&corner)[4], sf::IntRect cell, sf::Color color) {
    const sf::Vector2f t0{static_cast<float>(cell.position.x) + 0.5f, static_cast<float>(cell.position.y) + 0.5f};
    const sf::Vector2f t1{static_cast<float>(cell.position.x + cell.size.x) - 0.5f,
                          static_cast<float>(cell.position.y + cell.size.y) - 0.5f};
    const sf::Vertex a{corner[0], color, t0};
    const sf::Vertex b{corner[1], color, {t1.x, t0.y}};
    const sf::Vertex c{corner[2], color, t1};
    const sf::Vertex d{corner[3], color, {t0.x, t1.y}};
    tris.append(a);
    tris.append(b);
    tris.append(c);
    tris.append(a);
    tris.append(c);
    tris.append(d);
}

// A small filled polygon (a fan) for the tassel under a Ming spear tip.
void appendDisc(sf::VertexArray &tris, sf::Vector2f centre, sf::Vector2f radius, sf::Color color) {
    constexpr int kSteps = 10;
    constexpr float kTau = 6.2831853f;
    for (int i = 0; i < kSteps; ++i) {
        const float a0 = kTau * static_cast<float>(i) / kSteps;
        const float a1 = kTau * static_cast<float>(i + 1) / kSteps;
        tris.append({centre, color});
        tris.append({{centre.x + std::cos(a0) * radius.x, centre.y + std::sin(a0) * radius.y}, color});
        tris.append({{centre.x + std::cos(a1) * radius.x, centre.y + std::sin(a1) * radius.y}, color});
    }
}

} // namespace

void SoldierView::draw(sf::RenderTarget &target, const Battle &battle, const SoldierLayer &layer, const CombatFx &fx,
                       const FigureSheet &figures, const SoldierAtlas &atlas, const MingFlags &flags, float alpha,
                       float animTime, float opacity) {
    soldiers_.clear();
    layer.layout(battle, alpha, soldiers_);
    std::stable_sort(soldiers_.begin(), soldiers_.end(),
                     [](const SoldierPose &left, const SoldierPose &right) { return left.pos.y < right.pos.y; });
    fx.drawGround(target, opacity);
    if (figures.ready()) {
        drawFigures(target, layer, figures, alpha, opacity);
    } else {
        drawFromAtlas(target, layer, atlas, opacity);
    }
    drawBanners(target, battle, atlas, flags, alpha, animTime, opacity);
    fx.drawAir(target, opacity);
}

void SoldierView::drawFigures(sf::RenderTarget &target, const SoldierLayer &layer, const FigureSheet &figures,
                              float alpha, float opacity) {
    sf::RenderStates states;
    states.texture = &figures.texture();
    // The sheet is premultiplied, so tints carry their alpha in every channel.
    states.blendMode = {sf::BlendMode::Factor::One, sf::BlendMode::Factor::OneMinusSrcAlpha};
    constexpr float kScale = 1.f / kFigurePixelsPerMeter;
    const auto level = [](float value) {
        return static_cast<std::uint8_t>(std::clamp(value, 0.f, 1.f) * 255.f + 0.5f);
    };

    struct Placed {
        const FigurePicture *picture = nullptr;
        bool mirrored = false;
        Vec2 pos{};
    };
    const auto place = [&](Figure figure, Clip clip, float moment, float facing, Vec2 pos) {
        const FigureView view = figureView(figureHeading(facing));
        return Placed{&figures.picture(figure, clip, figureFrame(clip, moment), view.view), view.mirrored, pos};
    };
    // One quad; lean and squash lay the picture down as a shadow away from the light.
    const auto append = [&](const Placed &item, sf::Color color, bool shadow) {
        const sf::Vector2f size{static_cast<float>(item.picture->rect.size.x),
                                static_cast<float>(item.picture->rect.size.y)};
        const sf::Vector2f t0{static_cast<float>(item.picture->rect.position.x),
                              static_cast<float>(item.picture->rect.position.y)};
        const auto corner = [&](float u, float v) {
            const float dx = (u * size.x - item.picture->anchor.x) * (item.mirrored ? -1.f : 1.f) * kScale;
            const float dy = (v * size.y - item.picture->anchor.y) * kScale;
            const sf::Vector2f at = shadow ? sf::Vector2f{item.pos.x + dx - dy * 0.62f, item.pos.y + dy * 0.34f}
                                           : sf::Vector2f{item.pos.x + dx, item.pos.y + dy};
            return sf::Vertex{at, color, {t0.x + u * size.x, t0.y + v * size.y}};
        };
        const sf::Vertex a = corner(0.f, 0.f);
        const sf::Vertex b = corner(1.f, 0.f);
        const sf::Vertex c = corner(1.f, 1.f);
        const sf::Vertex d = corner(0.f, 1.f);
        for (const sf::Vertex &vertex : {a, b, c, a, c, d}) {
            tris_.append(vertex);
        }
    };
    const auto shadowOf = [&](float strength) { return sf::Color{0, 0, 0, level(strength * 0.34f * opacity)}; };
    const auto tone = [&](float shade, float solid) {
        const std::uint8_t light = level(shade * solid * opacity);
        return sf::Color{light, light, light, level(solid * opacity)};
    };

    // Still bodies first; those still falling are drawn among the living.
    constexpr float kFallen = 0.97f;
    tris_.clear();
    std::vector<const FallenSoldier *> falling;
    const auto momentOf = [&](const FallenSoldier &body) {
        const float show = (body.age - (1.f - alpha) * kTickSeconds) / kShowRate;
        return std::clamp(show / clipInfo(body.clip).seconds, 0.f, 1.f);
    };
    for (const FallenSoldier &body : layer.bodies()) {
        if (momentOf(body) < kFallen) {
            falling.push_back(&body);
            continue;
        }
        append(place(body.figure, body.clip, 1.f, body.facing, body.pos),
               tone(body.shade * 0.86f, layer.bodyAlpha(body)), false);
    }
    const auto wayOf = [&](const FallenSoldier &body) {
        return body.pos - body.vel * ((1.f - alpha) * kTickSeconds / 0.6f);
    };
    for (const SoldierPose &soldier : soldiers_) {
        append(place(soldier.figure, soldier.clip, soldier.moment, soldier.facing, soldier.pos),
               shadowOf(soldier.alpha), true);
    }
    for (const FallenSoldier *body : falling) {
        append(place(body->figure, body->clip, momentOf(*body), body->facing, wayOf(*body)), shadowOf(0.8f), true);
    }
    std::stable_sort(falling.begin(), falling.end(),
                     [](const FallenSoldier *left, const FallenSoldier *right) { return left->pos.y < right->pos.y; });
    std::size_t next = 0;
    const auto dropBefore = [&](float y) {
        for (; next < falling.size() && falling[next]->pos.y <= y; ++next) {
            const FallenSoldier &body = *falling[next];
            append(place(body.figure, body.clip, momentOf(body), body.facing, wayOf(body)), tone(body.shade, 1.f),
                   false);
        }
    };
    for (const SoldierPose &soldier : soldiers_) {
        dropBefore(soldier.pos.y);
        append(place(soldier.figure, soldier.clip, soldier.moment, soldier.facing, soldier.pos),
               tone(soldier.shade * 0.96f, soldier.alpha), false);
    }
    dropBefore(1e9f);
    target.draw(tris_, states);
}

void SoldierView::drawFromAtlas(sf::RenderTarget &target, const SoldierLayer &layer, const SoldierAtlas &atlas,
                                float opacity) {
    const auto fadeTo = [opacity](float value) {
        return static_cast<std::uint8_t>(std::clamp(value * opacity, 0.f, 1.f) * 255.f + 0.5f);
    };
    tris_.clear();
    const float scale = kAtlasCellMeters / static_cast<float>(kAtlasCellPx);
    const sf::Vector2f size{kAtlasCellMeters, kAtlasCellMeters};
    for (const FallenSoldier &body : layer.bodies()) {
        const float half = kAtlasCellMeters * 0.5f;
        appendSprite(tris_, {body.pos.x - half, body.pos.y - half}, size,
                     SoldierAtlas::cell(atlasRow(body.side, body.kind, soldierDirection(body.facing)), kFrameFallen),
                     sf::Color{190, 190, 190, fadeTo(layer.bodyAlpha(body))});
    }
    for (const SoldierPose &soldier : soldiers_) {
        int frame = kFrameIdle;
        if (soldier.clip == Clip::Walk || soldier.clip == Clip::Run || soldier.clip == Clip::Flee) {
            frame = kFrameMove + std::min(kMoveFrames - 1, static_cast<int>(soldier.moment * kMoveFrames));
        } else if (soldier.clip == Clip::AttackA || soldier.clip == Clip::AttackB || soldier.clip == Clip::Sweep) {
            frame = kFrameStrike + (soldier.moment > 0.5f ? 1 : 0);
        }
        const auto shade = static_cast<std::uint8_t>(std::clamp(soldier.shade, 0.f, 1.f) * 255.f);
        appendSprite(tris_, {soldier.pos.x - kAtlasAnchorX * scale, soldier.pos.y - kAtlasAnchorY * scale}, size,
                     SoldierAtlas::cell(atlasRow(soldier.side, soldier.kind, soldierDirection(soldier.facing)), frame),
                     sf::Color{shade, shade, shade, fadeTo(soldier.alpha)});
    }
    sf::RenderStates states;
    states.texture = &atlas.texture();
    target.draw(tris_, states);
}

void SoldierView::drawBanners(sf::RenderTarget &target, const Battle &battle, const SoldierAtlas &atlas,
                              const MingFlags &flags, float alpha, float animTime, float opacity) {
    const auto alphaOf = [opacity](sf::Color color) {
        color.a = static_cast<std::uint8_t>(std::clamp(opacity, 0.f, 1.f) * static_cast<float>(color.a) + 0.5f);
        return color;
    };
    struct Placed {
        Banner banner;
        UnitId unit = kNoUnit;
    };
    std::vector<Placed> placed;
    for (const Unit &unit : battle.units()) {
        if (!shown(unit)) {
            continue;
        }
        const Banner banner = unitBanner(battle, unit, alpha, animTime);
        if (banner.kind != BannerKind::None) {
            placed.push_back({banner, unit.id});
        }
    }
    std::stable_sort(placed.begin(), placed.end(),
                     [](const Placed &left, const Placed &right) { return left.banner.base.y < right.banner.base.y; });

    sf::VertexArray poles(sf::PrimitiveType::Triangles);
    sf::VertexArray cloths(sf::PrimitiveType::Triangles);
    tris_.clear();
    const sf::Color steel = alphaOf({0xcf, 0xc8, 0xb8});
    const sf::Color tassel = alphaOf({0xc8, 0x32, 0x1e});
    const sf::Color wood = alphaOf({0x4a, 0x36, 0x24});
    for (const Placed &item : placed) {
        const Banner &banner = item.banner;
        const float x = banner.base.x;
        const float y = banner.base.y;
        const float top = y - kBannerPole;
        poles.append({{x - 0.25f, top}, wood});
        poles.append({{x + 0.25f, top}, wood});
        poles.append({{x + 0.25f, y}, wood});
        poles.append({{x - 0.25f, top}, wood});
        poles.append({{x + 0.25f, y}, wood});
        poles.append({{x - 0.25f, y}, wood});
        if (banner.kind == BannerKind::Ming || banner.kind == BannerKind::MingStandard) {
            // Spear tip and red tassel at the top of the pole, then the cloth from the pole; its free edge waves.
            poles.append({{x, top - 2.2f}, steel});
            poles.append({{x - 0.45f, top - 0.2f}, steel});
            poles.append({{x + 0.45f, top - 0.2f}, steel});
            appendDisc(poles, {x, top + 0.15f}, {0.6f, 0.45f}, tassel);
            const bool standard = banner.kind == BannerKind::MingStandard;
            const float w = standard ? kMingStandardWidth : kMingPennantWidth;
            const float h = standard ? kMingStandardHeight : kMingPennantHeight;
            const sf::IntRect cell = standard ? mingStandardRect() : mingPennantRect(mingPennantVariant(item.unit));
            const sf::Vector2f cloth[4] = {{x + 0.25f, top + 0.4f},
                                           {x + 0.25f + w, top + 0.4f + banner.sway},
                                           {x + 0.25f + w, top + 0.4f + h + banner.sway},
                                           {x + 0.25f, top + 0.4f + h}};
            appendQuad(cloths, cloth, cell, alphaOf(sf::Color::White));
        } else {
            // A tall sashimono hanging from a crossbar; the bottom swings.
            const float w = kJpBannerWidth;
            const float h = kJpBannerHeight;
            const int column =
                banner.kind == BannerKind::JpVanguard ? kAtlasJpVanguardBannerColumn : kAtlasJpMainBannerColumn;
            const sf::Vector2f cloth[4] = {{x + 0.25f, top + 0.3f},
                                           {x + 0.25f + w, top + 0.3f},
                                           {x + 0.25f + w + banner.sway * 0.6f, top + 0.3f + h},
                                           {x + 0.25f + banner.sway * 0.6f, top + 0.3f + h}};
            appendQuad(tris_, cloth, SoldierAtlas::cell(kAtlasExtraRow, column), alphaOf(sf::Color::White));
        }
    }
    target.draw(poles);
    sf::RenderStates states;
    states.texture = &atlas.texture();
    target.draw(tris_, states);
    sf::RenderStates clothStates;
    clothStates.texture = &flags.texture();
    target.draw(cloths, clothStates);

    // Japanese crests over their cloths: Tachibana on the vanguard, Kobayakawa on the main body.
    sf::VertexArray crests(sf::PrimitiveType::Triangles);
    const sf::Color ink = alphaOf({0x1b, 0x1b, 0x1f});
    for (const Placed &item : placed) {
        const Banner &banner = item.banner;
        if (banner.kind != BannerKind::JpVanguard && banner.kind != BannerKind::JpMain) {
            continue;
        }
        const float top = banner.base.y - kBannerPole + 0.3f;
        const sf::Vector2f centre{banner.base.x + 0.25f + kJpBannerWidth * 0.5f + banner.sway * 0.15f,
                                  top + kJpBannerHeight * 0.28f};
        const float radius = kJpBannerWidth * 0.4f;
        if (banner.kind == BannerKind::JpVanguard) {
            appendGionMamori(crests, centre, radius, ink);
        } else {
            appendMitsudomoe(crests, centre, radius, ink);
        }
    }
    target.draw(crests);
}

} // namespace tq
