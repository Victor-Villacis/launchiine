#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// UI thread only. Preferences are shared by all users of this SD card.
namespace QuickSettings {
    constexpr std::size_t MAX_FAVORITES = 60;
    constexpr std::size_t MAX_RECENT    = 12;

    enum class Hints {
        Auto,
        Always,
        Off
    };

    struct State {
        Hints hints = Hints::Auto;
        bool music = true, effects = true, motion = true, history = true;
        std::vector<uint64_t> favorites; // insertion order
        std::vector<uint64_t> recent;    // most recent first
    };

    // Reading never creates a file. Only a verified save changes the live
    // settings. A successful change may invalidate references into the lists.
    const State &get();
    bool setHints(Hints value);
    bool setMusic(bool enabled);
    bool setEffects(bool enabled);
    bool setMotion(bool enabled);
    // Turning history off clears the recent list in the same verified save.
    bool setHistory(bool enabled);
    bool toggleFavorite(uint64_t id);
    bool remember(uint64_t id);
    bool clearRecent();
} // namespace QuickSettings
