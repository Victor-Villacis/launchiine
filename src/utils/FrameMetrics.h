#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

// Render-thread only. Measure work up to VSync, not display refresh rate.
// Recording is constant time. Only an explicit request scans the window.
class FrameMetrics {
public:
    static constexpr uint32_t WINDOW    = 300;
    static constexpr uint32_t BUDGET_US = 16667;
    static constexpr uint32_t SLOW_US   = 20000;

    struct Snapshot {
        uint32_t count = 0, meanUs = 0, peakUs = 0, slow = 0;
        uint32_t p95Us = 0, p99Us = 0, overBudget = 0;
    };

    // Log at most one detailed breakdown per window, even during a stall.
    bool record(uint32_t us) {
        samples[next] = us;
        if (++next == WINDOW) next = 0;
        if (used < WINDOW) ++used;
        if (cooldown) --cooldown;
        if (cooldown || us <= SLOW_US) return false;
        cooldown = WINDOW;
        return true;
    }

    Snapshot snapshot() const {
        Snapshot result;
        result.count   = used;
        uint64_t total = 0;
        for (uint32_t i = 0; i < used; ++i) {
            total += samples[i];
            result.peakUs = std::max(result.peakUs, samples[i]);
            result.overBudget += samples[i] > BUDGET_US;
            result.slow += samples[i] > SLOW_US;
        }
        if (!used) return result;
        result.meanUs = total / used;
        // Nearest rank on a private copy. Sorting the ring itself would
        // corrupt the eviction order after opening Diagnostics.
        auto ordered = samples;
        std::sort(ordered.begin(), ordered.begin() + used);
        result.p95Us = ordered[(95 * used - 1) / 100];
        result.p99Us = ordered[(99 * used - 1) / 100];
        return result;
    }

private:
    std::array<uint32_t, WINDOW> samples{};
    uint32_t next = 0, used = 0, cooldown = 0;
};
