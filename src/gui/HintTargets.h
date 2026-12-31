#pragma once

#include <array>

// Grid coordinates, centered on the screen with positive Y pointing up.
// The renderer and input router use the same action order and hit boxes.
namespace HintTargets {
    enum class Action { None,
                        Start,
                        Organize,
                        Menu,
                        Quick,
                        Search,
                        Swap,
                        Pages };
    constexpr int Y           = -294;
    constexpr int PITCH       = 148;
    constexpr int HALF_WIDTH  = 70;
    constexpr int HALF_HEIGHT = 25;

    // A fixed command on the Classic grid, outside both hint rows. No title
    // ID or selected tile is required, even while USB titles are arriving.
    constexpr int LIBRARY_X = -545;
    constexpr bool libraryHit(int x, int y) {
        return x >= LIBRARY_X - HALF_WIDTH && x <= LIBRARY_X + HALF_WIDTH &&
               y >= Y - HALF_HEIGHT && y <= Y + HALF_HEIGHT;
    }

    struct Row {
        std::array<Action, 6> actions;
        int count;

        constexpr int center(int index) const {
            return (2 * index + 1 - count) * (PITCH / 2);
        }
    };

    constexpr Row layout(bool wiiRemote) {
        if (wiiRemote) {
            return {{Action::Start, Action::Organize, Action::Pages, Action::Menu, Action::Swap}, 5};
        }
        return {{Action::Start, Action::Organize, Action::Search, Action::Menu, Action::Quick, Action::Swap}, 6};
    }

    constexpr Action hit(int x, int y, bool wiiRemote) {
        if (y < Y - HALF_HEIGHT || y > Y + HALF_HEIGHT) {
            return Action::None;
        }
        const auto row = layout(wiiRemote);
        for (int i = 0; i < row.count; ++i) {
            if (x >= row.center(i) - HALF_WIDTH && x <= row.center(i) + HALF_WIDTH) {
                return row.actions[i];
            }
        }
        return Action::None;
    }
} // namespace HintTargets
