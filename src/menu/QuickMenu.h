#pragma once

#include "game/QuickSettings.h"
#include "game/TitleId.h"
#include "gui/GamePicker.h"
#include "gui/HintTargets.h"
#include <algorithm>

namespace QuickMenu {
    using QuickSettings::Hints;
    inline Hints next(Hints mode) {
        return mode == Hints::Auto ? Hints::Always : mode == Hints::Always ? Hints::Off
                                                                           : Hints::Auto;
    }

    // VPAD can report contact with invalid calibrated coordinates. A later
    // valid sample in that same contact must not count as a new press.
    inline bool newTouch(bool touched, bool validPointer, bool held) {
        return touched && validPointer && !held;
    }

    inline bool libraryVisible(QuickSettings::Layout layout, uint64_t folder, bool recovering) {
        return layout == QuickSettings::Layout::Classic && !folder && !recovering;
    }

    class HintTimer {
    public:
        void wake() { remaining = duration; }
        void advance(bool dialog) {
            if (dialog) wake();
            else if (remaining)
                --remaining;
        }
        int alpha(Hints mode, bool animate) const {
            if (mode == Hints::Off) return 0;
            if (mode == Hints::Always) return 255;
            if (!animate) return remaining ? 255 : 0;
            return std::min(255, remaining * 255 / fade);
        }

    private:
        static constexpr int duration = 240, fade = 18;
        int remaining = duration;
    };

    // A tap belongs to the labels actually drawn, even when touching the
    // GamePad changes the active controller. Never start a newly selected ID.
    struct VisibleHints {
        uint64_t id = 0;
        bool remote = false, tv = false;
        uint32_t displayVersion = UINT32_MAX;
        bool library            = false;
        bool currentGrid(bool onTv, uint32_t version) const {
            return tv == onTv && displayVersion == version;
        }
        HintTargets::Action hit(int x, int y, uint64_t selection, bool onTv) const {
            if (!id || id != selection || tv != onTv) return HintTargets::Action::None;
            return HintTargets::hit(x, y, remote);
        }
    };

    constexpr size_t GROUP_SIZE = 6;
    inline size_t pages(size_t size) {
        return size ? 1 + (size - 1) / GamePicker::PER_PAGE : 0;
    }
    inline size_t current(const std::vector<uint64_t> &order, uint64_t id) {
        auto found = std::find(order.begin(), order.end(), id);
        return found == order.end() ? 0 : size_t(found - order.begin()) / GamePicker::PER_PAGE;
    }
    inline uint64_t target(const std::vector<uint64_t> &shown, const std::vector<uint64_t> &live, size_t page) {
        if (page >= pages(shown.size()) || page >= pages(live.size())) return 0;
        const auto index = page * GamePicker::PER_PAGE;
        return shown[index] == live[index] ? shown[index] : 0;
    }

    inline bool favorite(const QuickSettings::State &prefs, uint64_t id) {
        return std::find(prefs.favorites.begin(), prefs.favorites.end(), id) != prefs.favorites.end();
    }
    inline bool eligible(uint64_t id) {
        return isCatalogTitleId(id) || isHomebrewTitle(id);
    }
} // namespace QuickMenu
