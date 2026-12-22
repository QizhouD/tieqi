#pragma once

#include "app/Launch.h"

#include <SFML/Window/Keyboard.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>

namespace tq {

// The battle number (局號) is the seed the player sees (G1). It is drawn here, in the presentation layer, and handed
// to the Battle once; the simulation's randomness still comes only from the Battle's own tq::Rng.
inline constexpr std::uint64_t kBattleNumberMax = 999999;
inline constexpr std::size_t kBattleNumberDigits = 6;

// Runs that must repeat exactly (tools, screenshots, replays, an explicit --seed) open on LaunchOptions::seed.
inline bool opensOnGivenNumber(const LaunchOptions &options) {
    return options.seedSet || !options.replay.empty() || !options.script.empty() || !options.film.empty() ||
           options.perf || options.freezeAt.has_value();
}

// A number from 1 to kBattleNumberMax that differs from the previous one.
inline std::uint64_t drawBattleNumber(std::mt19937_64 &generator, std::optional<std::uint64_t> previous) {
    std::uint64_t number = generator() % kBattleNumberMax + 1;
    if (previous && number == *previous) {
        number = number % kBattleNumberMax + 1;
    }
    return number;
}

// Typing a battle number on the intro card.
class NumberEntry {
  public:
    void open() {
        active_ = true;
        digits_.clear();
    }
    void close() { active_ = false; }
    bool active() const { return active_; }
    const std::string &digits() const { return digits_; }

    // The typed number, or nothing when it is empty or zero.
    std::optional<std::uint64_t> value() const {
        std::uint64_t number = 0;
        for (const char digit : digits_) {
            number = number * 10 + static_cast<std::uint64_t>(digit - '0');
        }
        return number > 0 ? std::optional<std::uint64_t>(number) : std::nullopt;
    }

    // Digits (top row or number pad) and Backspace. Returns false for any other key.
    bool type(sf::Keyboard::Key key) {
        using Key = sf::Keyboard::Key;
        const int code = static_cast<int>(key);
        int digit = -1;
        if (code >= static_cast<int>(Key::Num0) && code <= static_cast<int>(Key::Num9)) {
            digit = code - static_cast<int>(Key::Num0);
        } else if (code >= static_cast<int>(Key::Numpad0) && code <= static_cast<int>(Key::Numpad9)) {
            digit = code - static_cast<int>(Key::Numpad0);
        }
        if (digit >= 0) {
            if (digits_.size() < kBattleNumberDigits) {
                digits_.push_back(static_cast<char>('0' + digit));
            }
            return true;
        }
        if (key == Key::Backspace) {
            if (!digits_.empty()) {
                digits_.pop_back();
            }
            return true;
        }
        return false;
    }

  private:
    bool active_ = false;
    std::string digits_;
};

} // namespace tq
