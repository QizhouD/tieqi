#pragma once

#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>

#include <set>

namespace tq {

// Keys held down, kept from the window's press and release events and never from sf::Keyboard::isKeyPressed, so
// scripted down and up drive it the same way. Losing focus clears it, so a key released outside the window does not
// stay held.
class HeldKeys {
  public:
    void apply(const sf::Event &event) {
        if (const auto *pressed = event.getIf<sf::Event::KeyPressed>()) {
            press(pressed->code);
        } else if (const auto *released = event.getIf<sf::Event::KeyReleased>()) {
            release(released->code);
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

} // namespace tq
