#pragma once

#include <algorithm>
#include <cstddef>

namespace ShelfLayout {
    using std::size_t;
    constexpr size_t COLS = 4, ROWS = 2, PAGE = COLS * ROWS;

    enum class Move { Left,
                      Right,
                      Up,
                      Down,
                      PrevPage,
                      NextPage };

    // The cursor is absolute. A blocked move holds focus. If a refresh shrank
    // the shelf, restore a valid cursor before accepting another move.
    inline constexpr size_t move(size_t count, size_t index, Move direction) {
        if (!count) return 0;
        if (index >= count) return count - 1;
        const auto page   = index / PAGE * PAGE;
        const auto row    = (index - page) / COLS;
        const auto column = index % COLS;
        switch (direction) {
            case Move::Left:
                if (column) return index - 1;
                return page ? index - PAGE + COLS - 1 : index;
            case Move::Right:
                if (column + 1 < COLS) return std::min(index + 1, count - 1);
                [[fallthrough]];
            case Move::NextPage: {
                if (count - page <= PAGE) return index;
                // Enter from the left edge with Right. A page jump keeps the
                // column, even when the last page has only its top row.
                const auto next   = page + PAGE;
                const auto first  = next + std::min(row, (count - 1 - next) / COLS) * COLS;
                const auto offset = direction == Move::Right ? 0 : column;
                return first + std::min(offset, count - 1 - first);
            }
            case Move::PrevPage:
                return page ? index - PAGE : index;
            case Move::Up:
                return row ? index - COLS : index;
            case Move::Down:
                if (row + 1 == ROWS || count - (index - column) <= COLS) return index;
                return index + std::min(COLS, count - 1 - index);
        }
        return index;
    }
} // namespace ShelfLayout
