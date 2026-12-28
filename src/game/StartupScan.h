#pragma once

#include <cstdint>
#include <set>

// Worker-only. MCP can return a successful but incomplete list during USB startup.
// Re-read the actual list even if its count did not change (and even after an error).
// Skip missed deadlines after a pause rather than issuing a burst of scans.
class StartupScan {
public:
    bool due(int64_t elapsedMs) {
        if (finished() || elapsedMs < deadlines[next]) {
            return false;
        }
        do {
            ++next;
        } while (!finished() && elapsedMs >= deadlines[next]);
        return true;
    }

    bool finished() const {
        return next == sizeof(deadlines) / sizeof(deadlines[0]);
    }

    // Menu entries already handed to the GUI must retain their addresses, even if
    // a title disappears temporarily or is listed on both NAND and USB.
    bool accept(uint64_t titleId) {
        return titleId != 0 && seen.insert(titleId).second;
    }

private:
    // Milliseconds after the initial scan began.
    static constexpr int32_t deadlines[] = {2000, 4000, 8000, 15000, 30000, 60000, 90000, 120000, 150000, 180000};
    unsigned next                        = 0;
    std::set<uint64_t> seen;
};
