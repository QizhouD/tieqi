#include "Render.h"

#include "app/FigureClips.h"

#include <limits>

namespace figures {
namespace {

constexpr int kSuper = 3;
constexpr int kTile = 12;
constexpr float kMelt = 0.05f;
constexpr V kInk{0.105f, 0.085f, 0.075f};

float hash(int x, int y, int z) {
    auto h = static_cast<std::uint32_t>(x * 374761393 + y * 668265263 + z * 1274126177);
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.f;
}

float noise(V p) {
    const auto fl = [](float v) { return static_cast<int>(std::floor(v)); };
    const int x = fl(p.x);
    const int y = fl(p.y);
    const int z = fl(p.z);
    const float fx = smooth(p.x - static_cast<float>(x));
    const float fy = smooth(p.y - static_cast<float>(y));
    const float fz = smooth(p.z - static_cast<float>(z));
    const auto layer = [&](int k) {
        return mix(mix(hash(x, y, k), hash(x + 1, y, k), fx), mix(hash(x, y + 1, k), hash(x + 1, y + 1, k), fx), fy);
    };
    return mix(layer(z), layer(z + 1), fz);
}

struct Hit {
    float distance = std::numeric_limits<float>::max();
    int solid = -1;
};

// The solids listed for a tile, in group order.
Hit field(const Model &model, const std::vector<int> &list, V p) {
    Hit best;
    float groupDistance = std::numeric_limits<float>::max();
    float groupNearest = std::numeric_limits<float>::max();
    int groupSolid = -1;
    int group = -1;
    const auto close = [&] {
        if (groupDistance < best.distance) {
            best = {groupDistance, groupSolid};
        }
    };
    for (const int index : list) {
        const Solid &solid = model.solids[static_cast<std::size_t>(index)];
        const float d = solid.distance(p);
        if (solid.group != group) {
            close();
            group = solid.group;
            groupDistance = groupNearest = d;
            groupSolid = index;
            continue;
        }
        const float h = std::max(kMelt - std::abs(groupDistance - d), 0.f) / kMelt;
        groupDistance = std::min(groupDistance, d) - h * h * kMelt * 0.25f;
        if (d < groupNearest) {
            groupNearest = d;
            groupSolid = index;
        }
    }
    close();
    return best;
}

V times(V a, V b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

V albedo(const Material &material, const Solid &solid, V p) {
    const V q = solid.pattern(p);
    const float grain = noise(p * 26.f);
    V color = material.color;
    switch (material.pattern) {
    case Pattern::Plain:
        color = color * (0.94f + 0.12f * grain);
        break;
    case Pattern::Lames: {
        // Rows of laced lames: a dark gap under each row, lacing across it.
        const float row = q.z / 0.062f;
        const float at = row - std::floor(row);
        const float lace = std::sin((q.x + q.y) * 95.f);
        color = at < 0.24f ? material.second : color * (1.08f - 0.28f * at + 0.09f * (lace > 0.2f ? 1.f : 0.f));
        break;
    }
    case Pattern::Rivets: {
        // Brigandine: cloth over plates, with rows of rivet heads.
        const float u = (q.x + q.y) / 0.085f;
        const float v = q.z / 0.085f;
        const float du = u - std::round(u);
        const float dv = v - std::round(v);
        color = du * du + dv * dv < 0.055f ? material.second : color * (0.93f + 0.14f * grain);
        break;
    }
    case Pattern::Fur:
        color = color * (0.82f + 0.36f * noise({p.x * 14.f, p.y * 14.f, p.z * 34.f}));
        break;
    case Pattern::Cloth:
        color = color * (0.86f + 0.24f * noise({p.x * 9.f, p.y * 9.f, p.z * 5.f}));
        break;
    case Pattern::Metal:
        color = color * (0.9f + 0.2f * grain);
        break;
    case Pattern::Wood:
        color = color * (0.85f + 0.3f * noise(p * 40.f));
        break;
    }
    return color;
}

} // namespace

Picture render(const Model &model, float heading, float pixelsPerMeter) {
    const float c = std::cos(heading);
    const float s = std::sin(heading);
    const float ground = tq::kFigureGround;
    const float height = tq::kFigureHeight;
    // Work in figure space: turn the camera instead of the model. World x = f c - r s, world y (south) = f s + r c.
    const V right{c, -s, 0.f};
    const V south{s, c, 0.f};
    const V up{0.f, 0.f, 1.f};
    const V screenUp = south * -ground + up * height;
    const V into = south * -height + up * -ground;
    const V key = unit(south * 0.62f + up * 0.78f);

    const float scale = pixelsPerMeter * static_cast<float>(kSuper);
    // Screen bounds from the bounding balls.
    float minX = 1e9f;
    float minY = 1e9f;
    float maxX = -1e9f;
    float maxY = -1e9f;
    float nearest = 1e9f;
    float farthest = -1e9f;
    struct Ball {
        float x, y, r;
    };
    std::vector<Ball> balls;
    for (const Solid &solid : model.solids) {
        const V o = solid.centre();
        const float r = solid.reach() + 0.03f;
        const Ball ball{dot(o, right) * scale, -dot(o, screenUp) * scale, r * scale};
        balls.push_back(ball);
        minX = std::min(minX, ball.x - ball.r);
        maxX = std::max(maxX, ball.x + ball.r);
        minY = std::min(minY, ball.y - ball.r);
        maxY = std::max(maxY, ball.y + ball.r);
        nearest = std::min(nearest, dot(o, into) - r);
        farthest = std::max(farthest, dot(o, into) + r);
    }
    const int x0 = static_cast<int>(std::floor(minX / kSuper)) - 2;
    const int y0 = static_cast<int>(std::floor(minY / kSuper)) - 2;
    const int width = static_cast<int>(std::ceil(maxX / kSuper)) + 2 - x0;
    const int tall = static_cast<int>(std::ceil(maxY / kSuper)) + 2 - y0;
    const int w = width * kSuper;
    const int h = tall * kSuper;

    std::vector<V> color(static_cast<std::size_t>(w * h));
    std::vector<float> depth(static_cast<std::size_t>(w * h), 1e9f);
    std::vector<int> owner(static_cast<std::size_t>(w * h), -1);

    std::vector<int> list;
    for (int ty = 0; ty < h; ty += kTile) {
        for (int tx = 0; tx < w; tx += kTile) {
            const float cx = static_cast<float>(tx + x0 * kSuper) + kTile * 0.5f;
            const float cy = static_cast<float>(ty + y0 * kSuper) + kTile * 0.5f;
            list.clear();
            for (std::size_t i = 0; i < balls.size(); ++i) {
                if (std::hypot(balls[i].x - cx, balls[i].y - cy) < balls[i].r + kTile * 0.75f + 0.12f * scale) {
                    list.push_back(static_cast<int>(i));
                }
            }
            if (list.empty()) {
                continue;
            }
            for (int y = ty; y < std::min(ty + kTile, h); ++y) {
                for (int x = tx; x < std::min(tx + kTile, w); ++x) {
                    const float sx = (static_cast<float>(x + x0 * kSuper) + 0.5f) / scale;
                    const float sy = -(static_cast<float>(y + y0 * kSuper) + 0.5f) / scale;
                    const V origin = right * sx + screenUp * sy;
                    float t = nearest;
                    Hit hit;
                    bool found = false;
                    for (int step = 0; step < 90 && t < farthest; ++step) {
                        hit = field(model, list, origin + into * t);
                        if (hit.distance < 0.0025f) {
                            found = true;
                            break;
                        }
                        t += std::max(hit.distance * 0.85f, 0.002f);
                    }
                    if (!found) {
                        continue;
                    }
                    const V p = origin + into * t;
                    const float e = 0.004f;
                    const auto at = [&](V d) { return field(model, list, p + d * e).distance; };
                    const V n =
                        unit(V{1.f, -1.f, -1.f} * at({1.f, -1.f, -1.f}) + V{-1.f, -1.f, 1.f} * at({-1.f, -1.f, 1.f}) +
                                 V{-1.f, 1.f, -1.f} * at({-1.f, 1.f, -1.f}) + V{1.f, 1.f, 1.f} * at({1.f, 1.f, 1.f}),
                             -into);
                    float open = 1.f;
                    for (const float reach : {0.04f, 0.09f, 0.18f}) {
                        const float d = field(model, list, p + n * reach).distance;
                        open -= std::max(0.f, reach - d) / reach * 0.26f;
                    }
                    open = std::clamp(open, 0.25f, 1.f);
                    const Solid &solid = model.solids[static_cast<std::size_t>(hit.solid)];
                    const Material &material = model.materials[static_cast<std::size_t>(solid.material)];
                    const float lit = std::max(0.f, dot(n, key));
                    // Two painted tones with a soft edge between them, warm in the light and blue in the shade.
                    const float tone = 0.35f * lit + 0.65f * smooth((lit - 0.28f) / 0.34f);
                    const V shade{0.40f, 0.42f, 0.52f};
                    const V light{1.17f, 1.12f, 1.02f};
                    V out = times(albedo(material, solid, p), mix(shade, light, tone * (0.45f + 0.55f * open)));
                    out = out * (0.72f + 0.28f * open);
                    if (material.shine > 0.f) {
                        const V halfway = unit(key - into);
                        const float spec = std::pow(std::max(0.f, dot(n, halfway)), 22.f) * material.shine;
                        out = out + V{1.f, 0.97f, 0.88f} * spec;
                    }
                    const auto i = static_cast<std::size_t>(y * w + x);
                    color[i] = out;
                    depth[i] = t;
                    owner[i] = solid.group;
                }
            }
        }
    }

    // Ink the silhouette and the folds where one part passes in front of another.
    std::vector<V> inked = color;
    std::vector<float> cover(color.size(), 0.f);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const auto i = static_cast<std::size_t>(y * w + x);
            const bool body = owner[i] >= 0;
            float line = 0.f;
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    if (dx * dx + dy * dy > 5 || x + dx < 0 || y + dy < 0 || x + dx >= w || y + dy >= h) {
                        continue;
                    }
                    const auto j = static_cast<std::size_t>((y + dy) * w + x + dx);
                    if (!body) {
                        if (owner[j] >= 0) {
                            line = 1.f;
                        }
                    } else if (owner[j] >= 0 && depth[j] < depth[i] - 0.09f && dx * dx + dy * dy <= 4) {
                        line = std::max(line, 0.62f);
                    } else if (owner[j] >= 0 && owner[j] != owner[i] && dx * dx + dy * dy <= 1) {
                        line = std::max(line, 0.4f);
                    }
                }
            }
            if (body) {
                inked[i] = mix(color[i], kInk, line);
                cover[i] = 1.f;
            } else if (line > 0.f) {
                inked[i] = kInk;
                cover[i] = 0.85f;
            }
        }
    }

    Picture full;
    full.width = width;
    full.height = tall;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * tall * 4), 0);
    int left = width;
    int top = tall;
    int rightMost = -1;
    int bottom = -1;
    for (int y = 0; y < tall; ++y) {
        for (int x = 0; x < width; ++x) {
            V sum{};
            float a = 0.f;
            for (int dy = 0; dy < kSuper; ++dy) {
                for (int dx = 0; dx < kSuper; ++dx) {
                    const auto i = static_cast<std::size_t>((y * kSuper + dy) * w + x * kSuper + dx);
                    sum = sum + inked[i] * cover[i];
                    a += cover[i];
                }
            }
            const float samples = static_cast<float>(kSuper * kSuper);
            const auto byte = [](float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
            if (a / samples < 0.02f) {
                continue;
            }
            std::uint8_t *px = &pixels[static_cast<std::size_t>((y * width + x) * 4)];
            // Straight alpha; the game premultiplies on load.
            px[0] = byte(sum.x / a);
            px[1] = byte(sum.y / a);
            px[2] = byte(sum.z / a);
            px[3] = byte(a / samples);
            left = std::min(left, x);
            top = std::min(top, y);
            rightMost = std::max(rightMost, x);
            bottom = std::max(bottom, y);
        }
    }
    if (rightMost < 0) {
        return {};
    }
    Picture out;
    out.width = rightMost - left + 1;
    out.height = bottom - top + 1;
    out.anchorX = static_cast<float>(-x0 - left);
    out.anchorY = static_cast<float>(-y0 - top);
    out.rgba.reserve(static_cast<std::size_t>(out.width * out.height) * 4);
    for (int y = 0; y < out.height; ++y) {
        const auto from = pixels.begin() + ((y + top) * width + left) * 4;
        out.rgba.insert(out.rgba.end(), from, from + out.width * 4);
    }
    return out;
}

} // namespace figures
