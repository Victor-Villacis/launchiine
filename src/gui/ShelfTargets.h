#pragma once

#include "ShelfLayout.h"

namespace ShelfTargets {
    using std::size_t;
    constexpr int x(size_t index) { return (int(index % ShelfLayout::COLS) * 2 - 3) * 148; }
    constexpr int y(size_t index) { return 124 - int(index / ShelfLayout::COLS) * 224; }
    constexpr int footer = -298, back = -507, prev = -213, next = 213, action = 507;
    enum class Hit { None,
                     Tile,
                     Back,
                     Previous,
                     Next,
                     Confirm };
    struct Target {
        Hit hit;
        size_t index = 0;
    };

    // DRC and Wii Remote coordinates use the same logical 1280x720 viewport.
    constexpr Target at(size_t count, int px, int py) {
        for (size_t i = 0; i < std::min(count, ShelfLayout::PAGE); ++i) {
            if (px >= x(i) - 137 && px <= x(i) + 137 && py >= y(i) - 98 && py <= y(i) + 100) return {Hit::Tile, i};
        }
        if (py >= footer - 28 && py <= footer + 28) {
            if (px >= back - 92 && px <= back + 92) return {Hit::Back};
            if (px >= action - 92 && px <= action + 92) return {Hit::Confirm};
            if (px >= prev - 92 && px <= prev + 92) return {Hit::Previous};
            if (px >= next - 92 && px <= next + 92) return {Hit::Next};
        }
        return {Hit::None};
    }
} // namespace ShelfTargets
