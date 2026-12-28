#pragma once

#include <atomic>
#include <coreinit/mcp.h>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>

// The title loader and the online version check run independently. Keep the
// newest installed version seen on either device across partial MCP snapshots.
class UpdateBadges {
public:
    using Versions                         = std::map<uint32_t, uint16_t>;
    static constexpr uint32_t UPDATE_UPPER = 0x0005000E;

    void observe(const MCPTitleListType *records, size_t count) {
        if (!records || !count) {
            return;
        }
        std::lock_guard<std::mutex> guard(lock);
        bool changed = false;
        for (size_t i = 0; i < count; ++i) {
            // MCP entries are packed. Copy each field before using it as a key.
            const uint64_t id    = records[i].titleId;
            const uint32_t upper = id >> 32;
            const uint32_t lower = (uint32_t) id;
            if (upper == GAME_UPPER) {
                changed |= games.insert(lower).second;
            } else if (upper == UPDATE_UPPER) {
                uint16_t &have = installed[lower];
                if (records[i].titleVersion > have) {
                    have    = records[i].titleVersion;
                    changed = true;
                }
            }
        }
        if (changed) {
            refresh();
        }
    }

    void publish(Versions versions) {
        std::lock_guard<std::mutex> guard(lock);
        latest.swap(versions);
        refresh();
    }

    bool hasUpdate(uint64_t id) const {
        if ((id >> 32) != GAME_UPPER) {
            return false;
        }
        std::lock_guard<std::mutex> guard(lock);
        return visible.count((uint32_t) id) != 0;
    }

    uint32_t generation() const {
        return revision;
    }

private:
    // Compute the whole batch before notifying either grid. A game and its
    // current update can appear in the same snapshot in either order.
    void refresh() {
        std::set<uint32_t> found;
        for (uint32_t game : games) {
            auto available = latest.find(game);
            auto have      = installed.find(game);
            if (available != latest.end() && available->second > (have == installed.end() ? 0 : have->second)) {
                found.insert(game);
            }
        }
        if (visible != found) {
            visible.swap(found);
            ++revision;
        }
    }

    static constexpr uint32_t GAME_UPPER = 0x00050000;
    mutable std::mutex lock;
    std::set<uint32_t> games, visible;
    Versions installed, latest;
    std::atomic<uint32_t> revision{0};
};
