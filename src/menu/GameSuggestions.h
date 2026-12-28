#pragma once

#include "game/PlayStats.h"
#include "game/QuickSettings.h"
#include "game/TitleId.h"
#include <algorithm>

namespace GameSuggestions {
    constexpr size_t PICKS = 5;

    inline bool contains(const std::vector<uint64_t> &ids, uint64_t id) {
        return std::find(ids.begin(), ids.end(), id) != ids.end();
    }

    // Bound all suggestion work to the short profile lists. Read activity
    // only on demand, with a personal library and history enabled.
    template<typename Available, typename Activity>
    std::vector<uint64_t> suggest(const QuickSettings::State &prefs, bool personal, Available available, Activity activity) {
        std::vector<uint64_t> result;
        result.reserve(PICKS);
        auto add = [&](uint64_t id) {
            if (result.size() == PICKS || !isCatalogTitleId(id) || contains(result, id)) return;
            if (prefs.history && contains(prefs.recent, id)) return;
            if (available(id)) result.push_back(id);
        };
        const auto top = personal && prefs.history ? activity() : std::nullopt;
        if (top) {
            for (const auto &entry : *top) {
                if (contains(prefs.favorites, entry.id)) add(entry.id);
            }
        }
        for (const auto id : prefs.favorites) add(id);
        if (top) {
            for (const auto &entry : *top) add(entry.id);
        }
        return result;
    }

    template<typename Available>
    std::vector<uint64_t> recentGames(const QuickSettings::State &prefs, Available available) {
        std::vector<uint64_t> result;
        if (!prefs.history) return result;
        result.reserve(prefs.recent.size());
        for (const auto id : prefs.recent) {
            if (isCatalogTitleId(id) && !contains(result, id) && available(id)) result.push_back(id);
        }
        return result;
    }
} // namespace GameSuggestions
