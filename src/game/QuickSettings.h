#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// UI thread only. Shared by default. Each account can opt into its own profile.
namespace QuickSettings {
    constexpr std::size_t MAX_FAVORITES = 60;
    constexpr std::size_t MAX_RECENT    = 12;
    constexpr std::size_t MAX_PIN_BYTES = 64;

    enum class Hints {
        Auto,
        Always,
        Off
    };

    enum class Layout {
        Classic,
        Rows,
        Covers
    };

    enum class Plaza {
        Off,
        Background,
        Companion,
        Both,
        Gallery
    };

    enum class Residents {
        Visitors,
        Heroes,
        Mixed,
        Custom
    };

    // Automatic follows an active character pack or uses the classic courtyard.
    enum class World {
        Automatic,
        Courtyard,
        Market,
        Sky,
        Night
    };

    enum class FirstRow {
        Favorites,
        Recent,
        Library
    };

    struct State {
        Hints hints = Hints::Auto;
        bool music = true, effects = true, motion = true, history = true;
        std::vector<uint64_t> favorites; // insertion order
        std::vector<uint64_t> recent;    // most recent first
        Layout layout     = Layout::Classic;
        FirstRow firstRow = FirstRow::Favorites;
        std::string pinnedSearch;
        bool ultraFast      = false;
        Plaza plaza         = Plaza::Off;
        Residents residents = Residents::Visitors;
        World world         = World::Automatic;
    };

    // Call before reading preferences, including after an account change.
    // Opting out preserves the personal file for the next opt-in.
    void selectUser(uint32_t persistentId);
    void useRecoveryDefaults();
    bool canPersonalize();
    bool personal();
    bool usesSharedStore();
    // A damaged primary leaves the previous settings available read-only.
    bool usingPrevious();
    bool setPersonal(bool enabled);

    // Reading never creates a file. Only a verified save changes the live
    // settings. A successful change may invalidate references into the lists.
    const State &get();
    bool setHints(Hints value);
    bool setLayout(Layout value);
    bool setPlaza(Plaza value);
    bool setResidents(Residents value);
    bool setWorld(World value);
    bool setFirstRow(FirstRow value);
    // One explicit shortcut per library. Empty removes it.
    bool setPinnedSearch(const std::string &query);
    bool setMusic(bool enabled);
    bool setEffects(bool enabled);
    bool setMotion(bool enabled);
    bool setUltraFast(bool enabled);
    // Turning history off clears the recent list in the same verified save.
    bool setHistory(bool enabled);
    bool toggleFavorite(uint64_t id);
    bool remember(uint64_t id);
    bool clearRecent();
} // namespace QuickSettings
