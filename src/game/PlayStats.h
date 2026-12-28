#pragma once

#include <cstdint>
#include <optional>
#include <vector>

// Read the current Wii U user's existing activity records only when requested.
// No files, play timers or counts inferred from attempted launches.
namespace PlayStats {
    struct Entry {
        uint64_t id;
        uint32_t minutes;
        uint16_t timesPlayed;
    };

    // nullopt means the service or matching activity record was unavailable.
    std::optional<Entry> forTitle(uint64_t id);
    std::optional<std::vector<Entry>> mostPlayed();
} // namespace PlayStats
