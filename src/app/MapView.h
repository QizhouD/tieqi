#pragma once

#include "app/MapDetail.h"
#include "app/Window.h"
#include "core/defs/ScenarioDef.h"
#include "data/Strings.h"

#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace tq {

// One piece of a map too large for a single texture.
struct MapTile {
    Aabb area{};
    std::unique_ptr<sf::RenderTexture> texture;
};

class MapView {
  public:
    void build(const ScenarioDef &scenario, const StringTable &strings, const sf::Font &titleFont, bool titleBold);
    void load(const std::filesystem::path &assetRoot) { detail_.load(assetRoot); }
    const std::vector<PaddyDetail> &paddyDetails() const { return paddyDetails_; }
    // The churned ground of the last battle goes; the painted map stays.
    void clearScars();
    // The bare map, for the overview panel. place takes metres to the target's coordinates.
    void drawPlan(sf::RenderTarget &target, const sf::Transform &place) const;
    void addScar(Vec2 pos, float ratio);
    void draw(Window &window, float timeSec, bool exitOpen, float blend) const;

  private:
    static constexpr std::uint32_t kScarSeed = 1594;
    void paintBase(sf::RenderTarget &target, const StringTable &strings, const sf::Font &titleFont, bool titleBold);
    void drawExit(Window &window, float timeSec) const;

    MapDetail detail_;
    std::vector<PaddyDetail> paddyDetails_;
    MapDef map_{};
    Aabb exit_{};
    std::string exitLabel_;
    const sf::Font *titleFont_ = nullptr;
    bool titleBold_ = false;
    std::vector<MapTile> base_;
    std::vector<MapTile> scars_;
    sf::Texture blob_;
    std::mt19937 scarRng_{kScarSeed};
};

} // namespace tq
