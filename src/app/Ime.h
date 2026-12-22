#pragma once

#include <SFML/Window/WindowHandle.hpp>

namespace tq {

// Detaches the input method from the game window, so W A S D and the letter hotkeys never open a candidate list
// (V14). The game takes no text input. Only Windows needs it; elsewhere it does nothing. A new window starts with
// the input method attached, so call it after every window creation.
void disableIme(sf::WindowHandle window);

} // namespace tq
