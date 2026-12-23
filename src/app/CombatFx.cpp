#include "app/CombatFx.h"

#include "core/rules/Terrain.h"

#include <SFML/Graphics/BlendMode.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderStates.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace tq {
namespace {

constexpr float kTau = 2.f * std::numbers::pi_v<float>;
// The effect sheet, built in code: a row of four billows, a row of four ink stains, then glow, flash, and streak.
constexpr int kCell = 128;
constexpr int kColumns = 4;
constexpr int kStainRow = 4;
constexpr int kGlowCell = 8;
constexpr int kFlashCell = 9;
constexpr int kStreakCell = 10;
constexpr int kSolidCell = 11;
constexpr int kRingCell = 12;
// Seconds a ring on the water takes to spread and fade.
constexpr float kRingSec = 1.1f;
// A light breeze carries the smoke, metres per show second.
constexpr Vec2 kWind{2.6f, -0.9f};
constexpr float kGravity = 26.f;

float hashed(int x, int y, int seed) {
    auto h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u +
             static_cast<std::uint32_t>(seed) * 2147001325u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.f;
}

float noise(float x, float y, int seed) {
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const int ix = static_cast<int>(fx);
    const int iy = static_cast<int>(fy);
    const auto ease = [](float t) { return t * t * (3.f - 2.f * t); };
    const float u = ease(x - fx);
    const float v = ease(y - fy);
    const float top = hashed(ix, iy, seed) + (hashed(ix + 1, iy, seed) - hashed(ix, iy, seed)) * u;
    const float low = hashed(ix, iy + 1, seed) + (hashed(ix + 1, iy + 1, seed) - hashed(ix, iy + 1, seed)) * u;
    return top + (low - top) * v;
}

float billow(float x, float y, int seed) {
    float sum = 0.f;
    float weight = 0.5f;
    for (int octave = 0; octave < 4; ++octave) {
        sum += noise(x, y, seed + octave) * weight;
        x *= 2.1f;
        y *= 2.1f;
        weight *= 0.5f;
    }
    return sum;
}

// White with premultiplied alpha; billows also carry their own light and shade.
sf::Image makeSheet() {
    sf::Image image({static_cast<unsigned>(kCell * kColumns), static_cast<unsigned>(kCell * 4)},
                    sf::Color::Transparent);
    const auto put = [&](int cell, int x, int y, float light, float alpha) {
        const float a = std::clamp(alpha, 0.f, 1.f);
        const auto shade = static_cast<std::uint8_t>(std::clamp(light, 0.f, 1.f) * a * 255.f + 0.5f);
        image.setPixel(
            {static_cast<unsigned>(cell % kColumns * kCell + x), static_cast<unsigned>(cell / kColumns * kCell + y)},
            {shade, shade, shade, static_cast<std::uint8_t>(a * 255.f + 0.5f)});
    };
    for (int y = 0; y < kCell; ++y) {
        for (int x = 0; x < kCell; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / kCell * 2.f - 1.f;
            const float v = (static_cast<float>(y) + 0.5f) / kCell * 2.f - 1.f;
            const float r = std::hypot(u, v);
            const float angle = std::atan2(v, u);
            for (int k = 0; k < 4; ++k) {
                const float n = billow(u * 2.4f + 7.f, v * 2.4f + 3.f, 10 + k * 8);
                const float edge = 1.f - std::clamp((r - 0.25f - 0.5f * n) / 0.42f, 0.f, 1.f);
                const float rim = std::clamp((0.97f - r) / 0.15f, 0.f, 1.f);
                put(k, x, y, 0.78f + 0.3f * (n - 0.45f) * 2.f - 0.16f * v, edge * edge * rim * (0.55f + 0.6f * n));
                // A splash: a ragged core with fingers and a few stray drops.
                const float finger = noise(std::cos(angle) * 2.6f + 9.f, std::sin(angle) * 2.6f + 9.f, 60 + k * 5);
                const float reach = 0.24f + 0.62f * finger * finger;
                float ink = std::clamp((reach - r) / 0.05f, 0.f, 1.f);
                for (int d = 0; d < 7; ++d) {
                    const float a = hashed(d, k, 90) * kTau;
                    const float far = 0.45f + 0.42f * hashed(d, k, 91);
                    const float drop = 0.03f + 0.055f * hashed(d, k, 92);
                    ink = std::max(ink,
                                   std::clamp((drop - std::hypot(u - std::cos(a) * far, v - std::sin(a) * far)) / 0.03f,
                                              0.f, 1.f));
                }
                put(kStainRow + k, x, y, 0.85f + 0.15f * n, ink * (0.75f + 0.35f * n) * rim);
            }
            const float soft = std::max(0.f, 1.f - r);
            put(kGlowCell, x, y, 1.f, soft * soft);
            // A muzzle flash: a hot core and uneven spikes.
            const float spikes = std::pow(std::abs(std::cos(angle * 2.5f + 0.4f)), 10.f) * 0.75f +
                                 std::pow(std::abs(std::cos(angle * 3.5f + 1.3f)), 16.f) * 0.5f;
            put(kFlashCell, x, y, 1.f, std::max(0.f, 1.f - r / (0.34f + 0.62f * spikes)) * 1.5f);
            const float across = std::abs(v) / 0.09f;
            put(kStreakCell, x, y, 1.f, std::max(0.f, 1.f - across) * std::max(0.f, 1.f - std::abs(u)) * 1.6f);
            put(kSolidCell, x, y, 1.f, 1.f);
            const float edge = std::max(std::max(0.f, 1.f - std::abs(r - 0.86f) / 0.09f),
                                        0.6f * std::max(0.f, 1.f - std::abs(r - 0.5f) / 0.07f));
            put(kRingCell, x, y, 1.f, edge);
        }
    }
    return image;
}

sf::Color tint(float r, float g, float b, float alpha) {
    const float a = std::clamp(alpha, 0.f, 1.f);
    const auto byte = [a](float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.f, 1.f) * a * 255.f + 0.5f); };
    return {byte(r), byte(g), byte(b), static_cast<std::uint8_t>(a * 255.f + 0.5f)};
}

void quad(sf::VertexArray &tris, Vec2 centre, float halfX, float halfY, float angle, int cell, sf::Color color) {
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    const auto at = [&](float x, float y) {
        return sf::Vector2f{centre.x + x * halfX * c - y * halfY * s, centre.y + x * halfX * s + y * halfY * c};
    };
    const float left = static_cast<float>(cell % kColumns * kCell) + 1.f;
    const float top = static_cast<float>(cell / kColumns * kCell) + 1.f;
    const float right = left + kCell - 2.f;
    const float bottom = top + kCell - 2.f;
    const sf::Vertex a{at(-1.f, -1.f), color, {left, top}};
    const sf::Vertex b{at(1.f, -1.f), color, {right, top}};
    const sf::Vertex d{at(1.f, 1.f), color, {right, bottom}};
    const sf::Vertex e{at(-1.f, 1.f), color, {left, bottom}};
    for (const sf::Vertex &vertex : {a, b, d, a, d, e}) {
        tris.append(vertex);
    }
}

const sf::BlendMode kPremultiplied{sf::BlendMode::Factor::One, sf::BlendMode::Factor::OneMinusSrcAlpha};
const sf::BlendMode kGlowing{sf::BlendMode::Factor::One, sf::BlendMode::Factor::One};

} // namespace

CombatFx::CombatFx() {
    if (sheet_.loadFromImage(makeSheet())) {
        sheet_.setSmooth(true);
    }
}

void CombatFx::clear() {
    particles_.clear();
    stains_.clear();
    oldestStain_ = 0;
    tracks_.clear();
    oldestTrack_ = 0;
}

float CombatFx::next() {
    std::uniform_real_distribution<float> unit(0.f, 1.f);
    return unit(rng_);
}

void CombatFx::add(const Particle &particle) {
    if (particles_.size() < kMaxParticles) {
        particles_.push_back(particle);
    }
}

void CombatFx::stain(const Stain &stain) {
    if (stains_.size() < kMaxStains) {
        stains_.push_back(stain);
        return;
    }
    stains_[oldestStain_] = stain;
    oldestStain_ = (oldestStain_ + 1) % kMaxStains;
}

void CombatFx::track(const Track &track) {
    if (tracks_.size() < kMaxTracks) {
        tracks_.push_back(track);
        return;
    }
    tracks_[oldestTrack_] = track;
    oldestTrack_ = (oldestTrack_ + 1) % kMaxTracks;
}

bool CombatFx::wet(Vec2 at) const {
    return std::any_of(paddies_.begin(), paddies_.end(), [&](const Aabb &box) { return contains(box, at); });
}

void CombatFx::splash(Vec2 at, Vec2 vel, int count, float power, float wait) {
    for (int i = 0; i < count; ++i) {
        const float angle = next() * kTau;
        Particle drop;
        drop.look = next() < 0.55f ? Look::Water : Look::Mud;
        drop.pos = at + Vec2{between(-0.6f, 0.6f), between(-0.4f, 0.4f)};
        drop.vel = vel + Vec2{std::cos(angle), std::sin(angle) * 0.6f} * (between(1.5f, 6.f) * power);
        drop.up = 0.2f;
        drop.rise = between(5.f, 13.f) * std::sqrt(power);
        drop.wait = wait;
        drop.life = 1.4f;
        drop.size = between(0.16f, 0.42f) * power;
        add(drop);
    }
    Track ring;
    ring.ring = true;
    ring.pos = at;
    ring.size = between(1.8f, 3.f) * power;
    ring.age = -wait;
    track(ring);
}

void CombatFx::shot(const SoldierCue &cue) {
    const bool rider = mountedFigure(cue.figure);
    const float ahead = rider ? kRiderMuzzleAhead : kFootMuzzleAhead;
    const Vec2 muzzle = cue.pos + cue.dir * ahead;
    Particle flash;
    flash.look = Look::Flash;
    flash.pos = muzzle + cue.dir * 0.8f;
    flash.up = cue.up;
    flash.wait = cue.delay;
    flash.life = 0.075f;
    flash.size = between(1.5f, 2.3f);
    flash.angle = std::atan2(cue.dir.y, cue.dir.x) + between(-0.3f, 0.3f);
    add(flash);
    Particle glow = flash;
    glow.look = Look::Glow;
    glow.life = 0.13f;
    glow.size = 6.5f;
    glow.alpha = 0.5f;
    add(glow);
    // The jet, then the bank of smoke that hangs over the line.
    for (int i = 0; i < 4; ++i) {
        Particle jet;
        jet.look = Look::Smoke;
        jet.pos = muzzle + cue.dir * (static_cast<float>(i) * 0.7f);
        jet.vel = cue.dir * between(9.f, 24.f) + Vec2{between(-1.5f, 1.5f), between(-1.5f, 1.5f)};
        jet.up = cue.up;
        jet.rise = between(0.2f, 1.f);
        jet.wait = cue.delay;
        jet.life = between(0.5f, 1.f);
        jet.size = between(0.5f, 0.9f);
        jet.grow = between(2.2f, 3.6f);
        jet.angle = next() * kTau;
        jet.spin = between(-0.8f, 0.8f);
        jet.alpha = 0.8f;
        jet.cell = i;
        add(jet);
    }
    for (int i = 0; i < 2; ++i) {
        Particle bank;
        bank.look = Look::Smoke;
        bank.pos = muzzle + cue.dir * between(1.f, 4.f);
        bank.vel = cue.dir * between(3.f, 8.f) + kWind * between(0.6f, 1.3f);
        bank.up = cue.up * 0.8f;
        bank.rise = between(0.5f, 1.4f);
        bank.wait = cue.delay + 0.05f;
        bank.life = between(2.6f, 5.2f);
        bank.size = between(1.2f, 1.9f);
        bank.grow = between(0.9f, 1.5f);
        bank.angle = next() * kTau;
        bank.spin = between(-0.25f, 0.25f);
        bank.alpha = between(0.26f, 0.42f);
        bank.cell = static_cast<int>(next() * 4.f) % 4;
        add(bank);
    }
}

void CombatFx::sparks(const SoldierCue &cue, int count) {
    Particle glint;
    glint.look = Look::Flash;
    glint.pos = cue.pos + cue.dir * 1.1f;
    glint.up = cue.up;
    glint.wait = cue.delay;
    glint.life = 0.07f;
    glint.size = 0.7f * cue.power;
    glint.angle = next() * kTau;
    add(glint);
    for (int i = 0; i < count; ++i) {
        const float angle = next() * kTau;
        const float speed = between(5.f, 16.f);
        Particle spark;
        spark.look = Look::Spark;
        spark.pos = glint.pos;
        spark.vel = {std::cos(angle) * speed, std::sin(angle) * speed * 0.6f};
        spark.up = cue.up;
        spark.rise = between(1.f, 9.f);
        spark.wait = cue.delay;
        spark.life = between(0.12f, 0.3f);
        spark.size = between(0.28f, 0.6f);
        add(spark);
    }
}

void CombatFx::blood(const SoldierCue &cue, int count) {
    for (int i = 0; i < count; ++i) {
        const float turn = between(-0.7f, 0.7f);
        const float c = std::cos(turn);
        const float s = std::sin(turn);
        const Vec2 dir{cue.dir.x * c - cue.dir.y * s, cue.dir.x * s + cue.dir.y * c};
        Particle drop;
        drop.look = Look::Drop;
        drop.pos = cue.pos;
        drop.vel = dir * between(2.f, 11.f);
        drop.up = cue.up;
        drop.rise = between(-1.f, 7.f);
        drop.wait = cue.delay;
        drop.life = 2.f;
        drop.size = between(0.1f, 0.3f);
        drop.cell = static_cast<int>(next() * 4.f) % 4;
        add(drop);
    }
}

void CombatFx::dust(Vec2 at, Vec2 vel, int count, float size, float alpha, float wait) {
    if (wet(at)) {
        splash(at, vel, count * 3, std::min(1.3f, 0.6f + size * 0.25f), wait);
        return;
    }
    for (int i = 0; i < count; ++i) {
        Particle puff;
        puff.look = Look::Dust;
        puff.pos = at + Vec2{between(-1.f, 1.f), between(-0.7f, 0.7f)} * size;
        puff.vel = vel + Vec2{between(-2.5f, 2.5f), between(-1.6f, 1.6f)} + kWind * 0.5f;
        puff.up = 0.3f;
        puff.rise = between(0.4f, 1.6f);
        puff.wait = wait;
        puff.life = between(0.7f, 1.6f);
        puff.size = size * between(0.5f, 0.9f);
        puff.grow = size * between(0.9f, 1.6f);
        puff.angle = next() * kTau;
        puff.spin = between(-0.6f, 0.6f);
        puff.alpha = alpha * between(0.7f, 1.f);
        puff.cell = static_cast<int>(next() * 4.f) % 4;
        add(puff);
    }
}

void CombatFx::onTick(const SoldierLayer &soldiers, const std::vector<SoldierPose> &poses, const MapDef &map) {
    paddies_ = map.paddies;
    for (const SoldierCue &cue : soldiers.cues()) {
        switch (cue.type) {
        case SoldierCue::Type::Shot:
            shot(cue);
            break;
        case SoldierCue::Type::Ball: {
            dust(cue.pos, cue.dir * 2.f, 2, 0.9f, 0.5f, cue.delay);
            for (int i = 0; i < 4; ++i) {
                Particle clod;
                clod.look = Look::Clod;
                clod.pos = cue.pos;
                clod.vel = cue.dir * between(0.f, 5.f) + Vec2{between(-3.f, 3.f), between(-2.f, 2.f)};
                clod.up = 0.1f;
                clod.rise = between(5.f, 12.f);
                clod.wait = cue.delay;
                clod.life = 1.2f;
                clod.size = between(0.08f, 0.2f);
                add(clod);
            }
            break;
        }
        case SoldierCue::Type::Clash:
            sparks(cue, 5);
            break;
        case SoldierCue::Type::Wound:
            blood(cue, 4 + static_cast<int>(7.f * cue.power));
            break;
        case SoldierCue::Type::Death: {
            blood(cue, 6);
            const Vec2 lies = cue.pos + cue.dir * 1.6f;
            dust(lies, cue.dir * 2.f, cue.power > 1.2f ? 5 : 2, cue.power > 1.2f ? 2.2f : 1.2f, 0.45f,
                 cue.delay + 0.4f);
            Stain pool;
            pool.pos = lies + Vec2{between(-0.6f, 0.6f), between(-0.4f, 0.4f)};
            pool.size = between(1.3f, 2.2f) * cue.power;
            pool.angle = next() * kTau;
            pool.age = -0.5f;
            pool.spread = 2.4f;
            pool.alpha = 0.62f;
            pool.cell = static_cast<int>(next() * 4.f) % 4;
            stain(pool);
            break;
        }
        case SoldierCue::Type::Trample:
            dust(cue.pos, cue.dir * 4.f, 3, 1.7f, 0.5f, cue.delay);
            break;
        case SoldierCue::Type::Neigh:
            dust(cue.pos, {}, 3, 1.8f, 0.4f, cue.delay);
            break;
        case SoldierCue::Type::Drop: {
            Stain weapon;
            weapon.weapon = true;
            weapon.spear = cue.figure == Figure::JpSpear;
            weapon.pos = cue.pos;
            weapon.angle = next() * kTau;
            stain(weapon);
            break;
        }
        }
    }
    // Hooves throw up the dry winter road and fields, and churn the paddies into dark mud.
    for (const SoldierPose &pose : poses) {
        const bool horse = mountedFigure(pose.figure) || pose.figure == Figure::Horse;
        if (!horse || pose.alpha < 0.5f || pose.speed < 0.6f) {
            continue;
        }
        const Vec2 dir{std::cos(pose.facing), std::sin(pose.facing)};
        // Even a walk churns the mud; dry ground dusts only under faster horses.
        if (wet(pose.pos)) {
            if (next() > std::min(0.8f, 0.25f + pose.speed * 0.1f)) {
                continue;
            }
            splash(pose.pos - dir * 1.6f, dir * -2.f, 5, std::min(1.2f, 0.5f + pose.speed * 0.08f), next() * 0.1f);
            Track churned;
            churned.pos = pose.pos - dir * between(0.4f, 2.f) + Vec2{-dir.y, dir.x} * between(-0.7f, 0.7f);
            churned.size = between(1.1f, 2.f);
            churned.angle = pose.facing;
            churned.cell = static_cast<int>(next() * 4.f) % 4;
            track(churned);
            continue;
        }
        if (pose.speed < 3.f || next() > std::min(0.75f, pose.speed * 0.075f)) {
            continue;
        }
        dust(pose.pos - dir * 2.4f, dir * -3.f, 1, between(1.4f, 2.4f), 0.42f, next() * 0.1f);
        if (next() < 0.3f) {
            Particle clod;
            clod.look = Look::Clod;
            clod.pos = pose.pos - dir * 1.8f;
            clod.vel = dir * between(-7.f, -1.f) + Vec2{between(-3.f, 3.f), between(-2.f, 2.f)};
            clod.up = 0.2f;
            clod.rise = between(5.f, 11.f);
            clod.life = 1.f;
            clod.size = between(0.1f, 0.22f);
            add(clod);
        }
    }
}

void CombatFx::update(float dt) {
    if (!(dt > 0.f)) {
        return;
    }
    for (Particle &particle : particles_) {
        if (particle.wait > 0.f) {
            particle.wait -= dt;
            continue;
        }
        particle.age += dt;
        const bool falling = particle.look == Look::Spark || particle.look == Look::Drop ||
                             particle.look == Look::Clod || particle.look == Look::Water || particle.look == Look::Mud;
        if (falling) {
            particle.rise -= kGravity * dt;
        } else {
            const float keep = std::pow(particle.look == Look::Smoke ? 0.12f : 0.2f, dt);
            particle.vel = particle.vel * keep + kWind * ((1.f - keep) * (particle.look == Look::Smoke ? 0.8f : 0.4f));
            particle.rise *= std::pow(0.5f, dt);
        }
        particle.pos = particle.pos + particle.vel * dt;
        particle.up += particle.rise * dt;
        particle.angle += particle.spin * dt;
        if (falling && particle.up <= 0.f) {
            if (particle.look == Look::Drop && next() < 0.55f) {
                Stain mark;
                mark.pos = particle.pos;
                mark.size = particle.size * between(1.6f, 3.4f);
                mark.angle = next() * kTau;
                mark.alpha = 0.6f;
                mark.cell = particle.cell;
                stain(mark);
            }
            particle.age = particle.life;
        }
    }
    std::erase_if(particles_, [](const Particle &particle) { return particle.age >= particle.life; });
    for (Stain &mark : stains_) {
        mark.age += dt;
    }
    for (Track &mark : tracks_) {
        mark.age += dt;
    }
}

void CombatFx::drawGround(sf::RenderTarget &target, float opacity) const {
    tris_.clear();
    for (const Track &mark : tracks_) {
        if (mark.age < 0.f) {
            continue;
        }
        if (!mark.ring) {
            quad(tris_, mark.pos, mark.size * 1.3f, mark.size, mark.angle, kStainRow + mark.cell,
                 tint(0.23f, 0.18f, 0.11f, 0.5f * opacity));
        } else if (mark.age < kRingSec) {
            const float t = mark.age / kRingSec;
            const float size = mark.size * (0.25f + 0.75f * std::sqrt(t));
            quad(tris_, mark.pos, size, size * kFigureGround, 0.f, kRingCell,
                 tint(0.93f, 0.95f, 0.9f, 0.6f * (1.f - t) * opacity));
        }
    }
    for (const Stain &mark : stains_) {
        if (mark.age < 0.f) {
            continue;
        }
        if (mark.weapon) {
            const float half = mark.spear ? 3.6f : 1.5f;
            quad(tris_, mark.pos, half, 0.1f, mark.angle, kSolidCell,
                 mark.spear ? tint(0.42f, 0.28f, 0.16f, 0.9f * opacity) : tint(0.7f, 0.71f, 0.7f, 0.9f * opacity));
            continue;
        }
        const float soaked = mark.spread > 0.f ? std::sqrt(std::clamp(mark.age / mark.spread, 0.05f, 1.f)) : 1.f;
        // Fresh red dries toward brown ink, and stays.
        const float dry = std::clamp(mark.age / 14.f, 0.f, 1.f);
        quad(tris_, mark.pos, mark.size * soaked, mark.size * soaked * kFigureGround * 1.25f, 0.f,
             kStainRow + mark.cell,
             tint(0.56f - 0.2f * dry, 0.07f + 0.05f * dry, 0.05f + 0.05f * dry,
                  mark.alpha * (1.f - 0.3f * dry) * opacity));
    }
    sf::RenderStates states;
    states.texture = &sheet_;
    states.blendMode = kPremultiplied;
    target.draw(tris_, states);
}

void CombatFx::drawAir(sf::RenderTarget &target, float opacity) const {
    sf::RenderStates states;
    states.texture = &sheet_;
    states.blendMode = kPremultiplied;
    tris_.clear();
    for (const Particle &particle : particles_) {
        if (particle.wait > 0.f) {
            continue;
        }
        const float t = std::clamp(particle.age / particle.life, 0.f, 1.f);
        const Vec2 at{particle.pos.x, particle.pos.y - particle.up};
        switch (particle.look) {
        case Look::Smoke:
        case Look::Dust: {
            const float fade =
                std::min(1.f, particle.age / 0.06f) * (1.f - t) * (particle.look == Look::Smoke ? 1.f : 1.f - 0.4f * t);
            const float size = particle.size + particle.grow * (1.f - std::pow(0.35f, particle.age)) * 1.6f;
            const sf::Color color = particle.look == Look::Smoke
                                        ? tint(0.95f, 0.93f, 0.89f, particle.alpha * fade * opacity)
                                        : tint(0.76f, 0.63f, 0.45f, particle.alpha * fade * opacity);
            quad(tris_, at, size, size, particle.angle, particle.cell, color);
            break;
        }
        case Look::Drop: {
            const float stretch = 1.f + 0.05f * std::hypot(particle.vel.x, particle.vel.y);
            quad(tris_, at, particle.size * stretch, particle.size,
                 std::atan2(particle.vel.y - particle.rise, particle.vel.x), kGlowCell,
                 tint(0.6f, 0.06f, 0.04f, opacity));
            quad(tris_, at, particle.size * 0.6f, particle.size * 0.6f, 0.f, kGlowCell,
                 tint(0.5f, 0.04f, 0.03f, opacity));
            break;
        }
        case Look::Water:
        case Look::Mud: {
            const bool water = particle.look == Look::Water;
            const float speed = std::hypot(particle.vel.x, particle.vel.y - particle.rise);
            quad(tris_, at, particle.size * (1.2f + 0.05f * speed), particle.size,
                 std::atan2(particle.vel.y - particle.rise, particle.vel.x), kGlowCell,
                 water ? tint(0.84f, 0.89f, 0.88f, 0.95f * opacity) : tint(0.26f, 0.2f, 0.13f, opacity));
            quad(tris_, at, particle.size * 0.5f, particle.size * 0.5f, 0.f, kGlowCell,
                 water ? tint(1.f, 1.f, 0.98f, opacity) : tint(0.2f, 0.15f, 0.1f, opacity));
            break;
        }
        case Look::Clod:
            quad(tris_, at, particle.size, particle.size * 0.8f, particle.angle, kSolidCell,
                 tint(0.4f, 0.3f, 0.2f, opacity));
            break;
        case Look::Flash:
        case Look::Glow:
        case Look::Spark:
            break;
        }
    }
    target.draw(tris_, states);

    states.blendMode = kGlowing;
    tris_.clear();
    for (const Particle &particle : particles_) {
        if (particle.wait > 0.f) {
            continue;
        }
        const float t = std::clamp(particle.age / particle.life, 0.f, 1.f);
        const Vec2 at{particle.pos.x, particle.pos.y - particle.up};
        if (particle.look == Look::Flash) {
            quad(tris_, at, particle.size * (0.8f + 0.5f * t), particle.size * (0.6f + 0.3f * t), particle.angle,
                 kFlashCell, tint(1.f, 0.83f, 0.5f, (1.f - t * t) * opacity));
        } else if (particle.look == Look::Glow) {
            quad(tris_, at, particle.size, particle.size * 0.75f, 0.f, kGlowCell,
                 tint(1.f, 0.62f, 0.25f, particle.alpha * (1.f - t) * opacity));
        } else if (particle.look == Look::Spark) {
            quad(tris_, at, particle.size, particle.size, std::atan2(particle.vel.y - particle.rise, particle.vel.x),
                 kStreakCell, tint(1.f, 0.78f, 0.4f, (1.f - t) * opacity));
        }
    }
    target.draw(tris_, states);
}

} // namespace tq
