#pragma once

namespace MenuAudio {
    // Call on the menu thread before constructing any GuiSound, including
    // the first one enabled from a muted start.
    bool start();
    void reportActivity();
    void shutdown();
} // namespace MenuAudio
