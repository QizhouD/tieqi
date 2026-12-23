#pragma once

#include "app/Pointer.h"
#include "app/Report.h"

#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tq {

enum class HudAction : std::uint8_t {
    None,
    ToggleRun,
    Speed0,
    Speed1,
    Speed2,
    Speed3,
    ToggleSound,
    Restart,
    Hold,
    Retreat,
    Split,
    Join,
    Tactic,
    Cancel,
    ConfirmAttack,
    ToggleSettings,
    Language0,
    Language1,
    Language2,
    ToggleReducedMotion,
    // G1: Restart keeps the battle number, NewBattle draws another, EditNumber types one on the intro card.
    NewBattle,
    EditNumber,
    // G3: the levels in the scenario's order, on the intro card. Choosing one starts the same number afresh.
    Difficulty0,
    Difficulty1,
    Difficulty2
};

// One entry of the settings card. Each label is drawn in its own language's font.
struct LanguageChoice {
    std::string code;
    std::string label;
    const sf::Font *font = nullptr;
    bool bold = false;
};

struct HudFrame {
    const Battle *battle = nullptr;
    const OrderState *orders = nullptr;
    const StringTable *strings = nullptr;
    const sf::Font *body = nullptr;
    const sf::Font *title = nullptr;
    bool titleBold = false;
    const ExitDef *exit = nullptr;
    std::string_view startClock;
    float alpha = 0.f;
    float wallTime = 0.f;
    bool running = false;
    bool muted = false;
    bool reducedMotion = false;
    float speed = 1.f;
    const std::vector<float> *speeds = nullptr;
    float originX = 0.f;
    float originY = 0.f;
    float scale = 1.f;
    const std::vector<LanguageChoice> *languages = nullptr;
    std::string_view language;
    // V4 unit card portraits: a finished portrait per unit type id when one exists, otherwise the unit type's
    // figure from the soldier atlas.
    const std::map<std::string, const sf::Texture *> *portraits = nullptr;
    const sf::Texture *soldierAtlas = nullptr;
    // The battle number (G1). A replay locks it: its orders belong to that number.
    std::uint64_t battleNumber = 1;
    bool numberLocked = false;
    // What has been typed so far while the number is being edited.
    std::optional<std::string_view> numberTyped;
    // A replay locks the difficulty along with the number.
    const std::vector<DifficultyDef> *difficulties = nullptr;
    std::string_view difficulty;
    // The grade thresholds, told on the intro card.
    const ResultDef *grades = nullptr;
};

// The intro (before the battle starts) or the result overlay covers the battlefield.
inline bool introShown(const Battle &battle, bool running) {
    return !running && battle.phase() == 0 && !battle.isOver();
}
inline bool battleOverlay(const Battle &battle, bool running) { return introShown(battle, running) || battle.isOver(); }

class Hud {
  public:
    void reset();
    void note(const Battle &battle, const StringTable &strings, std::span<const Event> events);

    struct Input {
        bool consumed = false;
        HudAction action = HudAction::None;
    };
    Input handle(const PointerSample &sample);
    void draw(sf::RenderTarget &target, const HudFrame &frame);

    const Journal &journal() const { return journal_; }
    void toggleSettings() { settingsOpen_ = !settingsOpen_; }
    bool settingsOpen() const { return settingsOpen_; }

  private:
    struct Hit {
        HudAction action = HudAction::None;
        float x = 0.f;
        float y = 0.f;
        float w = 0.f;
        float h = 0.f;
    };

    Journal journal_;
    std::vector<Hit> hits_;
    std::optional<HudAction> armed_;
    bool settingsOpen_ = false;
    int shownBanner_ = 0;
    float bannerStart_ = 0.f;
};

} // namespace tq
