#pragma once

#include "Updates.h"
#include <atomic>
#include <coreinit/mcp.h>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <utility>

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

    bool begin() {
        std::lock_guard<std::mutex> guard(lock);
        if (status == Updates::Status::Checking) {
            return false;
        }
        status = Updates::Status::Checking;
        ++revision;
        return true;
    }

    void publish(Versions versions, int64_t timestamp, Updates::Status source) {
        std::lock_guard<std::mutex> guard(lock);
        latest.swap(versions);
        bool changed = checkedAt != timestamp || status != source;
        checkedAt    = timestamp;
        status       = source;
        refresh(changed);
    }

    void fail() {
        std::lock_guard<std::mutex> guard(lock);
        status = latest.empty() ? Updates::Status::Failed : Updates::Status::OfflineCached;
        ++revision;
    }

    Updates::Snapshot snapshot() const {
        std::lock_guard<std::mutex> guard(lock);
        Updates::Snapshot result{status, checkedAt, {}};
        result.available.reserve(visible.size());
        for (const auto &[game, versions] : visible) {
            const auto &[current, available] = versions;
            auto titleId                     = (uint64_t(GAME_UPPER) << 32) | game;
            result.available.push_back({titleId, current, available});
        }
        return result;
    }

    void reset() {
        std::lock_guard<std::mutex> guard(lock);
        games.clear();
        installed.clear();
        latest.clear();
        visible.clear();
        checkedAt = 0;
        status    = Updates::Status::Idle;
        ++revision;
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
    using Rows = std::map<uint32_t, std::pair<uint16_t, uint16_t>>;

    void refresh(bool statusChanged = false) {
        Rows found;
        for (uint32_t game : games) {
            auto available   = latest.find(game);
            auto have        = installed.find(game);
            uint16_t version = have == installed.end() ? 0 : have->second;
            if (available != latest.end() && available->second > version) {
                found.emplace(game, std::make_pair(version, available->second));
            }
        }
        if (statusChanged || visible != found) {
            visible.swap(found);
            ++revision;
        }
    }

    static constexpr uint32_t GAME_UPPER = 0x00050000;
    mutable std::mutex lock;
    Updates::Status status = Updates::Status::Idle;
    int64_t checkedAt      = 0;
    std::set<uint32_t> games;
    Rows visible;
    Versions installed, latest;
    std::atomic<uint32_t> revision{0};
};
