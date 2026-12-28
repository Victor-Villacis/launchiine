#pragma once

#include "DashboardViewCache.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace Gallery {
    using Window               = std::array<uint64_t, 5>;
    constexpr size_t NEIGHBORS = Window{}.size() - 1;

    // A late scan or filter change can invalidate the selected slot. Wait for
    // a matching layout instead of showing neighbors of an unrelated game.
    inline Window window(const std::vector<uint64_t> &order, int slot, uint64_t focus) {
        if (!focus || slot < 0 || size_t(slot) >= order.size() || order[slot] != focus) return {};
        const auto center = size_t(slot);
        Window ids{};
        ids[2] = focus;
        for (size_t d = 1; d <= 2; ++d) {
            if (center >= d) ids[2 - d] = order[center - d];
            if (order.size() - center > d) ids[2 + d] = order[center + d];
        }
        return ids;
    }

    // The TV owns the full-sized center image. Feed only unique neighbors
    // to the existing cache, closest first. Its generation and key checks
    // keep idle frames free of lookups and limit each refresh to one upload.
    template<class Image, class Retire>
    class Cache {
    public:
        template<class Catalog, class Factory>
        void refresh(const Window &ids, const Catalog &catalog, Factory upload) {
            if (visible != ids) {
                visible = ids;
                neighbors.clear();
                if (ids[2]) {
                    neighbors.reserve(NEIGHBORS);
                    for (auto pos : {1, 3, 0, 4}) {
                        const auto id = ids[pos];
                        if (!id || id == ids[2] || std::find(neighbors.begin(), neighbors.end(), id) != neighbors.end()) continue;
                        neighbors.push_back(id);
                    }
                }
            }
            page.refresh(catalog, neighbors, 0, std::move(upload));
        }

        void clear() {
            visible = {};
            neighbors.clear();
            page.clear();
        }

        Image *cover(uint64_t id) const { return page.cover(id); }

    private:
        Window visible{};
        std::vector<uint64_t> neighbors;
        Dashboard::PosterPage<Image, Retire, NEIGHBORS> page;
    };
} // namespace Gallery
