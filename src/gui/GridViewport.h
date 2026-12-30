#pragma once

#include "GamePicker.h"
#include <cstdlib>

namespace GamePicker {
    // The first pointed press selects, even on the initially highlighted tile.
    // Only the same Remote can confirm after releasing A. Reacquiring IR or
    // reconnecting the controller must never confirm an earlier selection.
    class GridPointer {
    public:
        enum class Target { None,
                            Tile,
                            Selection };

        // A pressed as IR tracking drops must not fall through to whatever
        // tile happened to be selected. GamePad touch stays independent.
        static Target target(bool wireless, bool pressA, bool touch, bool valid, bool previousValid) {
            if (!wireless && touch && valid) return Target::Tile;
            if (!pressA) return Target::None;
            if (wireless && valid) return Target::Tile;
            if (wireless && previousValid) return Target::None;
            return Target::Selection;
        }

        void clear(int channel = 0) {
            if (!channel || owner == channel) *this = {};
        }

        void observe(int channel, bool continuous, bool held) {
            if (channel != owner) return;
            if (!continuous) clear();
            else if (!held)
                released = true;
        }

        bool confirm(int channel, uint64_t id, int index) {
            if (channel < 1 || channel > 4 || !id || index < 0) {
                clear();
                return false;
            }
            if (channel == owner && id == title && index == slot && released) {
                clear();
                return true;
            }
            owner    = channel;
            title    = id;
            slot     = index;
            released = false;
            return false;
        }

    private:
        int owner = 0, slot = -1;
        uint64_t title = 0;
        bool released  = false;
    };

    // Both screens use 1280x720 layout units. Keep the slivers of adjacent
    // pages, including the largest hover effect, without attaching every tile.
    class GridViewport {
    public:
        static constexpr int ICON   = 128;
        static constexpr int PITCH  = ICON * 3 / 2;
        static constexpr int STRIDE = COLS * PITCH + 30;

        // A new search, folder or sort replaces the mapping of all slots.
        // Animating the old scroll position through the new IDs can leave
        // the grid blank for many frames, or expose a different title.
        void layoutChanged() { snap = true; }
        void select(int page, bool animate) {
            target = page * STRIDE;
            if (!animate || snap) offset = target;
            snap = false;
        }
        bool settled(int page) const {
            return !snap && target == page * STRIDE && offset == target;
        }
        bool advance() {
            if (snap || offset == target) return false;
            const int diff = target - offset;
            const int step = std::max(8, std::abs(diff) / 5);
            offset += std::clamp(diff, -step, step);
            return true;
        }

        template<typename Place>
        void place(uint32_t pages, float width, bool covers, bool searching, Place visit) const {
            const uint32_t page = offset / STRIDE;
            // A transition straddles two page centers with at most one
            // further neighbor on either side. Covers never scroll.
            const uint32_t first = covers || page == 0 ? page : page - 1;
            const uint32_t limit = std::min(pages, page + (covers ? 1u : 3u));
            // Tiles are 1.45x the icon, plus 10% hover. Leave room for
            // badges and the edge of a folder caption too.
            const float reach = width * 0.5f + ICON;
            for (uint32_t p = first; p < limit; ++p) {
                const int origin = static_cast<int>(p) * STRIDE - offset;
                for (int slot = 0; slot < PER_PAGE; ++slot) {
                    const int col = slot % COLS, row = slot / COLS;
                    const int x = origin + (col - COLS / 2) * (covers ? 182 : PITCH);
                    if (x < -reach || x > reach) continue;
                    const int y = covers || searching ? 164 - 170 * row : (ROWS / 2 - row) * PITCH + 30;
                    visit(p * PER_PAGE + slot, x, y);
                }
            }
        }

    private:
        int offset = 0, target = 0;
        bool snap = false;
    };
} // namespace GamePicker
