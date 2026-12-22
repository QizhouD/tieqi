#pragma once

#include "app/SoldierLayer.h"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include <cstdint>
#include <random>
#include <vector>

namespace tq {

// What single soldiers leave in the air and on the ground (V15): muzzle flashes and powder smoke at each gun, sparks
// where blades meet, ink-red drops and stains, dust under hooves, thrown weapons. Fed by SoldierLayer's cues; seen in
// the near view. Presentation only, with its own generator.
class CombatFx {
  public:
    CombatFx();
    void clear();

    // Once per simulation tick, after SoldierLayer::tick.
    void onTick(const SoldierLayer &soldiers, const std::vector<SoldierPose> &poses);
    // Show seconds; zero while the battle holds still.
    void update(float dt);

    // Stains and dropped weapons, under the bodies.
    void drawGround(sf::RenderTarget &target, float opacity) const;
    // Dust, smoke, drops, sparks, and flashes, over the soldiers.
    void drawAir(sf::RenderTarget &target, float opacity) const;

    std::size_t particles() const { return particles_.size(); }
    std::size_t stains() const { return stains_.size(); }

    static constexpr std::size_t kMaxParticles = 5000;
    static constexpr std::size_t kMaxStains = 3000;

  private:
    enum class Look : std::uint8_t { Smoke, Dust, Flash, Glow, Spark, Drop, Clod };
    struct Particle {
        Look look = Look::Smoke;
        Vec2 pos{};
        Vec2 vel{};
        float up = 0.f;
        float rise = 0.f;
        float wait = 0.f;
        float age = 0.f;
        float life = 1.f;
        float size = 1.f;
        float grow = 0.f;
        float angle = 0.f;
        float spin = 0.f;
        float alpha = 1.f;
        int cell = 0;
    };
    struct Stain {
        Vec2 pos{};
        float size = 1.f;
        float angle = 0.f;
        float age = 0.f;
        float spread = 0.f; // seconds until it has soaked out to its full size
        float alpha = 1.f;
        int cell = 0;
        bool weapon = false;
        bool spear = false;
    };

    float next();
    float between(float low, float high) { return low + (high - low) * next(); }
    void add(const Particle &particle);
    void stain(const Stain &stain);
    void shot(const SoldierCue &cue);
    void sparks(const SoldierCue &cue, int count);
    void blood(const SoldierCue &cue, int count);
    void dust(Vec2 at, Vec2 vel, int count, float size, float alpha, float wait);

    std::vector<Particle> particles_;
    std::vector<Stain> stains_;
    std::size_t oldestStain_ = 0;
    std::mt19937 rng_{1615u};
    sf::Texture sheet_;
    mutable sf::VertexArray tris_{sf::PrimitiveType::Triangles};
};

} // namespace tq
