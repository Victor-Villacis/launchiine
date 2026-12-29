#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Read all channels before dispatch. This lets HOME on the last Remote
// suppress a coincident GamePad press without skipping release samples.
class InputFrame {
public:
    static constexpr size_t CHANNELS = 5;
    void reset() {
        rearm.fill(true);
        missed = 0;
    }
    // A short report gap can occur normally. On dropout, require a
    // neutral sample before accepting a reconnect press or held touch.
    bool missingGamePad(bool disconnected = false) {
        if (missed >= 3) return false;
        if (disconnected) missed = 3;
        else if (++missed < 3)
            return false;
        rearm[0] = true;
        return true;
    }
    void begin() {
        ready.fill(false);
        system = consumed = false;
    }

    template<class Keys, class Sample>
    void sample(size_t slot, const Sample &now, bool previousTouch) {
        if (slot == 0) missed = 0;
        const auto buttons  = now.buttons_h | now.buttons_d;
        const auto reserved = Keys::BUTTON_HOME | Keys::BUTTON_SYNC;
        if ((buttons | now.buttons_r) & reserved) {
            system      = true;
            rearm[slot] = true;
        }
        if (rearm[slot]) {
            // A held press or contact from a previous foreground session
            // must be released on this pad. Other players remain usable.
            if (!buttons && !now.touched) rearm[slot] = false;
            return;
        }
        ready[slot]  = true;
        action[slot] = now.buttons_d || (now.touched && !previousTouch);
    }

    bool systemInput() const { return system; }
    bool take(size_t slot) {
        if (system || !ready[slot] || consumed) return false;
        if (action[slot]) consumed = true;
        return true;
    }

    template<class Sample>
    static bool ambiguous(const Sample &s) {
        const auto edge = s.buttons_d;
        return edge && (s.touched || (edge & (edge - 1)));
    }

private:
    std::array<bool, CHANNELS> ready{}, rearm{}, action{};
    unsigned missed = 0;
    bool system = false, consumed = false;
};
