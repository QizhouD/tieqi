#pragma once

#include "core/defs/Config.h"
#include "core/defs/ScenarioDef.h"
#include "core/defs/UnitType.h"
#include "data/Strings.h"

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>

namespace tq {

struct DataError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Presentation only (V11): where the camera opens. It stays out of ScenarioDef, so the rules core never sees it.
// The zoom range matches the camera's 1x to 4x.
inline constexpr float kOpeningZoomMin = 1.f;
inline constexpr float kOpeningZoomMax = 12.f;

struct OpeningView {
    float zoom = 1.f;
    Vec2 focus{};
};

struct GameData {
    GameDefs defs;
    ScenarioDef scenario;
    Config config;
    StringTable zhHant;
    // The scenario's optional opening_view; empty means the app fits the player's units.
    std::optional<OpeningView> openingView;
};

GameDefs loadUnits(const std::filesystem::path &path, const StringTable *zhHant = nullptr);
Config loadConfig(const std::filesystem::path &path);
StringTable loadStrings(const std::filesystem::path &path, const StringTable *fallback = nullptr);
ScenarioDef loadScenario(const std::filesystem::path &path, const GameDefs &defs, const StringTable &zhHant,
                         std::optional<OpeningView> *openingView = nullptr);
GameData loadGameData(const std::filesystem::path &dataDir, const std::string &scenarioFile);

} // namespace tq
