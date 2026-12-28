#pragma once
#include <cstdint>

// Persist a screen swap after the player settles on one layout. Rapid swaps
// back to the saved position never touch the SD card. The owning window also
// flushes pending changes before it finishes a launch or exits.
class ScreenPreference {
public:
    static constexpr unsigned SETTLE_FRAMES = 45;

    void load(bool onTv) {
        saved = desired = onTv;
        delay           = 0;
    }
    void change(bool onTv) {
        desired = onTv;
        delay   = desired == saved ? 0 : SETTLE_FRAMES;
    }

    template<class Write>
    bool advance(Write write, bool leaving = false) {
        if (!delay || (!leaving && --delay)) return true;
        delay = 0;
        if (!write(desired)) return false;
        saved = desired;
        return true;
    }

private:
    bool saved = false, desired = false;
    unsigned delay = 0;
};
