#include "app/MapView.h"

#include "app/MapTiles.h"
#include "app/TextCache.h"
#include "app/Viewport.h"
#include "core/rules/Terrain.h"

#include <SFML/Graphics/ConvexShape.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace tq {
namespace {

constexpr float kPi = 3.14159265f;

sf::Color rgba(int r, int g, int b, float a) {
    return {static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g), static_cast<std::uint8_t>(b),
            static_cast<std::uint8_t>(std::clamp(a, 0.f, 1.f) * 255.f + 0.5f)};
}

sf::Texture makeBlob() {
    constexpr unsigned n = 64;
    sf::Image image({n, n}, sf::Color::Transparent);
    const float center = (n - 1) * 0.5f;
    for (unsigned y = 0; y < n; ++y) {
        for (unsigned x = 0; x < n; ++x) {
            const float dist = std::hypot(static_cast<float>(x) - center, static_cast<float>(y) - center) / center;
            if (dist >= 1.f) {
                continue;
            }
            const float alpha = 1.f - dist;
            image.setPixel({x, y}, sf::Color(255, 255, 255, static_cast<std::uint8_t>(alpha * 255.f + 0.5f)));
        }
    }
    return sf::Texture(image);
}

void drawBlob(sf::RenderTarget &target, const sf::Texture &blob, sf::Vector2f center, float radius, sf::Color color) {
    sf::Sprite sprite(blob);
    const sf::Vector2u size = blob.getSize();
    sprite.setOrigin({size.x * 0.5f, size.y * 0.5f});
    sprite.setPosition(center);
    sprite.setScale({(2.f * radius) / static_cast<float>(size.x), (2.f * radius) / static_cast<float>(size.y)});
    sprite.setColor(color);
    target.draw(sprite);
}

void appendLine(sf::VertexArray &lines, sf::Vector2f a, sf::Vector2f b, sf::Color color) {
    lines.append(sf::Vertex{a, color});
    lines.append(sf::Vertex{b, color});
}

Vec2 quadratic(Vec2 a, Vec2 control, Vec2 end, float t) {
    const float u = 1.f - t;
    return a * (u * u) + control * (2.f * u * t) + end * (t * t);
}

std::vector<Vec2> smoothRoad(const std::vector<Vec2> &pts) {
    std::vector<Vec2> out;
    if (pts.empty()) {
        return out;
    }
    out.push_back(pts.front());
    if (pts.size() == 1) {
        return out;
    }
    Vec2 current = pts.front();
    for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
        const Vec2 mid = (pts[i] + pts[i + 1]) * 0.5f;
        for (int s = 1; s <= 12; ++s) {
            out.push_back(quadratic(current, pts[i], mid, static_cast<float>(s) / 12.f));
        }
        current = mid;
    }
    out.push_back(pts.back());
    return out;
}

void appendStrip(sf::VertexArray &triangles, const std::vector<Vec2> &pts, float width, sf::Color color) {
    if (pts.size() < 2) {
        return;
    }
    const float half = width * 0.5f;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        Vec2 dir = pts[i + 1] - pts[i];
        const float len = std::hypot(dir.x, dir.y);
        if (len < 1e-4f) {
            continue;
        }
        dir = {dir.x / len, dir.y / len};
        const Vec2 n{-dir.y * half, dir.x * half};
        const sf::Vector2f a{pts[i].x + n.x, pts[i].y + n.y};
        const sf::Vector2f b{pts[i].x - n.x, pts[i].y - n.y};
        const sf::Vector2f c{pts[i + 1].x + n.x, pts[i + 1].y + n.y};
        const sf::Vector2f d{pts[i + 1].x - n.x, pts[i + 1].y - n.y};
        triangles.append(sf::Vertex{a, color});
        triangles.append(sf::Vertex{b, color});
        triangles.append(sf::Vertex{c, color});
        triangles.append(sf::Vertex{c, color});
        triangles.append(sf::Vertex{b, color});
        triangles.append(sf::Vertex{d, color});
    }
}

void drawDashed(sf::RenderTarget &target, const std::vector<Vec2> &pts, float on, float off, float thickness,
                sf::Color color) {
    if (pts.size() < 2) {
        return;
    }
    float phase = 0.f;
    bool drawing = true;
    std::vector<Vec2> segment;
    segment.push_back(pts.front());
    auto flush = [&] {
        if (segment.size() >= 2) {
            sf::VertexArray triangles(sf::PrimitiveType::Triangles);
            appendStrip(triangles, segment, thickness, color);
            target.draw(triangles);
        }
        segment.clear();
    };
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
        Vec2 a = pts[i];
        const Vec2 b = pts[i + 1];
        Vec2 delta = b - a;
        float remain = std::hypot(delta.x, delta.y);
        if (remain < 1e-4f) {
            continue;
        }
        delta = {delta.x / remain, delta.y / remain};
        while (remain > 1e-4f) {
            const float limit = drawing ? on : off;
            const float step = std::min(remain, limit - phase);
            a = a + delta * step;
            remain -= step;
            phase += step;
            if (drawing) {
                segment.push_back(a);
            }
            if (phase >= limit - 1e-4f) {
                if (drawing) {
                    flush();
                }
                drawing = !drawing;
                phase = 0.f;
                if (drawing) {
                    segment.push_back(a);
                }
            }
        }
    }
    if (drawing) {
        flush();
    }
}

// Light from the north-west on a dome: a pale lit side, a dark side that falls into a shadow at the foot. Strong enough
// to read as height at every zoom.
void appendRelief(sf::RenderTarget &target, const Ellipse &hill) {
    constexpr int kSpokes = 64;
    constexpr int kRings = 14;
    constexpr float kReach = 1.08f;
    const auto shade = [](float r, float angle) {
        // The dome is steepest near the foot; the shade fades to nothing just outside it.
        const float steep = std::sin(std::clamp(r, 0.f, 1.f) * kPi * 0.62f);
        const float foot = std::clamp((kReach - r) / (kReach - 0.92f), 0.f, 1.f);
        const float light = std::cos(angle + kPi * 0.75f) * steep * foot;
        return light > 0.f ? rgba(255, 248, 222, light * 0.5f) : rgba(30, 42, 38, -light * 0.46f);
    };
    const auto at = [&](float r, float angle) {
        return sf::Vector2f{hill.cx + std::cos(angle) * hill.rx * r, hill.cy + std::sin(angle) * hill.ry * r};
    };
    sf::VertexArray tris(sf::PrimitiveType::Triangles);
    for (int ring = 0; ring < kRings; ++ring) {
        const float inner = kReach * static_cast<float>(ring) / kRings;
        const float outer = kReach * static_cast<float>(ring + 1) / kRings;
        for (int spoke = 0; spoke < kSpokes; ++spoke) {
            const float a = 2.f * kPi * static_cast<float>(spoke) / kSpokes;
            const float b = 2.f * kPi * static_cast<float>(spoke + 1) / kSpokes;
            const sf::Vertex corners[4] = {{at(inner, a), shade(inner, a)},
                                           {at(outer, a), shade(outer, a)},
                                           {at(outer, b), shade(outer, b)},
                                           {at(inner, b), shade(inner, b)}};
            for (const int index : {0, 1, 2, 0, 2, 3}) {
                tris.append(corners[index]);
            }
        }
    }
    target.draw(tris);
}

// Smooth random hills and hollows, 0 to 1, the same for every tile.
float groundNoise(Vec2 at, float size) {
    const auto corner = [](int x, int y) {
        std::uint32_t n = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u;
        n = (n ^ (n >> 13)) * 1274126177u;
        return static_cast<float>((n ^ (n >> 16)) & 0xffffu) / 65535.f;
    };
    const float fx = at.x / size;
    const float fy = at.y / size;
    const int x = static_cast<int>(std::floor(fx));
    const int y = static_cast<int>(std::floor(fy));
    const auto ease = [](float t) { return t * t * (3.f - 2.f * t); };
    const float u = ease(fx - static_cast<float>(x));
    const float v = ease(fy - static_cast<float>(y));
    const float low = corner(x, y) + (corner(x + 1, y) - corner(x, y)) * u;
    const float high = corner(x, y + 1) + (corner(x + 1, y + 1) - corner(x, y + 1)) * u;
    return low + (high - low) * v;
}

// The look of a ridge, not its rule: the foot wanders a little either side of the half width, and peaks rise along the
// crest.
float ridgeLook(const MapDef &map, Vec2 at) {
    float height = 0.f;
    for (const RidgeDef &ridge : map.ridges) {
        const float foot = ridge.halfWidth * (0.86f + 0.34f * groundNoise(at, 46.f));
        const float rise = 1.f - distanceToRidge(ridge, at) / foot;
        if (rise > 0.f) {
            const float peaks = 0.55f + 0.6f * groundNoise(at, 88.f) + 0.25f * groundNoise(at, 27.f);
            height = std::max(height, foot * std::pow(rise, 0.8f) * peaks);
        }
    }
    return height;
}

// Steep wooded heights: dark pine slopes lit from the north-west, so they read as walls beside the soft round hills.
void drawRidges(sf::RenderTarget &target, const MapDef &map, MapRng &rng) {
    if (map.ridges.empty()) {
        return;
    }
    constexpr float kStep = 6.f;
    const auto ink = [&](Vec2 at) {
        const float here = ridgeLook(map, at);
        if (here <= 0.f) {
            return rgba(44, 62, 48, 0.f);
        }
        const float dx = (ridgeLook(map, at + Vec2{kStep, 0.f}) - ridgeLook(map, at - Vec2{kStep, 0.f})) / kStep;
        const float dy = (ridgeLook(map, at + Vec2{0.f, kStep}) - ridgeLook(map, at - Vec2{0.f, kStep})) / kStep;
        const float light = std::clamp((dx + dy) * 0.42f, -1.f, 1.f);
        const float lit = 0.5f + 0.5f * light;
        const auto mix = [&](float dark, float pale) { return static_cast<int>(dark + (pale - dark) * lit); };
        return rgba(mix(30.f, 168.f), mix(44.f, 172.f), mix(38.f, 128.f), std::clamp(here / 14.f, 0.f, 0.86f));
    };
    for (const RidgeDef &ridge : map.ridges) {
        for (std::size_t i = 0; i + 1 < ridge.points.size(); ++i) {
            const Vec2 a = ridge.points[i];
            const Vec2 b = ridge.points[i + 1];
            const float reach = ridge.halfWidth * 1.25f;
            const float x0 = std::floor((std::min(a.x, b.x) - reach) / kStep) * kStep;
            const float y0 = std::floor((std::min(a.y, b.y) - reach) / kStep) * kStep;
            sf::VertexArray slopes(sf::PrimitiveType::Triangles);
            for (float y = y0; y < std::max(a.y, b.y) + reach; y += kStep) {
                for (float x = x0; x < std::max(a.x, b.x) + reach; x += kStep) {
                    const Vec2 middle{x + kStep * 0.5f, y + kStep * 0.5f};
                    // Each square belongs to the nearest stretch alone, so joints are not painted twice.
                    const float mine = distanceToSegment(middle, a, b);
                    if (mine > reach || mine > distanceToRidge(ridge, middle) + 0.01f) {
                        continue;
                    }
                    const Vec2 corners[4] = {{x, y}, {x + kStep, y}, {x + kStep, y + kStep}, {x, y + kStep}};
                    sf::Color colors[4];
                    for (std::size_t c = 0; c < 4; ++c) {
                        colors[c] = ink(corners[c]);
                    }
                    for (const std::size_t c : {0u, 1u, 2u, 0u, 2u, 3u}) {
                        slopes.append({{corners[c].x, corners[c].y}, colors[c]});
                    }
                }
            }
            target.draw(slopes);
            // Short brush strokes down the slopes, as on the old maps.
            sf::VertexArray strokes(sf::PrimitiveType::Triangles);
            const Vec2 along = b - a;
            const float length = std::hypot(along.x, along.y);
            for (int n = 0; n < static_cast<int>(length * ridge.halfWidth / 170.f); ++n) {
                const Vec2 side{-along.y / length, along.x / length};
                const float off = (rng() * 2.f - 1.f) * ridge.halfWidth * 0.8f;
                const Vec2 from = a + along * rng() + side * off;
                const Vec2 down = side * (off < 0.f ? -1.f : 1.f);
                const float reachDown = 7.f + rng() * 12.f;
                const Vec2 to = from + down * reachDown + Vec2{(rng() - 0.5f) * 6.f, 4.f};
                appendStrip(strokes, {from, to}, 1.1f, rgba(20, 26, 22, 0.16f + rng() * 0.16f));
            }
            target.draw(strokes);
        }
    }
}

std::vector<MapTile> makeTiles(float width, float height, float pixelsPerMeter) {
    std::vector<MapTile> tiles;
    for (const Aabb &area : mapTiles(width, height, pixelsPerMeter)) {
        MapTile tile;
        tile.area = area;
        tile.texture = std::make_unique<sf::RenderTexture>();
        const sf::Vector2u size{static_cast<unsigned>(std::ceil(area.w * pixelsPerMeter)),
                                static_cast<unsigned>(std::ceil(area.h * pixelsPerMeter))};
        if (!tile.texture->resize(size)) {
            throw std::runtime_error("could not create the map texture");
        }
        tile.texture->setSmooth(true);
        tile.texture->setView(sf::View({area.x + area.w * 0.5f, area.y + area.h * 0.5f}, {area.w, area.h}));
        tiles.push_back(std::move(tile));
    }
    return tiles;
}

void drawTiles(sf::RenderTarget &target, const std::vector<MapTile> &tiles, const sf::RenderStates &states) {
    for (const MapTile &tile : tiles) {
        sf::Sprite sprite(tile.texture->getTexture());
        const sf::Vector2u size = tile.texture->getSize();
        sprite.setPosition({tile.area.x, tile.area.y});
        sprite.setScale({tile.area.w / static_cast<float>(size.x), tile.area.h / static_cast<float>(size.y)});
        target.draw(sprite, states);
    }
}

enum class Baseline { Alphabetic, Middle };

void drawLabel(sf::RenderTarget &target, const sf::Font &font, std::string_view text, float size, Vec2 pos,
               sf::Color color, TextAlign align, Baseline baseline, bool bold) {
    const long rounded = std::lround(size * kLabelPixelsPerMeter);
    const unsigned pixels = rounded > 1 ? static_cast<unsigned>(rounded) : 1;
    const sf::FloatRect bounds = textBounds(font, pixels, bold, text);
    float originX = bounds.position.x;
    if (align == TextAlign::Center) {
        originX = bounds.position.x + bounds.size.x * 0.5f;
    }
    float originY = static_cast<float>(pixels);
    if (baseline == Baseline::Middle) {
        originY = bounds.position.y + bounds.size.y * 0.5f;
    }
    drawText(target, font, pixels, bold, text, color, {pos.x, pos.y}, {originX, originY},
             {1.f / kLabelPixelsPerMeter, 1.f / kLabelPixelsPerMeter});
}

void drawDashedRect(sf::RenderTarget &target, const Aabb &box, float on, float off, float thickness, sf::Color color) {
    const std::vector<Vec2> pts = {
        {box.x, box.y}, {box.x + box.w, box.y}, {box.x + box.w, box.y + box.h}, {box.x, box.y + box.h}, {box.x, box.y},
    };
    drawDashed(target, pts, on, off, thickness, color);
}

} // namespace

void MapView::build(const ScenarioDef &scenario, const StringTable &strings, const sf::Font &titleFont,
                    bool titleBold) {
    map_ = scenario.map;
    exit_ = scenario.exit.rect;
    exitLabel_ = strings.text("ui.exit");
    titleFont_ = &titleFont;
    titleBold_ = titleBold;
    blob_ = makeBlob();
    base_ = makeTiles(map_.width, map_.height, mapPixelsPerMeter(map_.width, map_.height));
    scars_ = makeTiles(map_.width, map_.height, mapPixelsPerMeter(map_.width, map_.height));
    // Every tile paints the whole map from the same seed and keeps its own part of it.
    for (const MapTile &tile : base_) {
        paintBase(*tile.texture, strings, titleFont, titleBold);
        tile.texture->display();
        if (!tile.texture->generateMipmap()) {
            std::cerr << "map mipmap failed\n";
        }
    }
    clearScars();
    detail_.build(map_, exit_, paddyDetails_);
}

void MapView::clearScars() {
    for (const MapTile &tile : scars_) {
        tile.texture->clear(sf::Color::Transparent);
        tile.texture->display();
    }
    scarRng_.seed(kScarSeed);
}

void MapView::paintBase(sf::RenderTarget &target, const StringTable &strings, const sf::Font &titleFont,
                        bool titleBold) {
    const float w = map_.width;
    const float h = map_.height;
    MapRng rng(1593);
    paddyDetails_.clear();

    sf::VertexArray silk(sf::PrimitiveType::Triangles, 6);
    const sf::Color c0{0xeb, 0xdf, 0xc2};
    const sf::Color c1{0xdd, 0xcd, 0xa9};
    silk[0] = {{0.f, 0.f}, c0};
    silk[1] = {{w, 0.f}, rgba(0xe4, 0xd6, 0xb6, 1.f)};
    silk[2] = {{w, h}, c1};
    silk[3] = {{0.f, 0.f}, c0};
    silk[4] = {{w, h}, c1};
    silk[5] = {{0.f, h}, rgba(0xe4, 0xd6, 0xb6, 1.f)};
    target.clear(c0);
    target.draw(silk);

    const int stains = std::max(16, static_cast<int>(std::lround(16.f * w * h / (kZoomFieldW * kZoomFieldH))));
    for (int i = 0; i < stains; ++i) {
        const float x = rng() * w;
        const float y = rng() * h;
        const float r = 60.f + rng() * 190.f;
        drawBlob(target, blob_, {x, y}, r, rgba(140, 105, 60, 0.07f));
    }

    sf::VertexArray grain(sf::PrimitiveType::Lines);
    for (float y = 0.f; y < h; y += 3.f) {
        const sf::Color color = rgba(120, 95, 60, 0.025f + rng() * 0.04f);
        appendLine(grain, {0.f, y + rng()}, {w, y + rng()}, color);
    }
    for (float x = 0.f; x < w; x += 4.f) {
        const sf::Color color = rgba(255, 250, 235, 0.03f + rng() * 0.05f);
        appendLine(grain, {x, 0.f}, {x + rng() * 2.f, h}, color);
    }
    target.draw(grain);

    for (const Aabb &paddy : map_.paddies) {
        const auto jitter = [&] { return (rng() - 0.5f) * 8.f; };
        sf::ConvexShape quad(4);
        quad.setPoint(0, {paddy.x + jitter(), paddy.y + jitter()});
        quad.setPoint(1, {paddy.x + paddy.w + jitter(), paddy.y + jitter()});
        quad.setPoint(2, {paddy.x + paddy.w + jitter(), paddy.y + paddy.h + jitter()});
        quad.setPoint(3, {paddy.x + jitter(), paddy.y + paddy.h + jitter()});
        PaddyDetail recorded;
        for (std::size_t i = 0; i < 4; ++i) {
            const auto p = quad.getPoint(i);
            recorded.quad[i] = {p.x, p.y};
        }
        quad.setFillColor(rgba(138, 158, 118, 0.36f));
        quad.setOutlineThickness(0.f);
        target.draw(quad);

        sf::VertexArray bunds(sf::PrimitiveType::Lines);
        const sf::Color bund = rgba(78, 88, 54, 0.42f);
        for (float gx = paddy.x + 16.f; gx < paddy.x + paddy.w; gx += 22.f + rng() * 8.f) {
            appendLine(bunds, {gx, paddy.y - 4.f}, {gx + (rng() - 0.5f) * 6.f, paddy.y + paddy.h + 4.f}, bund);
        }
        for (float gy = paddy.y + 14.f; gy < paddy.y + paddy.h; gy += 20.f + rng() * 8.f) {
            appendLine(bunds, {paddy.x - 4.f, gy}, {paddy.x + paddy.w + 4.f, gy + (rng() - 0.5f) * 6.f}, bund);
        }
        for (std::size_t i = 0; i < bunds.getVertexCount(); i += 2) {
            const auto a = bunds[i].position, b = bunds[i + 1].position;
            recorded.bunds.push_back({{a.x, a.y}, {b.x, b.y}});
        }
        paddyDetails_.push_back(std::move(recorded));
        const sf::Color glint = rgba(250, 248, 232, 0.4f);
        const int glints = static_cast<int>(paddy.w * paddy.h / 450.f);
        for (int i = 0; i < glints; ++i) {
            const float px = paddy.x + rng() * paddy.w;
            const float py = paddy.y + rng() * paddy.h;
            appendLine(bunds, {px, py}, {px + 4.f + rng() * 5.f, py}, glint);
        }
        target.draw(bunds);
        quad.setFillColor(sf::Color::Transparent);
        quad.setOutlineColor(rgba(60, 66, 44, 0.5f));
        quad.setOutlineThickness(1.f);
        target.draw(quad);
    }

    for (const Ellipse &hill : map_.hills) {
        sf::RenderStates states;
        states.transform.translate({hill.cx, hill.cy});
        states.transform.scale({1.f, hill.ry / hill.rx});
        {
            sf::Sprite sprite(blob_);
            const sf::Vector2u size = blob_.getSize();
            sprite.setOrigin({size.x * 0.5f, size.y * 0.5f});
            sprite.setPosition({0.f, -hill.rx * 0.2f});
            sprite.setScale(
                {(2.f * hill.rx) / static_cast<float>(size.x), (2.f * hill.rx) / static_cast<float>(size.y)});
            sprite.setColor(rgba(70, 120, 96, 0.44f));
            target.draw(sprite, states);
            sprite.setPosition({0.f, -hill.rx * 0.25f});
            sprite.setScale({(2.f * hill.rx * 0.55f) / static_cast<float>(size.x),
                             (2.f * hill.rx * 0.55f) / static_cast<float>(size.y)});
            sprite.setColor(rgba(50, 94, 126, 0.32f));
            target.draw(sprite, states);
        }
        appendRelief(target, hill);
        for (const float k : {0.96f, 0.74f, 0.52f, 0.3f}) {
            const sf::Color stroke = rgba(42, 34, 27, 0.34f + 0.2f * (1.f - k));
            sf::VertexArray contour(sf::PrimitiveType::Triangles);
            float a = rng() * kPi * 2.f;
            const float end = a + kPi * 2.f;
            while (a < end) {
                const float len = 0.4f + rng() * 0.9f;
                sf::Vector2f prev{};
                bool first = true;
                for (float t = a; t < std::min(end, a + len); t += 0.05f) {
                    const float jj = 1.f + (rng() - 0.5f) * 0.03f;
                    const sf::Vector2f p{hill.cx + std::cos(t) * hill.rx * k * jj,
                                         hill.cy + std::sin(t) * hill.ry * k * jj};
                    if (!first) {
                        appendStrip(contour, {{prev.x, prev.y}, {p.x, p.y}}, 0.9f, stroke);
                    }
                    prev = p;
                    first = false;
                }
                a += len + 0.12f + rng() * 0.3f;
            }
            target.draw(contour);
        }
        sf::VertexArray ticks(sf::PrimitiveType::Lines);
        const int n = static_cast<int>(std::floor(hill.rx * hill.ry / 650.f));
        const sf::Color tick = rgba(42, 34, 27, 0.16f);
        for (int i = 0; i < n; ++i) {
            const float t = rng() * kPi * 2.f;
            const float rr = std::sqrt(rng()) * 0.9f;
            const float x = hill.cx + std::cos(t) * hill.rx * rr;
            const float y = hill.cy + std::sin(t) * hill.ry * rr;
            appendLine(ticks, {x, y}, {x - 4.f - rng() * 5.f, y + 3.f + rng() * 4.f}, tick);
        }
        target.draw(ticks);
    }

    drawRidges(target, map_, rng);

    const std::vector<Vec2> road = smoothRoad(map_.road.points);
    {
        sf::VertexArray band(sf::PrimitiveType::Triangles);
        appendStrip(band, road, 22.f, rgba(168, 126, 72, 0.34f));
        target.draw(band);
        drawDashed(target, road, 6.f, 7.f, 1.f, rgba(60, 45, 30, 0.38f));
    }

    {
        const Vec2 s = map_.postStation;
        sf::RectangleShape shadow({26.f, 12.f});
        shadow.setPosition({s.x - 13.f, s.y - 2.f});
        shadow.setFillColor(rgba(42, 34, 27, 0.12f));
        shadow.setOutlineColor(rgba(42, 34, 27, 0.75f));
        shadow.setOutlineThickness(1.3f);
        target.draw(shadow);
        sf::VertexArray roof(sf::PrimitiveType::LineStrip);
        const sf::Color roofInk = rgba(42, 34, 27, 0.75f);
        const Vec2 left{-19.f, -1.f};
        const Vec2 leftCtrl{-12.f, -4.f};
        const Vec2 ridgeL{-9.f, -11.f};
        const Vec2 ridgeR{9.f, -11.f};
        const Vec2 rightCtrl{12.f, -4.f};
        const Vec2 right{19.f, -1.f};
        for (int i = 0; i <= 8; ++i) {
            const Vec2 p = quadratic(left, leftCtrl, ridgeL, static_cast<float>(i) / 8.f);
            roof.append({{s.x + p.x, s.y + p.y}, roofInk});
        }
        roof.append({{s.x + ridgeR.x, s.y + ridgeR.y}, roofInk});
        for (int i = 1; i <= 8; ++i) {
            const Vec2 p = quadratic(ridgeR, rightCtrl, right, static_cast<float>(i) / 8.f);
            roof.append({{s.x + p.x, s.y + p.y}, roofInk});
        }
        target.draw(roof);
        sf::RectangleShape door({6.f, 7.f});
        door.setPosition({s.x - 3.f, s.y + 3.f});
        door.setFillColor(rgba(42, 34, 27, 0.7f));
        target.draw(door);
    }

    const sf::Color ink = rgba(42, 34, 27, 0.82f);
    const sf::Color faint = rgba(42, 34, 27, 0.55f);
    for (const MapLabel &label : map_.labels) {
        drawLabel(target, titleFont, strings.text(label.key), label.size, label.pos, label.faint ? faint : ink,
                  label.align, Baseline::Alphabetic, titleBold);
    }

    // The north seal and the scale keep their size on the whole-map view, however large the map is.
    const float k = mapMarkScale(w, h);
    sf::RectangleShape seal({38.f * k, 38.f * k});
    seal.setPosition({22.f * k, 22.f * k});
    seal.setFillColor(sf::Color(0xa8, 0x38, 0x2a));
    target.draw(seal);
    sf::RectangleShape ring({30.f * k, 30.f * k});
    ring.setPosition({26.f * k, 26.f * k});
    ring.setFillColor(sf::Color::Transparent);
    ring.setOutlineColor(rgba(236, 226, 200, 0.85f));
    ring.setOutlineThickness(1.5f * k);
    target.draw(ring);
    drawLabel(target, titleFont, strings.text("ui.north"), 28.f * k, {41.f * k, 42.f * k}, sf::Color(0xef, 0xe5, 0xcb),
              TextAlign::Center, Baseline::Middle, titleBold);

    // The bar is 160 m long on every map; its label names that length.
    sf::VertexArray scale(sf::PrimitiveType::Triangles);
    const sf::Color scaleInk = rgba(42, 34, 27, 0.8f);
    const float base = h - 30.f * k;
    const float left = 30.f * k;
    const float thin = 0.35f * k;
    appendStrip(scale, {{left, base}, {left + 160.f, base}}, thin, scaleInk);
    appendStrip(scale, {{left, base - 6.f * k}, {left, base + 6.f * k}}, thin, scaleInk);
    appendStrip(scale, {{left + 80.f, base - 4.f * k}, {left + 80.f, base + 4.f * k}}, thin, scaleInk);
    appendStrip(scale, {{left + 160.f, base - 6.f * k}, {left + 160.f, base + 6.f * k}}, thin, scaleInk);
    target.draw(scale);
    drawLabel(target, titleFont, strings.text("ui.scale"), 18.f * k, {left + 160.f + 8.f * k, base + 6.f * k}, ink,
              TextAlign::Left, Baseline::Alphabetic, titleBold);
}

void MapView::addScar(Vec2 pos, float ratio) {
    std::uniform_real_distribution<float> unit(0.f, 1.f);
    for (int i = 0; i < 4; ++i) {
        const float px = pos.x + (unit(scarRng_) - 0.5f) * 20.f;
        const float py = pos.y + (unit(scarRng_) - 0.5f) * 14.f;
        const float rr = 6.f + unit(scarRng_) * 8.f * std::min(2.f, ratio);
        // Churned paddy mud stays much darker than scuffed earth.
        const bool wet = terrainAt(map_, {px, py}) == Terrain::Paddy;
        for (const MapTile &tile : scars_) {
            if (px + rr < tile.area.x || px - rr > tile.area.x + tile.area.w || py + rr < tile.area.y ||
                py - rr > tile.area.y + tile.area.h) {
                continue;
            }
            drawBlob(*tile.texture, blob_, {px, py}, rr, wet ? rgba(52, 40, 24, 0.22f) : rgba(92, 62, 36, 0.08f));
            tile.texture->display();
        }
    }
}

void MapView::drawExit(Window &window, float timeSec) const {
    const float a = 0.5f + 0.5f * std::sin(timeSec * 3.f);
    sf::RectangleShape fill({exit_.w, exit_.h});
    fill.setPosition({exit_.x, exit_.y});
    fill.setFillColor(rgba(207, 170, 92, 0.14f + 0.1f * a));
    window.draw(fill);
    const ScreenRect field = battlefieldRect();
    const float sc = zoomScale(field, map_.width, map_.height);
    Aabb inner{exit_.x + 1.f, exit_.y + 1.f, exit_.w - 2.f, exit_.h - 2.f};
    drawDashedRect(window.target(), inner, 8.f / sc, 5.f / sc, 1.6f / sc, rgba(156, 124, 63, 0.9f));
    if (titleFont_) {
        drawLabel(window.target(), *titleFont_, exitLabel_, 24.f,
                  {exit_.x + exit_.w * 0.5f, exit_.y + exit_.h * 0.5f + 2.f}, rgba(42, 34, 27, 0.85f),
                  TextAlign::Center, Baseline::Middle, titleBold_);
    }
}

void MapView::drawPlan(sf::RenderTarget &target, const sf::Transform &place) const {
    sf::RenderStates states;
    states.transform = place;
    drawTiles(target, base_, states);
}

void MapView::draw(Window &window, float timeSec, bool exitOpen, float blend) const {
    const float sc = std::max(window.pixelsPerMeter(), 1e-3f);
    sf::RectangleShape ground({map_.width + 18.f, map_.height + 18.f});
    ground.setPosition({-9.f, -9.f});
    ground.setFillColor(sf::Color(0x10, 0x0a, 0x08));
    window.draw(ground);

    sf::RectangleShape frame({map_.width + 10.f, map_.height + 10.f});
    frame.setPosition({-5.f, -5.f});
    frame.setFillColor(sf::Color::Transparent);
    frame.setOutlineColor(sf::Color(0x9c, 0x7c, 0x3f));
    frame.setOutlineThickness(1.2f / sc);
    window.draw(frame);

    drawTiles(window.target(), base_, {});
    detail_.drawGround(window.target(), blend);
    drawTiles(window.target(), scars_, {});

    detail_.drawTrees(window.target(), blend);
    if (exitOpen) {
        drawExit(window, timeSec);
    }
}

} // namespace tq
