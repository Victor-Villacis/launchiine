#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace ScreenElements {
    // The same dialog can be on both screens. Advance it once, GamePad first.
    // Callbacks can resize the lists. Keep indices, recheck live bounds and
    // leave newly appended rows for the next pass without allocating per frame.
    template<typename Element, typename Visit>
    void forEach(const std::vector<Element *> &pad, const std::vector<Element *> &tv, Visit visit) {
        const auto padCount = pad.size();
        const auto tvCount  = tv.size();
        for (size_t i = 0; i < padCount && i < pad.size(); ++i) {
            visit(pad[i]);
        }
        for (size_t i = 0; i < tvCount && i < tv.size(); ++i) {
            auto *element = tv[i];
            if (std::find(pad.begin(), pad.end(), element) == pad.end()) {
                visit(element);
            }
        }
    }
} // namespace ScreenElements
