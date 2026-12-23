#pragma once

#include "app/HeldKeys.h"
#include "app/Orders.h"
#include "app/Viewport.h"

#include <SFML/Window/Keyboard.hpp>

#include <cmath>
#include <optional>

namespace tq {

// Keyboard panning speed in logical screen pixels per real second, so it feels the same at every zoom and ignores
// game speed and pause (V11). Shift multiplies it.
inline constexpr float kKeyPanSpeedPx = 800.f;
inline constexpr float kKeyPanFastFactor = 2.f;

struct PanKeys {
    bool left = false;
    bool right = false;
    bool up = false;
    bool down = false;
    bool fast = false;
};

// W A S D and the arrow keys. Nothing pans while Ctrl is held, so Ctrl+A selects without nudging the view.
inline PanKeys panKeys(const HeldKeys &held) {
    using Key = sf::Keyboard::Key;
    PanKeys keys;
    if (held.ctrl()) {
        return keys;
    }
    keys.left = held.down(Key::A) || held.down(Key::Left);
    keys.right = held.down(Key::D) || held.down(Key::Right);
    keys.up = held.down(Key::W) || held.down(Key::Up);
    keys.down = held.down(Key::S) || held.down(Key::Down);
    keys.fast = held.shift();
    return keys;
}

// How far the view moves on screen, in logical pixels, over the given real seconds. Positive x moves the view right
// (the map slides left). Diagonals are normalised.
inline Vec2 keyPanStep(const PanKeys &keys, float seconds) {
    const float x = (keys.right ? 1.f : 0.f) - (keys.left ? 1.f : 0.f);
    const float y = (keys.down ? 1.f : 0.f) - (keys.up ? 1.f : 0.f);
    const float length = std::hypot(x, y);
    if (length <= 0.f || !(seconds > 0.f)) {
        return {};
    }
    const float distance = kKeyPanSpeedPx * (keys.fast ? kKeyPanFastFactor : 1.f) * seconds;
    return {x / length * distance, y / length * distance};
}

// Pans the camera by the held keys. At 1x the map already fills the view, so nothing moves.
inline Zoom keyPan(const Zoom &zoom, const PanKeys &keys, float seconds, float mapW, float mapH) {
    const Vec2 step = keyPanStep(keys, seconds);
    if (step.x == 0.f && step.y == 0.f) {
        return zoom;
    }
    return panBy(zoom, -step.x, -step.y, mapW, mapH);
}

// Hotkeys for orders. Select-all is Ctrl+A (V11), with Ctrl as it was when A went down; A alone only pans the camera.
inline std::optional<OrderKey> orderKeyFromKeyboard(const KeyPress &press) {
    using Key = sf::Keyboard::Key;
    switch (press.key) {
    case Key::Space:
        return OrderKey::Space;
    case Key::Num1:
        return OrderKey::Speed1;
    case Key::Num2:
        return OrderKey::Speed2;
    case Key::Num3:
        return OrderKey::Speed3;
    case Key::Num4:
        return OrderKey::Speed4;
    case Key::H:
        return OrderKey::Hold;
    case Key::R:
        return OrderKey::Retreat;
    case Key::F:
        return OrderKey::Split;
    case Key::G:
        return OrderKey::Join;
    case Key::T:
        return OrderKey::Tactic;
    case Key::A:
        return press.ctrl ? std::optional<OrderKey>(OrderKey::All) : std::nullopt;
    case Key::Escape:
        return OrderKey::Cancel;
    default:
        return std::nullopt;
    }
}

} // namespace tq
