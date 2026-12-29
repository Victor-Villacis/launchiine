#pragma once

#include "MenuActions.h"

namespace ProfileHandoff {
    // A zero/unknown slot must never count as a successful user selection.
    inline bool staysOnCurrentUser(uint8_t selected, uint8_t active) {
        return selected && selected <= 12 && selected == active;
    }

    // Keep the current account loaded until the OS takes control. A failed
    // preflight must return to the chooser, even on a mandatory startup pick.
    inline MenuActions confirm(MenuActions::Action proceed, MenuActions::Action back) {
        MenuActions menu;
        menu.detail = "Switch users on the original Wii U Menu.";
        menu.hint   = "Select your Mii, then Switch User.";
        menu.back   = std::move(back);
        menu.add("Open Wii U Menu", std::move(proceed));
        menu.add("Back to users", menu.back);
        return menu;
    }

    inline MenuActions failed(const std::string &message, MenuActions::Action back) {
        MenuActions menu;
        menu.detail = message;
        menu.hint   = "Your active user has not changed.";
        menu.back   = std::move(back);
        menu.add("Back to users", menu.back);
        return menu;
    }

    inline MenuActions recovery(bool manual, const std::string &error, MenuActions::Action original) {
        MenuActions menu;
        menu.detail = error.empty() ? (manual ? "Safe mode requested on SD" : "Two starts did not finish") : error;
        menu.hint   = "Classic view · audio off · settings preserved";
        // Dismissing the dialog alone is sufficient. Do not re-enter the
        // account service from a failed handoff or a recovery startup.
        menu.add("Continue with active user", [] {});
        menu.add("Original Wii U Menu", std::move(original));
        return menu;
    }
} // namespace ProfileHandoff
