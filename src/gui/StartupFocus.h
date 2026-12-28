#pragma once

#include <cstdint>
#include <string_view>

// A saved ID is a navigation hint only. Consume it once, from the live
// library, unless a player or pinned search took over first.
class StartupFocus {
public:
    static uint64_t parse(std::string_view text) {
        if (!text.empty() && text.back() == '\n') {
            text.remove_suffix(1);
            if (!text.empty() && text.back() == '\r') text.remove_suffix(1);
        }
        if (text.size() != 16) return 0;
        uint64_t value = 0;
        for (const char c : text) {
            const auto digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                        : c >= 'A' && c <= 'F'       ? c - 'A' + 10
                                                                                     : -1;
            if (digit < 0) return 0;
            value = value * 16 + digit;
        }
        return value;
    }

    // Input is read after asynchronous updates, before drawing. A button
    // intended for the old result must never activate an unseen replacement.
    static bool changedBeforeDraw(uint64_t previous, uint64_t current) {
        return previous && current && previous != current;
    }

    void arm(uint64_t id, bool pinned) { target = pinned ? 0 : id; }
    void cancel() { target = 0; }
    uint64_t pending() const { return target; }

private:
    uint64_t target = 0;
};
