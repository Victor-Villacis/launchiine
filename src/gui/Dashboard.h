#pragma once

#include "game/GameDb.h"
#include "game/QuickSettings.h"
#include "gui/GamePicker.h"
#include <algorithm>
#include <array>
#include <utility>

// Three horizontal collections. A title has one unambiguous position so a
// switch between displays, an index refresh and the page picker all agree.
namespace Dashboard {
    using Row             = QuickSettings::FirstRow;
    constexpr int COLUMNS = GamePicker::COLS;
    constexpr int ROWS    = 3;
    constexpr int X(int column) { return -266 + column * 174; }
    constexpr int Y(int row) { return 162 - row * 162; }

    struct Shelf {
        Row kind   = Row::Library;
        int begin  = 0;
        int end    = 0;
        int cursor = 0;
        int count() const { return end - begin; }
        int first() const { return begin + cursor / COLUMNS * COLUMNS; }
        int limit() const { return std::min(first() + COLUMNS, end); }
        bool contains(int slot) const { return slot >= begin && slot < end; }

        const char *name() const {
            switch (kind) {
                case Row::Favorites:
                    return "Favorites";
                case Row::Recent:
                    return "Recent";
                default:
                    return "Library";
            }
        }
    };

    class Rows {
    public:
        template<class Present>
        void populate(std::vector<uint64_t> &ids, const QuickSettings::State &prefs, Present present) {
            std::vector<uint64_t> favorites, recent, library;
            auto saved = [&](uint64_t id) { return std::find(favorites.begin(), favorites.end(), id) != favorites.end(); };
            for (auto id : prefs.favorites) {
                if (present(id)) favorites.push_back(id);
            }
            if (prefs.history) {
                for (auto id : prefs.recent) {
                    if (!saved(id) && present(id)) recent.push_back(id);
                }
            }
            for (auto id : ids) {
                if (!saved(id) && std::find(recent.begin(), recent.end(), id) == recent.end()) library.push_back(id);
            }
            ids.clear();
            auto order = std::array<Row, ROWS>{Row::Favorites, Row::Recent, Row::Library};
            auto first = std::find(order.begin(), order.end(), prefs.firstRow);
            if (first != order.end()) std::rotate(order.begin(), first, first + 1);
            for (int i = 0; i < ROWS; ++i) {
                auto kind             = order[i];
                const auto &items     = kind == Row::Library ? library : kind == Row::Favorites ? favorites
                                                                                                : recent;
                auto &row             = shelves[i];
                const int start       = (int) ids.size();
                const int oldPosition = row.kind == kind ? row.cursor : 0;
                ids.insert(ids.end(), items.begin(), items.end());
                row = {kind, start, (int) ids.size(), std::max(0, std::min(oldPosition, (int) items.size() - 1))};
            }
        }

        const Shelf &operator[](int i) const { return shelves[i]; }

        void focus(int slot) {
            for (auto &row : shelves) {
                if (row.contains(slot)) row.cursor = slot - row.begin;
            }
        }

        // Horizontal movement scrolls just the active shelf. Vertical moves
        // return to the last selection in the next nonempty shelf.
        int move(int slot, GamePicker::Move direction) const {
            using GamePicker::Move;
            for (int i = 0; i < ROWS; ++i) {
                auto &row = shelves[i];
                if (!row.contains(slot)) continue;
                if (direction == Move::Left || direction == Move::Right) {
                    const int next = slot + (direction == Move::Left ? -1 : 1);
                    return row.contains(next) ? next : -1;
                }
                // Arrow taps and shoulder buttons page within this collection.
                // Clamp the column on a short final strip without crossing rows.
                if (direction == Move::NextPage) {
                    const int first = slot - (slot - row.begin) % COLUMNS;
                    return first + COLUMNS < row.end ? std::min(slot + COLUMNS, row.end - 1) : -1;
                }
                if (direction == Move::PreviousPage) return slot - COLUMNS >= row.begin ? slot - COLUMNS : -1;
                if (direction != Move::Up && direction != Move::Down) return -1;
                const int step = direction == Move::Up ? -1 : 1;
                for (int j = i + step; j >= 0 && j < ROWS; j += step) {
                    if (shelves[j].count()) return shelves[j].begin + shelves[j].cursor;
                }
            }
            return -1;
        }

    private:
        std::array<Shelf, ROWS> shelves{};
    };

    // Bound each thumbnail independently of the original catalog image.
    // The worker has already decoded RGB565. Sampling does no file I/O.
    inline bool thumbnail(const GameDb::Cover &source, GameDb::Cover &out) {
        int w = source.width, h = source.height;
        if (!w || !h || source.pixels.size() != size_t(w) * h) return false;
        constexpr int WIDTH = 128, HEIGHT = 164;
        if (w * HEIGHT > h * WIDTH) {
            out.width  = WIDTH;
            out.height = std::max(1, h * WIDTH / w);
        } else {
            out.height = HEIGHT;
            out.width  = std::max(1, w * HEIGHT / h);
        }
        out.pixels.resize((size_t) out.width * out.height);
        for (int y = 0; y < out.height; ++y) {
            auto *row = source.pixels.data() + (size_t) (y * h / out.height) * w;
            for (int x = 0; x < out.width; ++x) {
                out.pixels[y * out.width + x] = row[x * w / out.width];
            }
        }
        return true;
    }
} // namespace Dashboard
