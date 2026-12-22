#pragma once

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>

#include <set>

namespace tq {

// With an IME on (for example Microsoft Pinyin, the default on a Chinese Windows), letter keys arrive as
// VK_PROCESSKEY, which SFML reports as Key::Unknown; the physical scancode still comes through. An unknown key is
// therefore read from its scancode, by its position on a US layout (V13). Known keys are returned unchanged.
inline sf::Keyboard::Key keyFromEvent(sf::Keyboard::Key code, sf::Keyboard::Scancode scan) {
    using Key = sf::Keyboard::Key;
    using Scan = sf::Keyboard::Scan;
    if (code != Key::Unknown) {
        return code;
    }
    const int index = static_cast<int>(scan);
    if (index >= static_cast<int>(Scan::A) && index <= static_cast<int>(Scan::Z)) {
        return static_cast<Key>(static_cast<int>(Key::A) + index - static_cast<int>(Scan::A));
    }
    if (index >= static_cast<int>(Scan::Num1) && index <= static_cast<int>(Scan::Num9)) {
        return static_cast<Key>(static_cast<int>(Key::Num1) + index - static_cast<int>(Scan::Num1));
    }
    switch (scan) {
    case Scan::Num0:
        return Key::Num0;
    case Scan::Escape:
        return Key::Escape;
    case Scan::Space:
        return Key::Space;
    case Scan::Home:
        return Key::Home;
    case Scan::Left:
        return Key::Left;
    case Scan::Right:
        return Key::Right;
    case Scan::Up:
        return Key::Up;
    case Scan::Down:
        return Key::Down;
    case Scan::LControl:
        return Key::LControl;
    case Scan::RControl:
        return Key::RControl;
    case Scan::LShift:
        return Key::LShift;
    case Scan::RShift:
        return Key::RShift;
    case Scan::LAlt:
        return Key::LAlt;
    case Scan::RAlt:
        return Key::RAlt;
    default:
        return Key::Unknown;
    }
}

// Keys held down, kept from the window's press and release events and never from sf::Keyboard::isKeyPressed, so
// scripted down and up drive it the same way. Losing focus clears it, so a key released outside the window does not
// stay held.
class HeldKeys {
  public:
    void apply(const sf::Event &event) {
        if (const auto *pressed = event.getIf<sf::Event::KeyPressed>()) {
            press(keyFromEvent(pressed->code, pressed->scancode));
        } else if (const auto *released = event.getIf<sf::Event::KeyReleased>()) {
            release(keyFromEvent(released->code, released->scancode));
        } else if (event.is<sf::Event::FocusLost>()) {
            clear();
        }
    }
    void press(sf::Keyboard::Key key) {
        if (key != sf::Keyboard::Key::Unknown) {
            keys_.insert(key);
        }
    }
    void release(sf::Keyboard::Key key) { keys_.erase(key); }
    void clear() { keys_.clear(); }
    bool down(sf::Keyboard::Key key) const { return keys_.count(key) > 0; }
    bool ctrl() const { return down(sf::Keyboard::Key::LControl) || down(sf::Keyboard::Key::RControl); }
    bool shift() const { return down(sf::Keyboard::Key::LShift) || down(sf::Keyboard::Key::RShift); }
    bool empty() const { return keys_.empty(); }

  private:
    std::set<sf::Keyboard::Key> keys_;
};

// A key press with the Ctrl state at the moment it arrived. The queue is handled once per frame, so on a slow frame
// Ctrl may already be up again by then (V14).
struct KeyPress {
    sf::Keyboard::Key key = sf::Keyboard::Key::Unknown;
    bool ctrl = false;
};

inline KeyPress keyPress(sf::Keyboard::Key key, const HeldKeys &held) { return {key, held.ctrl()}; }

} // namespace tq
