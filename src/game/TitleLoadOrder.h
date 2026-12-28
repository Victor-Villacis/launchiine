#pragma once

#include "gui/GamePicker.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

// Loader thread only. Keep job indices, never addresses into the growing job
// vector. Resort only when a scan, the grid layout or the focused page changes.
class TitleLoadOrder {
public:
    void append(size_t index, uint64_t titleId) {
        pending.push_back({index, titleId, 0});
        dirty = true;
    }

    bool empty() const { return pending.empty(); }

    // The caller supplies the latest layout when it changes. New titles that
    // the grid has not sorted yet get a slot after the visible layout.
    void setLayout(const std::vector<uint64_t> &ids) {
        slots.clear();
        layoutSize = ids.size();
        for (size_t i = 0; i < ids.size(); ++i) {
            slots[ids[i]] = i;
        }
        dirty = true;
    }

    size_t take(uint64_t focus) {
        const size_t page = slot(focus, 0) / GamePicker::PER_PAGE;
        if (dirty || page != focusPage) {
            focusPage = page;
            for (auto &entry : pending) {
                entry.rank = rank(slot(entry.titleId, layoutSize + entry.index));
            }
            std::sort(pending.begin(), pending.end(), [](const Entry &a, const Entry &b) {
                return a.rank > b.rank;
            });
            dirty = false;
        }
        const size_t next = pending.back().index;
        pending.pop_back();
        return next;
    }

private:
    struct Entry {
        size_t index;
        uint64_t titleId;
        size_t rank;
    };

    size_t slot(uint64_t titleId, size_t fallback) const {
        auto it = slots.find(titleId);
        return it == slots.end() ? fallback : it->second;
    }

    // Focus page, next, previous, two ahead, two behind, ... and left to right.
    size_t rank(size_t position) const {
        const size_t page     = position / GamePicker::PER_PAGE;
        const size_t priority = page > focusPage ? (page - focusPage) * 2 - 1 : (focusPage - page) * 2;
        return priority * GamePicker::PER_PAGE + position % GamePicker::PER_PAGE;
    }

    std::vector<Entry> pending;
    std::map<uint64_t, size_t> slots;
    size_t layoutSize = 0;
    size_t focusPage  = 0;
    bool dirty        = false;
};
