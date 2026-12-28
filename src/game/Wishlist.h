#pragma once

#include <cstddef>
#include <set>
#include <string>

namespace Wishlist {
    constexpr size_t MAX_ENTRIES = 1024;

    // Menu thread only. An unavailable or read-only profile has no path.
    std::string profilePath();

    class Store {
    public:
        // Loading never writes. A failed load clears the previous user's keys.
        bool load(const std::string &path);
        const std::set<std::string> &keys() const { return entries; }
        // Capture the active profile on the menu thread at the time the
        // user chooses Save. Only the owning worker touches files afterward.
        bool toggle(const std::string &key, const std::string &profile = profilePath());

    private:
        std::set<std::string> entries;
        std::string current, original;
    };
} // namespace Wishlist
