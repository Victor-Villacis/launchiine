#pragma once

#include "gui/GamePicker.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <utility>
#include <vector>

// Loader thread only. The scanner deduplicates titles and assigns each a
// unique job index. Keep indices, never addresses into the growing job vector.
class TitleLoadOrder {
public:
    void append(size_t index, uint64_t titleId) {
        const size_t position = slot(titleId, slots.size() + index);
        const size_t column   = position % GamePicker::PER_PAGE;
        const size_t number   = position / GamePicker::PER_PAGE;
        auto &page            = pages[number];
        page.jobs[column]     = {index, titleId};
        page.occupied |= 1u << column;
    }

    bool empty() const { return pages.empty(); }

    // Only real layout changes require moving pending jobs. Keep the title
    // index contiguous and include finished titles, which can still have focus.
    void setLayout(const std::vector<uint64_t> &ids) {
        slots.clear();
        slots.reserve(ids.size());
        for (size_t i = 0; i < ids.size(); ++i) {
            slots.emplace_back(ids[i], i);
        }
        std::sort(slots.begin(), slots.end());

        decltype(pages) old;
        old.swap(pages);
        for (const auto &row : old) {
            const auto &page = row.second;
            for (auto bits = page.occupied; bits; bits &= bits - 1) {
                const auto &job = page.jobs[__builtin_ctz(bits)];
                append(job.index, job.titleId);
            }
        }
    }

    size_t take(uint64_t focus) {
        // The nearest nonempty page is either the lower bound or its
        // predecessor. Prefer the forward page on a tie, then left to right.
        const size_t target = slot(focus, 0) / GamePicker::PER_PAGE;
        auto next           = target ? pages.lower_bound(target) : pages.begin();
        if (next != pages.begin()) {
            auto prev = std::prev(next);
            if (next == pages.end() || target - prev->first < next->first - target) {
                next = prev;
            }
        }
        auto &page         = next->second;
        const size_t index = page.jobs[__builtin_ctz(page.occupied)].index;
        page.occupied &= page.occupied - 1;
        if (!page.occupied) {
            pages.erase(next);
        }
        return index;
    }

private:
    struct Job {
        size_t index;
        uint64_t titleId;
    };
    struct Page {
        static_assert(GamePicker::PER_PAGE <= 32);
        std::array<Job, GamePicker::PER_PAGE> jobs;
        uint32_t occupied = 0;
    };

    size_t slot(uint64_t titleId, size_t fallback) const {
        if (slots.empty()) {
            return fallback;
        }
        const auto it = std::upper_bound(slots.begin(), slots.end(), titleId, [](uint64_t id, const auto &item) {
            return id < item.first;
        });
        return it != slots.begin() && std::prev(it)->first == titleId ? std::prev(it)->second : fallback;
    }

    std::vector<std::pair<uint64_t, size_t>> slots;
    std::map<size_t, Page> pages;
};
