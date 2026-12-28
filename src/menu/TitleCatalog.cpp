#include "TitleCatalog.h"
#include "game/GameDb.h"
#include "game/GameList.h"
#include "gui/GamePicker.h"
#include "utils/logger.h"
#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <utility>

namespace {
    // Titles sharing a base product (for example, two injects) need separate
    // name lookups. Keep this format compatible with existing local caches.
    std::string titleKey(uint64_t id) {
        char text[18];
        snprintf(text, sizeof(text), "T%016" PRIX64, id);
        return text;
    }
} // namespace

void TitleCatalog::sync(GameList &list, bool force) {
    // A new batch is ready immediately. Group retried name reads into one
    // submission per second at 60 fps, even if the count stays the same.
    constexpr uint32_t SETTLE_FRAMES = 60;
    const size_t ready               = list.readyTitleCount();
    if (!force && ready <= readyCount) {
        if (ready == 0 || nameRevision == list.nameRevision()) {
            return;
        }
        if (++changedFrames < SETTLE_FRAMES) {
            return;
        }
        changedFrames = 0;
        // New names increment the same revision as retries. During a new
        // batch the old ready prefix has not changed. Its completion marker
        // triggers an immediate rebuild, including any shared product codes.
        if (ready < (size_t) list.size()) {
            return;
        }
    }

    const auto titles = list.snapshot();
    readyCount        = std::min(ready, titles.size());
    nameRevision      = list.nameRevision();
    changedFrames     = 0;
    prefetchedPage    = -1;
    keys.clear();

    // Count every ready product before skipping unknown names. A late title
    // can make an earlier key ambiguous even while its name is unavailable.
    struct Candidate {
        const gameInfo *title;
        std::string key;
    };
    std::vector<Candidate> candidates;
    std::map<std::string, size_t> uses;
    for (size_t i = 0; i < readyCount; ++i) {
        const auto *info = titles[i];
        if (!eligible(info->titleId)) {
            continue;
        }
        auto key = GameDb::idFromProductCode(info->productCode);
        ++uses[key];
        candidates.push_back({info, std::move(key)});
    }

    std::vector<std::pair<std::string, std::string>> games;
    games.reserve(candidates.size());
    for (const auto &candidate : candidates) {
        const auto &info = *candidate.title;
        const auto &name = info.longName.empty() ? info.name : info.longName;
        if (name.empty() || name == "<unknown>") {
            continue;
        }
        const auto &key = candidate.key;
        auto &resolved  = keys[info.titleId];
        resolved        = key.empty() || uses[key] > 1 ? titleKey(info.titleId) : key;
        games.emplace_back(resolved, name);
    }
    DEBUG_FUNCTION_LINE("GameTDB: %d games", (int) games.size());
    if (!games.empty()) {
        GameDb::submit(games, force);
    }
}

std::string TitleCatalog::keyFor(uint64_t titleId) const {
    auto it = keys.find(titleId);
    return it == keys.end() ? "" : it->second;
}

size_t TitleCatalog::matched() const {
    return std::count_if(keys.begin(), keys.end(), [](const auto &item) { return GameDb::hasInfo(item.second); });
}

void TitleCatalog::setDisplayOrder(std::vector<uint64_t> titles) {
    order          = std::move(titles);
    prefetchedPage = -1;
}

void TitleCatalog::prefetch(uint64_t selection) {
    if (keys.empty() || (prefetchedPage >= 0 && selection == lastSelection)) {
        return;
    }
    lastSelection              = selection;
    constexpr int32_t PER_PAGE = GamePicker::PER_PAGE;
    auto it                    = std::find(order.begin(), order.end(), selection);
    const int32_t page         = it == order.end() ? 0 : (int32_t) (it - order.begin()) / PER_PAGE;
    if (page == prefetchedPage) {
        return;
    }
    prefetchedPage = page;

    std::vector<std::string> ids;
    for (int32_t p : {page, page + 1, page - 1}) {
        if (p < 0) {
            continue;
        }
        const auto end = std::min((p + 1) * PER_PAGE, (int32_t) order.size());
        for (int32_t i = p * PER_PAGE; i < end; ++i) {
            auto key = keys.find(order[i]);
            if (key != keys.end()) {
                ids.push_back(key->second);
            }
        }
    }
    GameDb::prefetchCovers(ids);
}
