#pragma once
#include <functional>

namespace MenuAudio {
    // Call on the menu thread before constructing any GuiSound, including
    // the first one enabled from a muted start.
    bool start();
    void reportActivity();
    // Release sounds only after the last AX frame and while the libgui
    // singleton still exists. A stalled mixer keeps both until process exit.
    void shutdown(const std::function<void()> &releaseSounds = {});
} // namespace MenuAudio
