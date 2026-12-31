#pragma once

#include "MenuActions.h"
#include "game/Accounts.h"
#include "game/QuickSettings.h"
#include <algorithm>

namespace ProfileHandoff {
    // selectUser(0) enables writable shared history. Never use that
    // fallback when ACT cannot identify a potentially personal library.
    inline Accounts::Identity start() {
        const auto user = Accounts::currentIdentity();
        if (user.active()) QuickSettings::selectUser(user.persistentId);
        else
            QuickSettings::useRecoveryDefaults();
        return user;
    }

    inline bool matchesSession(Accounts::Identity session, Accounts::Identity active) {
        return active.active() && (!session.active() || (active.slot == session.slot && active.persistentId == session.persistentId));
    }

    inline bool canPick(Accounts::Identity session, Accounts::Identity active, const std::vector<Accounts::Account> &users) {
        return matchesSession(session, active) && std::any_of(users.begin(), users.end(), [active](const auto &user) { return user.slot == active.slot; });
    }

    // A mandatory picker with no selectable active slot would loop forever
    // on a missing helper. Keep an explicit retry and the native menu here.
    inline MenuActions unavailable(bool unselected, const std::string &error, MenuActions::Action retry, MenuActions::Action original) {
        MenuActions menu;
        menu.detail = error.empty() ? (unselected ? "Choose a user in the Wii U Menu." : "Could not verify the active user.") : error;
        menu.hint   = "Retry or power off if the menu is unavailable.";
        menu.back   = retry;
        menu.add("Retry user check", std::move(retry));
        menu.add("Original Wii U Menu", std::move(original));
        return menu;
    }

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

    inline MenuActions recovery(bool manual, const std::string &error, MenuActions::Action resume, MenuActions::Action original, MenuActions::Action retry) {
        MenuActions menu;
        menu.detail = error.empty() ? (manual ? "Safe mode requested on SD" : "Two starts did not finish") : error;
        menu.hint   = "Audio off · Continue to scan games";
        // Back must neither start discovery nor reveal an empty grid.
        menu.back = std::move(retry);
        menu.add("Continue with active user", std::move(resume));
        menu.add("Original Wii U Menu", std::move(original));
        return menu;
    }
} // namespace ProfileHandoff
