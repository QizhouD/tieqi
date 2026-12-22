#pragma once

#include "app/AudioManager.h"
#include "app/SoldierLayer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace tq {

// Where the player listens from: the middle of the view, half its width in metres, and the zoom.
struct Listener {
    Vec2 centre{};
    float halfWidth = 600.f;
    float zoom = 1.f;
};

// How loud something at a point is, 0 to 1. Close up, what is on screen is loud and the rest of the field falls away;
// the whole-map view hears everything faintly.
inline float heard(const Listener &ear, Vec2 at) {
    const float distance = std::hypot(at.x - ear.centre.x, at.y - ear.centre.y);
    const float reach = std::max(ear.halfWidth, 90.f);
    const float ratio = distance / reach;
    const float closeness = std::clamp(0.3f + 0.24f * std::log2(std::max(ear.zoom, 1.f)), 0.3f, 1.f);
    return closeness / (1.f + 1.6f * ratio * ratio);
}

// Left to right, -1 to 1.
inline float panOf(const Listener &ear, Vec2 at) {
    return std::clamp((at.x - ear.centre.x) / std::max(ear.halfWidth, 90.f), -1.f, 1.f) * 0.8f;
}

// Turns what the soldiers do into sound (V15): each shot, clash, and fall from where it happens, and running beds of
// hooves, fighting, and wind that swell with what is near. Real time only; never feeds back into the battle.
class Soundscape {
  public:
    static constexpr std::size_t kKinds = 7;

    void reset();
    // Once per simulation tick, after SoldierLayer::tick.
    void onTick(const Listener &ear, const SoldierLayer &soldiers, const std::vector<SoldierPose> &poses);
    // Every frame, in real seconds. The beds fade out while the battle holds still.
    void update(AudioManager &audio, float seconds, bool holding);

  private:
    struct Pending {
        const char *name = "";
        int variants = 1;
        float volume = 0.f;
        float pan = 0.f;
        float wait = 0.f;
        std::size_t voice = 0;
    };
    float next();

    std::vector<Pending> pending_;
    std::array<float, kKinds> rest_{};
    std::array<int, kKinds> last_{};
    float hooves_ = 0.f;
    float melee_ = 0.f;
    float hoovesNow_ = 0.f;
    float meleeNow_ = 0.f;
    float windNow_ = 0.f;
    std::uint32_t noise_ = 77u;
};

} // namespace tq
