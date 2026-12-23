#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace tq {

// Where the camera starts, and returns to after a restart (V11). Opening is a near view of the player's army;
// overview is the whole map at 1x, as the prototype shows it.
enum class StartView : std::uint8_t { Opening, Overview };

struct LaunchOptions {
    std::string scenario = "byeokjegwan";
    std::uint64_t seed = 1;
    std::optional<float> timeScale;
    // Empty: the saved choice, or normal for runs that must repeat (G3).
    std::string difficulty;
    std::filesystem::path replay;
    std::filesystem::path script;
    std::filesystem::path dataRoot;
    bool scenarioSet = false;
    bool seedSet = false;
    bool perf = false;
    std::optional<std::uint32_t> freezeAt;
    StartView startView = StartView::Opening;
    // Films the run: every frame advances 1/30 s whatever the machine manages, and is appended to this file (or
    // pipe) as raw RGBA pixels of the window.
    std::filesystem::path film;
    // Writes the placeholder soldier atlas to this PNG and exits, as a template for artists.
    std::filesystem::path dumpAtlas;
};

struct AssetRootRequest {
    std::filesystem::path overrideRoot;
    std::filesystem::path currentDir;
    std::filesystem::path executableDir;
    bool currentHasData = false;
};

LaunchOptions parseLaunch(int argc, char **argv);
std::filesystem::path resolveAssetRoot(const AssetRootRequest &request);
std::filesystem::path executableDirectory(const char *argv0);

} // namespace tq
