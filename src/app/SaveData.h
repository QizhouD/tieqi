#pragma once

#include <filesystem>
#include <string>

namespace tq {

// settings.txt beside the executable. A missing file or a bad line is ignored.
struct SaveData {
    std::string language = "zh-Hant";
    float volume = 70.f;
    float speed = 1.f;
    bool reducedMotion = false;
    // An id from the scenario's difficulties; the app falls back to normal when the scenario does not know it.
    std::string difficulty = "normal";

    bool load(const std::filesystem::path &file);
    bool save(const std::filesystem::path &file) const;
};

} // namespace tq
