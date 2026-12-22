#include "app/Ime.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <imm.h>
#endif

namespace tq {

void disableIme([[maybe_unused]] sf::WindowHandle window) {
#ifdef _WIN32
    if (window != nullptr) {
        // The default context this returns belongs to the thread and must not be destroyed.
        ImmAssociateContext(window, nullptr);
    }
#endif
}

} // namespace tq
